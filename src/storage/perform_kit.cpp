#include "perform_kit.hpp"

#include "audio/wav_clip.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace pocket_lofi::storage {
namespace {
namespace fs = std::filesystem;
constexpr auto generationName = "generation-1";
constexpr auto stagingName = ".staging-kit";
constexpr auto layoutName = "pads";
constexpr auto formatName = "format";
constexpr auto samplesName = "samples";
constexpr auto patternName = "pattern";
constexpr auto songName = "song";
constexpr auto fxName = "fx";
constexpr auto mixerName = "mixer";
// ADR-030 limit: 64 lines of at most "D16 -48 -50 MS\n" plus the header.
constexpr std::size_t maxMixerBytes = 2048;
// ADR-029 limit; the longest valid file is about 210 bytes.
constexpr std::size_t maxFxBytes = 512;
// Keys in chain order (ADR-029).
struct FxKey {
    std::string_view name;
    MasterFxParam param;
};
// Version 1 has the first 15 keys; version 2 (FX-05) adds the last five.
constexpr std::size_t fxKeysV1 = 15;
constexpr std::array<FxKey, masterFxParamCount> fxKeys{
    FxKey{"delay", MasterFxParam::Delay},         FxKey{"delay-time", MasterFxParam::DelayTime},
    FxKey{"feedback", MasterFxParam::Feedback},   FxKey{"reverb", MasterFxParam::Reverb},
    FxKey{"reverb-size", MasterFxParam::ReverbSize}, FxKey{"vinyl", MasterFxParam::Vinyl},
    FxKey{"crackle", MasterFxParam::Crackle},     FxKey{"tape", MasterFxParam::Tape},
    FxKey{"hiss", MasterFxParam::Hiss},           FxKey{"wow", MasterFxParam::Wow},
    FxKey{"bits", MasterFxParam::CrushBits},      FxKey{"rate", MasterFxParam::CrushRate},
    FxKey{"cutoff", MasterFxParam::Cutoff},       FxKey{"resonance", MasterFxParam::Resonance},
    FxKey{"gain", MasterFxParam::GainDb},         FxKey{"delay-sync", MasterFxParam::DelaySync},
    FxKey{"iso-low", MasterFxParam::IsoLow},      FxKey{"iso-mid", MasterFxParam::IsoMid},
    FxKey{"iso-high", MasterFxParam::IsoHigh},    FxKey{"djfx", MasterFxParam::Djfx}};
static_assert(fxKeys.size() == fxKeysV1 + 5);
// ADR-028 limit; the longest valid file is the header plus 16 "PTN16\n" lines.
constexpr std::size_t maxSongBytes = 256;

// PTN01 keeps the ADR-023 name; PTN02..PTN16 use pattern-02..pattern-16.
std::string patternFile(std::size_t index) {
    if (index == 0) {
        return patternName;
    }
    std::array<char, 16> name{};
    std::snprintf(name.data(), name.size(), "pattern-%02u", static_cast<unsigned>(index + 1));
    return name.data();
}
// Header, three settings and 1024 events of at most "D16 15359 127\n".
constexpr std::size_t maxPatternBytes = 128 + maxPatternEvents * 16;
constexpr std::size_t maxLabelBytes = 96;
// 64 lines of at most "D16 S64 16777215 16777216 -24 RLG 16\n".
constexpr std::size_t maxRegionLayoutBytes = performPadCount * 40;
using Layout = std::array<char, performPadCount>;

std::string padFilename(std::size_t pad) {
    return std::string{padId(pad).data()} + ".wav";
}

std::string sampleId(std::size_t number) {
    std::array<char, 8> id{};
    std::snprintf(id.data(), id.size(), "S%02u", static_cast<unsigned>(number));
    return id.data();
}

bool pathPresent(const fs::path& path) {
    return fs::symlink_status(path).type() != fs::file_type::not_found;
}

// Reads a regular file (never a symlink) of at most limit bytes.
bool readSmallFile(const fs::path& file, std::size_t limit, std::string& text) {
    if (!fs::is_regular_file(fs::symlink_status(file))) {
        return false;
    }
    std::ifstream input{file, std::ios::binary};
    std::string buffer(limit + 1, '\0');
    input.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
    const auto size = input.gcount();
    if (input.bad() || size < 0 || static_cast<std::size_t>(size) > limit) {
        return false;
    }
    buffer.resize(static_cast<std::size_t>(size));
    text = std::move(buffer);
    return true;
}

std::string readLabel(const fs::path& file) {
    std::string label;
    if (!readSmallFile(file, maxLabelBytes, label)) {
        label.clear();
    }
    return label;
}

bool writeFile(const fs::path& file, const void* data, std::size_t size) {
    std::ofstream output{file, std::ios::binary};
    output.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
    output.close();
    return static_cast<bool>(output);
}

std::optional<std::uint32_t> parseFrame(std::string_view text) {
    if (text.empty() || text.size() > 8 || (text.size() > 1 && text.front() == '0')) {
        return std::nullopt;
    }
    std::uint32_t value = 0;
    const auto [end, result] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (result != std::errc{} || end != text.data() + text.size() || value > maxRegionFrames) {
        return std::nullopt;
    }
    return value;
}

// "0" or a sign followed by 1..24 without leading zeros.
std::optional<int> parsePitch(std::string_view text) {
    if (text == "0") {
        return 0;
    }
    if (text.size() < 2 || text.size() > 3 || (text[0] != '+' && text[0] != '-') || text[1] == '0') {
        return std::nullopt;
    }
    int value = 0;
    const auto [end, result] = std::from_chars(text.data() + 1, text.data() + text.size(), value);
    if (result != std::errc{} || end != text.data() + text.size() || value > maxPadPitch) {
        return std::nullopt;
    }
    return text[0] == '-' ? -value : value;
}

struct PadMode {
    bool reverse = false;
    bool loop = false;
    bool gate = false;
};

// "-" or the letters R, L and G in that order, each at most once. G needs v5.
std::optional<PadMode> parseMode(std::string_view text, bool allowGate) {
    if (text == "-") {
        return PadMode{};
    }
    PadMode mode;
    std::size_t index = 0;
    if (index < text.size() && text[index] == 'R') { mode.reverse = true; ++index; }
    if (index < text.size() && text[index] == 'L') { mode.loop = true; ++index; }
    if (allowGate && index < text.size() && text[index] == 'G') { mode.gate = true; ++index; }
    if (text.empty() || index != text.size()) {
        return std::nullopt;
    }
    return mode;
}

std::string modeText(bool reverse, bool loop, bool gate) {
    std::string text = std::string{reverse ? "R" : ""} + (loop ? "L" : "") + (gate ? "G" : "");
    return text.empty() ? "-" : text;
}

// "0" for off or 1..16 without leading zeros.
std::optional<int> parseChoke(std::string_view text) {
    if (text.empty() || text.size() > 2 || (text.size() == 2 && text[0] == '0')) {
        return std::nullopt;
    }
    int value = 0;
    const auto [end, result] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (result != std::errc{} || end != text.data() + text.size() || value < 0 || value > audio::maxChokeGroup) {
        return std::nullopt;
    }
    return value;
}

std::string pitchText(int pitch) {
    return pitch == 0 ? std::string{"0"} : (pitch > 0 ? "+" : "-") + std::to_string(pitch > 0 ? pitch : -pitch);
}

std::optional<std::size_t> parseSampleId(std::string_view text) {
    if (text.size() != 3 || text[0] != 'S' || text[1] < '0' || text[1] > '9' || text[2] < '0' || text[2] > '9') {
        return std::nullopt;
    }
    const auto number = static_cast<std::size_t>((text[1] - '0') * 10 + (text[2] - '0'));
    if (number == 0 || number > performPadCount) {
        return std::nullopt;
    }
    return number;
}

// Kits v2 (ADR-019), v3 (ADR-020) and v4 (ADR-021): format marker, unique WAVs in
// samples/ and one "PAD SAMPLE START END" line per assigned pad, in pad order.
// v3 adds PITCH and v4 adds MODE (-, R, L or RL).
bool loadRegionKit(const fs::path& generation, KitLayout& out, std::string& error) {
    std::string format;
    if (!readSmallFile(generation / formatName, 64, format) ||
        (format != kitFormatV2 && format != kitFormatV3 && format != kitFormatV4 && format != kitFormatV5 &&
         format != kitFormatV6 && format != kitFormatV7 && format != kitFormatV8 && format != kitFormatV9)) {
        error = "Unsupported kit format";
        return false;
    }
    const std::size_t expectedFields = format == kitFormatV9                                              ? 9
                                     : format == kitFormatV8                                              ? 8
                                     : format == kitFormatV5 || format == kitFormatV6 || format == kitFormatV7 ? 7
                                     : format == kitFormatV4 ? 6
                                     : format == kitFormatV3 ? 5 : 4;
    const auto samples = generation / samplesName;
    if (!fs::is_directory(fs::symlink_status(samples))) {
        error = "Missing kit samples";
        return false;
    }
    std::string text;
    if (!readSmallFile(generation / layoutName, maxRegionLayoutBytes, text)) {
        error = "Invalid kit pad layout";
        return false;
    }
    KitLayout layout;
    std::array<std::size_t, performPadCount> slots{};
    slots.fill(performPadCount);
    std::optional<std::size_t> previous;
    std::size_t offset = 0;
    while (offset < text.size()) {
        const auto newline = text.find('\n', offset);
        if (newline == std::string::npos) {
            error = "Invalid kit pad layout";
            return false;
        }
        const std::string_view line{text.data() + offset, newline - offset};
        offset = newline + 1;
        std::array<std::string_view, 9> fields{};
        std::size_t field = 0;
        std::size_t start = 0;
        bool valid = true;
        for (std::size_t i = 0; i <= line.size() && valid; ++i) {
            if (i == line.size() || line[i] == ' ') {
                valid = field < fields.size() && i > start;
                if (valid) {
                    fields[field++] = line.substr(start, i - start);
                }
                start = i + 1;
            }
        }
        const auto pad = valid && field == expectedFields ? parsePadId(fields[0]) : std::nullopt;
        const auto number = pad ? parseSampleId(fields[1]) : std::nullopt;
        const auto first = number ? parseFrame(fields[2]) : std::nullopt;
        const auto last = first ? parseFrame(fields[3]) : std::nullopt;
        const auto pitch = !last ? std::nullopt : expectedFields >= 5 ? parsePitch(fields[4]) : std::optional<int>{0};
        const auto mode = !pitch ? std::nullopt
                        : expectedFields >= 6 ? parseMode(fields[5], expectedFields >= 7)
                                              : std::optional<PadMode>{PadMode{}};
        const auto choke = !mode ? std::nullopt : expectedFields >= 7 ? parseChoke(fields[6]) : std::optional<int>{0};
        const auto profile = !choke ? std::nullopt
                           : expectedFields >= 8 ? (fields[7].size() == 1 ? soundProfileFromCode(fields[7][0])
                                                                           : std::nullopt)
                                                 : std::optional<SoundProfile>{SoundProfile::Clean};
        // v9 colour tag: one digit 0..6.
        const auto color = !profile ? std::nullopt
                         : expectedFields == 9 ? (fields[8].size() == 1 && fields[8][0] >= '0' && fields[8][0] <= '6'
                                                      ? std::optional<int>{fields[8][0] - '0'}
                                                      : std::nullopt)
                                               : std::optional<int>{0};
        if (!color || *first >= *last || (previous && *pad <= *previous)) {
            error = "Invalid kit pad entry: " + std::string{line.substr(0, 32)};
            return false;
        }
        previous = pad;
        auto& slot = slots[*number - 1];
        if (slot == performPadCount) {
            const auto file = samples / (sampleId(*number) + ".wav");
            if (!fs::is_regular_file(fs::symlink_status(file))) {
                error = "Invalid or missing kit sample: " + file.filename().string();
                return false;
            }
            slot = layout.samples.size();
            layout.samples.push_back(file.string());
            layout.names.push_back(readLabel(samples / (sampleId(*number) + ".wav.name")));
        }
        layout.pads[*pad] = {slot, SampleRegion{*first, *last}, *pitch, mode->reverse, mode->loop, mode->gate,
                             *choke, true, *profile, *color};
    }
    if (layout.samples.empty()) {
        error = "Perform kit has no samples";
        return false;
    }
    out = std::move(layout);
    return true;
}

// Version 2 to 7 decides which optional fields each line carries (6 and 7 as 5).
bool writeRegionKit(const fs::path& staging, const audio::KitAssets& assets, int version, std::string& error) {
    if (!fs::create_directory(staging / samplesName)) {
        error = "Could not create kit samples directory";
        return false;
    }
    std::vector<const audio::PerformAsset*> unique;
    std::string lines;
    for (std::size_t pad = 0; pad < assets.size(); ++pad) {
        if (!assets[pad]) {
            continue;
        }
        const auto* asset = assets[pad].asset.get();
        const auto region = assets[pad].region;
        if (!validRegion(region, asset->clip.sourceFrames()) || !validPadPitch(assets[pad].pitch) ||
            assets[pad].choke > audio::maxChokeGroup || assets[pad].color > maxPadColor) {
            error = std::string{"Invalid region for "} + padId(pad).data();
            return false;
        }
        auto found = std::find(unique.begin(), unique.end(), asset);
        if (found == unique.end()) {
            unique.push_back(asset);
            found = unique.end() - 1;
            const auto file = staging / samplesName / (sampleId(unique.size()) + ".wav");
            if (!writeFile(file, asset->wav.data(), asset->wav.size()) ||
                (!asset->name.empty() &&
                 !writeFile(file.string() + ".name", asset->name.data(), asset->name.size()))) {
                error = "Could not write " + file.filename().string();
                return false;
            }
        }
        const auto number = static_cast<std::size_t>(found - unique.begin()) + 1;
        lines += std::string{padId(pad).data()} + ' ' + sampleId(number) + ' ' +
                 std::to_string(region.start) + ' ' + std::to_string(region.end) +
                 (version >= 3 ? ' ' + pitchText(assets[pad].pitch) : std::string{}) +
                 (version >= 4 ? ' ' + modeText(assets[pad].reverse, assets[pad].loop, assets[pad].gate)
                               : std::string{}) +
                 (version >= 5 ? ' ' + std::to_string(assets[pad].choke) : std::string{}) +
                 (version >= 8 ? std::string{' ', soundProfileCodes[static_cast<std::size_t>(assets[pad].profile)]}
                               : std::string{}) +
                 (version >= 9 ? std::string{' ', static_cast<char>('0' + assets[pad].color)} : std::string{}) + '\n';
    }
    const auto format = version >= 9 ? kitFormatV9 : version == 8 ? kitFormatV8 : version == 7 ? kitFormatV7 : version == 6 ? kitFormatV6
                      : version == 5 ? kitFormatV5
                      : version == 4 ? kitFormatV4
                      : version == 3 ? kitFormatV3 : kitFormatV2;
    if (!writeFile(staging / layoutName, lines.data(), lines.size()) ||
        !writeFile(staging / formatName, format.data(), format.size())) {
        error = "Could not write kit pad layout";
        return false;
    }
    return true;
}

// The root is reserved by create_directory. Only files staged by this save
// belong to this cleanup, and the generation is published by one rename.
struct NewKit {
    const fs::path& root;
    const fs::path& staging;
    bool stagingOwned = false;
    bool published = false;

    ~NewKit() {
        if (!published) {
            std::error_code error;
            if (stagingOwned) {
                fs::remove_all(staging, error);
            }
            fs::remove(root, error);
        }
    }
};
}

std::string formatPattern(const Pattern& pattern) {
    bool micro = false;
    for (std::size_t i = 0; i < pattern.count; ++i) {
        micro = micro || pattern.events[i].micro != 0;
    }
    std::string text{micro ? patternHeaderV2 : patternHeader};
    text += "bpm " + std::to_string(pattern.bpm) + "\nswing " + std::to_string(pattern.swing) + "\nbars " +
            std::to_string(pattern.bars) + "\n";
    for (std::size_t i = 0; i < pattern.count; ++i) {
        const auto& event = pattern.events[i];
        text += std::string{padId(event.pad).data()} + ' ' + std::to_string(event.tick) + ' ' +
                std::to_string(event.velocity);
        if (micro) {
            text += ' ';
            text += event.micro == 0 ? std::string{"0"}
                                     : (event.micro > 0 ? "+" : "-") + std::to_string(event.micro > 0 ? event.micro : -event.micro);
        }
        text += '\n';
    }
    return text;
}

bool parsePattern(std::string_view text, Pattern& out, std::string& error) {
    error = "Invalid kit pattern";
    const bool v2 = text.substr(0, patternHeaderV2.size()) == patternHeaderV2;
    if (!v2 && text.substr(0, patternHeader.size()) != patternHeader) {
        error = "Unsupported kit pattern format";
        return false;
    }
    std::size_t offset = patternHeader.size();
    const auto nextLine = [&](std::string_view& line) {
        const auto newline = text.find('\n', offset);
        if (newline == std::string_view::npos) {
            return false;
        }
        line = text.substr(offset, newline - offset);
        offset = newline + 1;
        return true;
    };
    // Decimal without sign or leading zeros; ticks reach 15359 with four bars.
    const auto number = [](std::string_view value, std::uint32_t limit) -> std::optional<std::uint32_t> {
        if (value.empty() || value.size() > 5 || (value.size() > 1 && value.front() == '0')) {
            return std::nullopt;
        }
        std::uint32_t parsed = 0;
        const auto [end, result] = std::from_chars(value.data(), value.data() + value.size(), parsed);
        if (result != std::errc{} || end != value.data() + value.size() || parsed > limit) {
            return std::nullopt;
        }
        return parsed;
    };
    // "0" or a sign followed by 1..maxMicro without leading zeros.
    const auto signedMicro = [&](std::string_view value) -> std::optional<int> {
        if (value == "0") {
            return 0;
        }
        if (value.size() < 2 || (value[0] != '+' && value[0] != '-')) {
            return std::nullopt;
        }
        const auto magnitude = number(value.substr(1), static_cast<std::uint32_t>(maxMicro));
        if (!magnitude || *magnitude == 0) {
            return std::nullopt;
        }
        return value[0] == '-' ? -static_cast<int>(*magnitude) : static_cast<int>(*magnitude);
    };
    const auto setting = [&](std::string_view name, std::uint32_t low, std::uint32_t high) -> std::optional<std::uint32_t> {
        std::string_view line;
        if (!nextLine(line) || line.size() <= name.size() || line.substr(0, name.size()) != name ||
            line[name.size()] != ' ') {
            return std::nullopt;
        }
        const auto value = number(line.substr(name.size() + 1), high);
        return value && *value >= low ? value : std::nullopt;
    };
    Pattern pattern;
    const auto bpm = setting("bpm", minBpm, maxBpm);
    const auto swing = bpm ? setting("swing", minSwing, maxSwing) : std::nullopt;
    const auto bars = swing ? setting("bars", 1, maxBars) : std::nullopt;
    if (!bars) {
        return false;
    }
    pattern.bpm = static_cast<int>(*bpm);
    pattern.swing = static_cast<int>(*swing);
    pattern.bars = *bars;
    std::string_view line;
    std::optional<SequenceEvent> previous;
    while (offset < text.size()) {
        // Single-space separated: PAD TICK VELOCITY, plus MICRO in version 2.
        if (!nextLine(line)) {
            return false;
        }
        std::array<std::string_view, 4> fields{};
        std::size_t field = 0;
        std::size_t start = 0;
        bool valid = true;
        for (std::size_t i = 0; i <= line.size() && valid; ++i) {
            if (i == line.size() || line[i] == ' ') {
                valid = field < fields.size() && i > start;
                if (valid) {
                    fields[field++] = line.substr(start, i - start);
                }
                start = i + 1;
            }
        }
        if (!valid || field != (v2 ? 4U : 3U)) {
            return false;
        }
        const auto pad = parsePadId(fields[0]);
        const auto tick = number(fields[1], pattern.lengthTicks() - 1);
        const auto velocity = number(fields[2], maxVelocity);
        const auto micro = v2 ? signedMicro(fields[3]) : std::optional<int>{0};
        if (!pad || !tick || !velocity || *velocity == 0 || !micro) {
            return false;
        }
        const SequenceEvent event{*tick, static_cast<std::uint8_t>(*pad), static_cast<std::uint8_t>(*velocity),
                                  static_cast<std::int16_t>(*micro)};
        // Stable order: by tick, then pad, without duplicates.
        if (previous && (event.tick < previous->tick || (event.tick == previous->tick && event.pad <= previous->pad))) {
            return false;
        }
        if (!pattern.insert(event)) {
            return false;
        }
        previous = event;
    }
    out = pattern;
    error.clear();
    return true;
}

bool loadKitPatterns(const char* directory, std::span<Pattern> patterns, std::string& error) {
    if (patterns.size() != maxPatterns) {
        error = "Invalid pattern count";
        return false;
    }
    try {
        // About 128 KiB: heap, not the worker's stack.
        std::vector<Pattern> loaded(maxPatterns);
        for (std::size_t index = 0; index < maxPatterns; ++index) {
            const auto file = fs::path{directory} / generationName / patternFile(index);
            if (!pathPresent(file)) {
                continue;
            }
            std::string text;
            if (!readSmallFile(file, maxPatternBytes, text)) {
                error = "Invalid kit pattern " + std::to_string(index + 1);
                return false;
            }
            if (!parsePattern(text, loaded[index], error)) {
                error += " " + std::to_string(index + 1);
                return false;
            }
        }
        std::copy(loaded.begin(), loaded.end(), patterns.begin());
        return true;
    } catch (const std::exception& ex) {
        error = ex.what();
        return false;
    }
}

std::string formatSong(const PatternChain& chain) {
    std::string text{songHeader};
    const auto count = std::min(chain.count, chain.slots.size());
    for (std::size_t entry = 0; entry < count; ++entry) {
        std::array<char, 8> line{};
        std::snprintf(line.data(), line.size(), "PTN%02u\n", static_cast<unsigned>(chain.slots[entry] + 1));
        text += line.data();
    }
    return text;
}

bool parseSong(std::string_view text, PatternChain& out, std::string& error) {
    error = "Invalid kit song";
    if (text.size() > maxSongBytes) {
        return false;
    }
    if (text.substr(0, songHeader.size()) != songHeader) {
        error = "Unsupported kit song format";
        return false;
    }
    PatternChain chain;
    std::size_t offset = songHeader.size();
    while (offset < text.size()) {
        const auto newline = text.find('\n', offset);
        if (newline == std::string_view::npos || chain.count == chain.slots.size()) {
            return false;
        }
        // Exactly "PTN" and two digits, 01..16.
        const auto line = text.substr(offset, newline - offset);
        offset = newline + 1;
        if (line.size() != 5 || line.substr(0, 3) != "PTN" || line[3] < '0' || line[3] > '9' ||
            line[4] < '0' || line[4] > '9') {
            return false;
        }
        const auto number = static_cast<std::size_t>((line[3] - '0') * 10 + (line[4] - '0'));
        if (number < 1 || number > maxPatterns) {
            return false;
        }
        chain.slots[chain.count++] = static_cast<std::uint8_t>(number - 1);
    }
    if (chain.count == 0) {
        return false; // An empty chain is saved without a file.
    }
    out = chain;
    error.clear();
    return true;
}

std::string formatFx(const MasterFxSettings& settings) {
    // Version 1 unless one of the FX-05 settings is used (older builds then reject it).
    bool v2 = false;
    for (std::size_t i = fxKeysV1; i < fxKeys.size(); ++i) {
        v2 = v2 || settings.get(fxKeys[i].param) != MasterFxSettings::defaultValue(fxKeys[i].param);
    }
    std::string text{v2 ? fxHeaderV2 : fxHeader};
    for (std::size_t i = 0; i < (v2 ? fxKeys.size() : fxKeysV1); ++i) {
        const auto& key = fxKeys[i];
        text += key.name;
        text += ' ';
        text += std::to_string(settings.get(key.param));
        text += '\n';
    }
    return text;
}

bool parseFx(std::string_view text, MasterFxSettings& out, std::string& error) {
    error = "Invalid kit FX";
    if (text.size() > maxFxBytes) {
        return false;
    }
    const bool v2 = text.substr(0, fxHeaderV2.size()) == fxHeaderV2;
    if (!v2 && text.substr(0, fxHeader.size()) != fxHeader) {
        error = "Unsupported kit FX format";
        return false;
    }
    MasterFxSettings settings;
    std::size_t offset = fxHeader.size();
    for (std::size_t i = 0; i < (v2 ? fxKeys.size() : fxKeysV1); ++i) {
        const auto& key = fxKeys[i];
        const auto newline = text.find('\n', offset);
        if (newline == std::string_view::npos) {
            return false;
        }
        const auto line = text.substr(offset, newline - offset);
        offset = newline + 1;
        // Exactly "key value": the expected key, one space, a decimal integer
        // without leading zeros; only gain may be negative ("-0" is not allowed).
        if (line.size() <= key.name.size() + 1 || line.substr(0, key.name.size()) != key.name ||
            line[key.name.size()] != ' ') {
            return false;
        }
        auto number = line.substr(key.name.size() + 1);
        const bool negative = !number.empty() && number.front() == '-';
        if (negative) {
            if (key.param != MasterFxParam::GainDb && key.param != MasterFxParam::IsoLow &&
                key.param != MasterFxParam::IsoMid && key.param != MasterFxParam::IsoHigh) {
                return false;
            }
            number.remove_prefix(1);
        }
        if (number.empty() || number.size() > 3 || (number.size() > 1 && number.front() == '0') ||
            (negative && number == "0") ||
            !std::all_of(number.begin(), number.end(), [](char c) { return c >= '0' && c <= '9'; })) {
            return false;
        }
        int value = 0;
        std::from_chars(number.data(), number.data() + number.size(), value);
        if (!settings.set(key.param, negative ? -value : value)) {
            return false;
        }
    }
    if (offset != text.size()) {
        return false; // extra lines
    }
    out = settings;
    error.clear();
    return true;
}

bool loadKitFx(const char* directory, MasterFxSettings& settings, std::string& error) {
    try {
        const auto generation = fs::path{directory} / generationName;
        const auto file = generation / fxName;
        std::string format;
        const bool known = pathPresent(generation / formatName) && readSmallFile(generation / formatName, 64, format);
        const bool v6 = known && format == kitFormatV6;
        const bool v7 = known && (format == kitFormatV7 || format == kitFormatV8 || format == kitFormatV9);
        if (!pathPresent(file)) {
            if (v6) {
                error = "Kit format 6 without FX";
                return false;
            }
            settings = MasterFxSettings{};
            return true;
        }
        if (!v6 && !v7) {
            error = "Kit FX need format 6, 7, 8 or 9";
            return false;
        }
        std::string text;
        if (!readSmallFile(file, maxFxBytes, text)) {
            error = "Invalid kit FX";
            return false;
        }
        return parseFx(text, settings, error);
    } catch (const std::exception& ex) {
        error = ex.what();
        return false;
    }
}

namespace {
// Decimal integer in [minimum, maximum]: no leading zeros, no '+', no "-0".
std::optional<int> parseBoundedInt(std::string_view text, int minimum, int maximum) {
    const bool negative = !text.empty() && text.front() == '-';
    if (negative) {
        text.remove_prefix(1);
    }
    if (text.empty() || text.size() > 3 || (text.size() > 1 && text.front() == '0') || (negative && text == "0") ||
        !std::all_of(text.begin(), text.end(), [](char c) { return c >= '0' && c <= '9'; })) {
        return std::nullopt;
    }
    int value = 0;
    std::from_chars(text.data(), text.data() + text.size(), value);
    value = negative ? -value : value;
    if (value < minimum || value > maximum) {
        return std::nullopt;
    }
    return value;
}
}

std::string formatMixer(const MixerSettings& settings) {
    // Minimal version: 3 if buses are used (ADR-033), 2 if a low cut is (ADR-031), else 1.
    const bool ducking = settings.ducking();
    const bool routed = ducking ||
                        std::any_of(settings.pads.begin(), settings.pads.end(),
                                    [](const PadChannel& channel) { return channel.bus != 0; }) ||
                        std::any_of(settings.buses.begin(), settings.buses.end(),
                                    [](const BusChannel& bus) { return bus != BusChannel{}; });
    const bool cuts = routed || std::any_of(settings.pads.begin(), settings.pads.end(),
                                            [](const PadChannel& channel) { return channel.lowCut != 0; });
    std::string text{ducking ? mixerHeaderV4 : routed ? mixerHeaderV3 : cuts ? mixerHeaderV2 : mixerHeader};
    for (std::size_t pad = 0; pad < settings.pads.size(); ++pad) {
        const auto& channel = settings.pads[pad];
        if (channel == PadChannel{}) {
            continue;
        }
        text += padId(pad).data();
        text += ' ' + std::to_string(channel.volumeDb) + ' ' + std::to_string(channel.pan) + ' ';
        if (cuts) {
            text += std::to_string(channel.lowCut) + ' ';
        }
        if (routed) {
            text += channel.bus == 0 ? '-' : static_cast<char>('A' + channel.bus - 1);
            text += ' ';
        }
        text += channel.mute && channel.solo ? "MS" : channel.mute ? "M" : channel.solo ? "S" : "-";
        text += '\n';
    }
    for (std::size_t bus = 0; routed && bus < settings.buses.size(); ++bus) {
        const auto& channel = settings.buses[bus];
        // The depth goes on the DUCK line.
        if (BusChannel{channel.volumeDb, channel.mute, channel.filter, channel.drive} == BusChannel{}) {
            continue;
        }
        text += "BUS";
        text += static_cast<char>('A' + bus);
        text += ' ' + std::to_string(channel.volumeDb) + ' ' + std::to_string(channel.filter) + ' ' +
                std::to_string(channel.drive) + (channel.mute ? " M\n" : " -\n");
    }
    if (ducking) {
        text += "DUCK ";
        text += settings.duckKey == noDuckKey ? std::string{"-"} : std::string{padId(static_cast<std::size_t>(settings.duckKey)).data()};
        text += ' ' + std::to_string(settings.duckRelease);
        for (const auto& bus : settings.buses) {
            text += ' ' + std::to_string(bus.duck);
        }
        text += '\n';
    }
    return text;
}

bool parseMixer(std::string_view text, MixerSettings& out, std::string& error) {
    error = "Invalid kit mixer";
    if (text.size() > maxMixerBytes) {
        return false;
    }
    const bool v4 = text.substr(0, mixerHeaderV4.size()) == mixerHeaderV4;
    const bool v3 = v4 || text.substr(0, mixerHeaderV3.size()) == mixerHeaderV3;
    const bool v2 = text.substr(0, mixerHeaderV2.size()) == mixerHeaderV2;
    if (!v3 && !v2 && text.substr(0, mixerHeader.size()) != mixerHeader) {
        error = "Unsupported kit mixer format";
        return false;
    }
    MixerSettings settings;
    std::optional<std::size_t> previous;
    std::optional<std::size_t> previousBus;
    bool ducked = false;
    std::size_t offset = mixerHeader.size();
    const std::size_t fieldCount = v3 ? 6 : v2 ? 5 : 4;
    if (offset == text.size()) {
        return false; // neutral channels are saved without a file
    }
    while (offset < text.size()) {
        const auto newline = text.find('\n', offset);
        if (newline == std::string_view::npos) {
            return false;
        }
        const auto line = text.substr(offset, newline - offset);
        offset = newline + 1;
        // Fields separated by single spaces: pad lines have 4 (v1), 5 (v2) or 6 (v3);
        // bus lines (v3 only, after the pads) have 5.
        std::array<std::string_view, 6> fields{};
        std::size_t count = 0;
        std::size_t start = 0;
        for (std::size_t i = 0; i <= line.size(); ++i) {
            if (i == line.size() || line[i] == ' ') {
                if (count == fields.size() || i == start) {
                    return false;
                }
                fields[count++] = line.substr(start, i - start);
                start = i + 1;
            }
        }
        if (ducked) {
            return false; // DUCK is the last line
        }
        if (v4 && count == 6 && fields[0] == "DUCK") {
            const auto key = fields[1] == "-" ? std::optional<std::size_t>{performPadCount} : parsePadId(fields[1]);
            const auto release = key ? parseBoundedInt(fields[2], duckReleases.front(), duckReleases.back())
                                     : std::nullopt;
            if (!release || duckReleaseIndex(*release) < 0) {
                return false;
            }
            for (std::size_t bus = 0; bus < settings.buses.size(); ++bus) {
                const auto depth = parseBoundedInt(fields[3 + bus], 0, maxBusDuck);
                if (!depth) {
                    return false;
                }
                settings.buses[bus].duck = *depth;
            }
            settings.duckKey = *key == performPadCount ? noDuckKey : static_cast<int>(*key);
            settings.duckRelease = *release;
            if (!settings.ducking()) {
                return false; // the writer never stores neutral ducking
            }
            ducked = true;
            continue;
        }
        if (v3 && count == 5 && fields[0].size() == 4 && fields[0].substr(0, 3) == "BUS" && fields[0][3] >= 'A' &&
            fields[0][3] <= 'C') {
            const auto bus = static_cast<std::size_t>(fields[0][3] - 'A');
            const auto volume = parseBoundedInt(fields[1], minPadVolumeDb, maxPadVolumeDb);
            const auto filter = volume ? parseBoundedInt(fields[2], 0, maxBusFilter) : std::nullopt;
            const auto drive = filter ? parseBoundedInt(fields[3], 0, maxBusDrive) : std::nullopt;
            if (!drive || (previousBus && bus <= *previousBus) || (fields[4] != "-" && fields[4] != "M")) {
                return false;
            }
            const BusChannel channel{*volume, fields[4] == "M", *filter, *drive};
            if (channel == BusChannel{}) {
                return false;
            }
            settings.buses[bus] = channel;
            previousBus = bus;
            continue;
        }
        if (previousBus) {
            return false; // pads come before buses
        }
        const auto pad = count == fieldCount ? parsePadId(fields[0]) : std::nullopt;
        const auto volume = pad ? parseBoundedInt(fields[1], minPadVolumeDb, maxPadVolumeDb) : std::nullopt;
        const auto pan = volume ? parseBoundedInt(fields[2], minPadPan, maxPadPan) : std::nullopt;
        const auto cut = !pan ? std::nullopt
                       : v2 || v3 ? parseBoundedInt(fields[3], 0, padLowCuts.back())
                                  : std::optional<int>{0};
        std::optional<int> bus = 0;
        if (v3) {
            const auto& code = fields[4];
            bus = code == "-" ? std::optional<int>{0}
                : code.size() == 1 && code[0] >= 'A' && code[0] <= 'C' ? std::optional<int>{code[0] - 'A' + 1}
                                                                          : std::nullopt;
        }
        const auto& state = fields[fieldCount - 1];
        if (!cut || !bus || lowCutIndex(*cut) < 0 || (previous && *pad <= *previous) ||
            (state != "-" && state != "M" && state != "S" && state != "MS")) {
            return false;
        }
        const PadChannel channel{*volume, *pan, state.front() == 'M', state.back() == 'S', *cut, *bus};
        if (channel == PadChannel{}) {
            return false; // the writer never stores a neutral channel
        }
        settings.pads[*pad] = channel;
        previous = pad;
    }
    if (v4 && !ducked) {
        return false;
    }
    out = settings;
    error.clear();
    return true;
}

bool loadKitMixer(const char* directory, MixerSettings& settings, std::string& error) {
    try {
        const auto generation = fs::path{directory} / generationName;
        const auto file = generation / mixerName;
        std::string format;
        const bool known = pathPresent(generation / formatName) && readSmallFile(generation / formatName, 64, format);
        const bool v7 = known && format == kitFormatV7;
        const bool v8 = known && (format == kitFormatV8 || format == kitFormatV9);
        if (!pathPresent(file)) {
            if (v7) {
                error = "Kit format 7 without mixer";
                return false;
            }
            settings = MixerSettings{};
            return true;
        }
        if (!v7 && !v8) {
            error = "Kit mixer needs format 7 or 8";
            return false;
        }
        std::string text;
        if (!readSmallFile(file, maxMixerBytes, text)) {
            error = "Invalid kit mixer";
            return false;
        }
        return parseMixer(text, settings, error);
    } catch (const std::exception& ex) {
        error = ex.what();
        return false;
    }
}

bool loadKitSong(const char* directory, PatternChain& chain, std::string& error) {
    try {
        const auto file = fs::path{directory} / generationName / songName;
        if (!pathPresent(file)) {
            chain = PatternChain{};
            return true;
        }
        std::string text;
        if (!readSmallFile(file, maxSongBytes, text)) {
            error = "Invalid kit song";
            return false;
        }
        return parseSong(text, chain, error);
    } catch (const std::exception& ex) {
        error = ex.what();
        return false;
    }
}

bool loadKitPattern(const char* directory, Pattern& pattern, std::string& error) {
    try {
        const auto file = fs::path{directory} / generationName / patternName;
        if (!pathPresent(file)) {
            pattern = Pattern{};
            return true;
        }
        std::string text;
        if (!readSmallFile(file, maxPatternBytes, text)) {
            error = "Invalid kit pattern";
            return false;
        }
        return parsePattern(text, pattern, error);
    } catch (const std::exception& ex) {
        error = ex.what();
        return false;
    }
}

bool wholeClipKit(const audio::KitAssets& assets) noexcept {
    for (std::size_t pad = 0; pad < assets.size(); ++pad) {
        if (!assets[pad]) {
            continue;
        }
        if (!assets[pad].wholeClip()) {
            return false;
        }
        for (std::size_t other = pad + 1; other < assets.size(); ++other) {
            if (assets[other].asset == assets[pad].asset) {
                return false;
            }
        }
    }
    return true;
}

bool loadPerformKit(const char* directory, KitPaths& paths, std::string& error, KitNames* names) {
    try {
        const fs::path generation = fs::path{directory} / generationName;
        if (!fs::is_directory(fs::symlink_status(generation))) {
            error = "No complete Perform kit generation";
            return false;
        }

        const auto layoutFile = generation / layoutName;
        if (!fs::is_regular_file(fs::symlink_status(layoutFile))) {
            error = "Missing kit pad layout";
            return false;
        }
        Layout layout{};
        std::ifstream input{layoutFile, std::ios::binary};
        input.read(layout.data(), static_cast<std::streamsize>(layout.size()));
        const auto entries = input.gcount();
        if ((entries != static_cast<std::streamsize>(layout.size()) &&
             entries != static_cast<std::streamsize>(performBankSize)) ||
            input.bad() || input.peek() != std::char_traits<char>::eof()) {
            error = "Invalid kit pad layout";
            return false;
        }

        KitPaths loaded;
        KitNames labels;
        bool hasPads = false;
        for (std::size_t pad = 0; pad < static_cast<std::size_t>(entries); ++pad) {
            if (layout[pad] == '0') {
                continue;
            }
            const auto file = generation / padFilename(pad);
            if (layout[pad] != '1' || !fs::is_regular_file(fs::symlink_status(file))) {
                error = "Invalid or missing kit entry: " + file.filename().string();
                return false;
            }
            hasPads = true;
            loaded[pad] = file.string();
            if (names != nullptr) {
                labels[pad] = readLabel(generation / (padFilename(pad) + ".name"));
            }
        }
        if (!hasPads) {
            error = "Perform kit has no samples";
            return false;
        }
        paths = std::move(loaded);
        if (names != nullptr) {
            *names = std::move(labels);
        }
        return true;
    } catch (const std::exception& ex) {
        error = ex.what();
        return false;
    }
}

bool loadKitLayout(const char* directory, KitLayout& layout, std::string& error) {
    try {
        const fs::path generation = fs::path{directory} / generationName;
        if (!fs::is_directory(fs::symlink_status(generation))) {
            error = "No complete Perform kit generation";
            return false;
        }
        if (pathPresent(generation / formatName)) {
            return loadRegionKit(generation, layout, error);
        }
        KitPaths paths;
        KitNames names;
        if (!loadPerformKit(directory, paths, error, &names)) {
            return false;
        }
        KitLayout loaded;
        for (std::size_t pad = 0; pad < paths.size(); ++pad) {
            if (!paths[pad].empty()) {
                loaded.pads[pad] = {loaded.samples.size(), std::nullopt, 0, false, false, false, 0, true};
                loaded.samples.push_back(std::move(paths[pad]));
                loaded.names.push_back(std::move(names[pad]));
            }
        }
        layout = std::move(loaded);
        return true;
    } catch (const std::exception& ex) {
        error = ex.what();
        return false;
    }
}

bool prepareKitLayout(const KitLayout& layout, int rate, audio::KitAssets& assets, std::string& error) {
    try {
        std::vector<std::shared_ptr<const audio::PerformAsset>> prepared(layout.samples.size());
        audio::KitAssets result;
        std::size_t bytes = 0;
        for (std::size_t pad = 0; pad < layout.pads.size(); ++pad) {
            const auto& entry = layout.pads[pad];
            if (!entry.assigned) {
                continue;
            }
            if (entry.sample >= layout.samples.size()) {
                error = "Invalid kit sample reference";
                return false;
            }
            auto& asset = prepared[entry.sample];
            if (!asset) {
                const auto& path = layout.samples[entry.sample];
                asset = audio::preparePerformAsset(path.c_str(), rate,
                    entry.sample < layout.names.size() ? std::string_view{layout.names[entry.sample]}
                                                       : std::string_view{});
                if (!asset) {
                    error = "Rejected WAV for " + fs::path{path}.filename().string();
                    return false;
                }
                bytes += asset->wav.size() + asset->clip.bytes();
                if (bytes > audio::maxPerformKitBytes) {
                    error = "Kit exceeds the audio memory limit";
                    return false;
                }
            }
            if (!validPadPitch(entry.pitch) || entry.choke < 0 || entry.choke > audio::maxChokeGroup) {
                error = std::string{"Invalid pitch for "} + padId(pad).data();
                return false;
            }
            if (entry.region) {
                auto pad_ = audio::regionPad(asset, *entry.region);
                if (!pad_) {
                    error = std::string{"Invalid region for "} + padId(pad).data();
                    return false;
                }
                result[pad] = std::move(*pad_);
            } else {
                result[pad] = audio::wholePad(asset);
            }
            result[pad].pitch = static_cast<std::int8_t>(entry.pitch);
            result[pad].reverse = entry.reverse;
            result[pad].loop = entry.loop;
            result[pad].gate = entry.gate;
            result[pad].choke = static_cast<std::uint8_t>(entry.choke);
            if (entry.profile >= SoundProfile::Count) {
                error = std::string{"Invalid profile for "} + padId(pad).data();
                return false;
            }
            result[pad].profile = entry.profile;
            if (entry.color < 0 || entry.color > maxPadColor) {
                error = std::string{"Invalid colour for "} + padId(pad).data();
                return false;
            }
            result[pad].color = static_cast<std::uint8_t>(entry.color);
        }
        assets = std::move(result);
        return true;
    } catch (const std::exception& ex) {
        error = ex.what();
        return false;
    }
}

bool savePerformAssets(const char* directory, const audio::KitAssets& assets, std::string& error,
                       std::span<const Pattern> patterns, const PatternChain& song, const MasterFxSettings& fx,
                       const MixerSettings& mixer) {
    try {
        if (!fx.valid() || !mixer.valid()) {
            error = fx.valid() ? "Invalid mixer channels" : "Invalid master FX";
            return false;
        }
        const bool hasFx = fx != MasterFxSettings{};
        const bool hasMixer = mixer != MixerSettings{};
        if (song.count > song.slots.size() ||
            std::any_of(song.slots.begin(), song.slots.begin() + static_cast<std::ptrdiff_t>(std::min(song.count, song.slots.size())),
                        [](std::uint8_t slot) { return slot >= maxPatterns; })) {
            error = "Invalid song chain";
            return false;
        }
        Layout layout{};
        bool hasPads = false;
        for (std::size_t pad = 0; pad < assets.size(); ++pad) {
            layout[pad] = assets[pad] ? '1' : '0';
            hasPads |= static_cast<bool>(assets[pad]);
        }
        if (!hasPads) {
            error = "Assign at least one WAV before saving a kit";
            return false;
        }
        const fs::path root{directory};
        const auto staging = root / stagingName;
        if (!fs::create_directory(root)) {
            error = "Kit destination already exists";
            return false;
        }
        NewKit kit{root, staging};
        if (!fs::create_directory(staging)) {
            error = "Could not create kit staging directory";
            return false;
        }
        kit.stagingOwned = true;
        for (std::size_t index = 0; index < patterns.size() && index < maxPatterns; ++index) {
            if (patterns[index].count == 0) {
                continue;
            }
            const auto text = formatPattern(patterns[index]);
            if (!writeFile(staging / patternFile(index), text.data(), text.size())) {
                error = "Could not write kit pattern " + std::to_string(index + 1);
                return false;
            }
        }
        if (song.count != 0) {
            const auto text = formatSong(song);
            if (!writeFile(staging / songName, text.data(), text.size())) {
                error = "Could not write kit song";
                return false;
            }
        }
        if (hasFx) {
            const auto text = formatFx(fx);
            if (!writeFile(staging / fxName, text.data(), text.size())) {
                error = "Could not write kit FX";
                return false;
            }
        }
        if (hasMixer) {
            const auto text = formatMixer(mixer);
            if (!writeFile(staging / mixerName, text.data(), text.size())) {
                error = "Could not write kit mixer";
                return false;
            }
        }
        const bool gated = std::any_of(assets.begin(), assets.end(),
                                       [](const audio::KitPad& pad) { return pad && (pad.gate || pad.choke != 0); });
        const bool moded = gated || std::any_of(assets.begin(), assets.end(),
                                                [](const audio::KitPad& pad) { return pad && (pad.reverse || pad.loop); });
        const bool pitched = std::any_of(assets.begin(), assets.end(),
                                         [](const audio::KitPad& pad) { return pad && pad.pitch != 0; });
        const bool profiled = std::any_of(assets.begin(), assets.end(), [](const audio::KitPad& pad) {
            return pad && pad.profile != SoundProfile::Clean;
        });
        const bool colored = std::any_of(assets.begin(), assets.end(),
                                         [](const audio::KitPad& pad) { return pad && pad.color != 0; });
        if (colored || profiled || hasMixer || hasFx || moded || pitched || !wholeClipKit(assets)) {
            // Profiles need v8, mixer channels v7, FX v6, gate/choke v5, reverse/loop v4,
            // pitch v3 and Chop pads v2; plain kits keep the format older builds read.
            const int version = colored ? 9 : profiled ? 8 : hasMixer ? 7 : hasFx ? 6 : gated ? 5 : moded ? 4 : pitched ? 3 : 2;
            if (!writeRegionKit(staging, assets, version, error)) {
                return false;
            }
            fs::rename(staging, root / generationName);
            kit.published = true;
            return true;
        }
        for (std::size_t pad = 0; pad < assets.size(); ++pad) {
            if (!assets[pad]) {
                continue;
            }
            const auto name = padFilename(pad);
            const auto& asset = *assets[pad].asset;
            if (!writeFile(staging / name, asset.wav.data(), asset.wav.size())) {
                error = "Could not write " + name;
                return false;
            }
            if (!asset.name.empty() && !writeFile(staging / (name + ".name"), asset.name.data(), asset.name.size())) {
                error = "Could not write label for " + name;
                return false;
            }
        }
        if (!writeFile(staging / layoutName, layout.data(), layout.size())) {
            error = "Could not write kit pad layout";
            return false;
        }

        fs::rename(staging, root / generationName);
        kit.published = true;
        return true;
    } catch (const std::exception& ex) {
        error = ex.what();
        return false;
    }
}

bool preparePerformKit(const PerformWavPaths& paths, int rate, audio::KitAssets& assets,
                       std::string& error, const KitNames* names) {
    try {
        audio::KitAssets prepared;
        std::size_t bytes = 0;
        for (std::size_t pad = 0; pad < paths.size(); ++pad) {
            if (paths[pad] == nullptr) {
                continue;
            }
            auto asset = audio::preparePerformAsset(paths[pad], rate,
                names == nullptr ? std::string_view{} : std::string_view{(*names)[pad]});
            if (!asset) {
                error = "Rejected WAV for " + padFilename(pad);
                return false;
            }
            bytes += asset->wav.size() + asset->clip.bytes();
            if (bytes > audio::maxPerformKitBytes) {
                error = "Kit exceeds the audio memory limit";
                return false;
            }
            prepared[pad] = audio::wholePad(std::move(asset));
        }
        assets = std::move(prepared);
        return true;
    } catch (const std::exception& ex) {
        error = ex.what();
        return false;
    }
}

bool savePerformKit(const char* directory, const PerformWavPaths& paths, std::string& error) {
    audio::KitAssets assets;
    return preparePerformKit(paths, 48000, assets, error) && savePerformAssets(directory, assets, error);
}

}
