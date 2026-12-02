// Sampler features from docs/research/SAMPLERS_REFERENCIA.md (ADR-036..039) that
// need the audio and storage layers: PCM24 import, sidechain ducking, flatten
// (offline pad render), kit v9 colours, mixer v4 text, skip-back, note repeat
// in the callback and the hit history queue. Runs on the SDL dummy audio driver.
#include "audio/beat_export.hpp"
#include "audio/diagnostic_tone.hpp"
#include "audio/wav_clip.hpp"
#include "storage/perform_kit.hpp"
#include "ui/desktop_library.hpp"

#include <SDL.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace {
std::atomic<bool> watchHeap{false};
std::atomic<unsigned> heapOperations{0};
void noteHeap() noexcept {
    if (watchHeap.load(std::memory_order_relaxed)) {
        heapOperations.fetch_add(1, std::memory_order_relaxed);
    }
}
} // namespace

void* operator new(std::size_t size) {
    noteHeap();
    if (void* memory = std::malloc(size == 0 ? 1 : size)) {
        return memory;
    }
    throw std::bad_alloc{};
}
void* operator new[](std::size_t size) {
    noteHeap();
    if (void* memory = std::malloc(size == 0 ? 1 : size)) {
        return memory;
    }
    throw std::bad_alloc{};
}
void operator delete(void* memory) noexcept {
    noteHeap();
    std::free(memory);
}
void operator delete[](void* memory) noexcept {
    noteHeap();
    std::free(memory);
}
void operator delete(void* memory, std::size_t) noexcept { ::operator delete(memory); }
void operator delete[](void* memory, std::size_t) noexcept { ::operator delete[](memory); }

namespace {
using namespace pocket_lofi;
using namespace pocket_lofi::audio;
namespace fs = std::filesystem;

#define CHECK(condition)                                                                       \
    do {                                                                                       \
        if (!(condition)) {                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition); \
            return false;                                                                      \
        }                                                                                      \
    } while (false)

void put16(std::vector<Uint8>& bytes, std::size_t at, std::uint32_t value) {
    bytes[at] = static_cast<Uint8>(value);
    bytes[at + 1] = static_cast<Uint8>(value >> 8);
}
void put32(std::vector<Uint8>& bytes, std::size_t at, std::uint32_t value) {
    put16(bytes, at, value & 0xffffU);
    put16(bytes, at + 2, value >> 16);
}

struct WavSpec {
    std::uint16_t tag = 1;      // 1 PCM, 3 float, 0xFFFE extensible
    std::uint16_t bits = 24;
    std::uint16_t channels = 1;
    std::uint32_t rate = 48'000;
    std::uint16_t validBits = 24; // extensible only
    std::uint16_t subformat = 1;  // extensible only: 1 PCM, 3 float
};

// A RIFF WAV whose sample i (all channels) is value(i), a signed integer of spec.bits.
template <typename Value>
std::vector<Uint8> makeWav(const WavSpec& spec, std::uint32_t frames, Value value) {
    const bool extensible = spec.tag == 0xFFFEU;
    const std::uint32_t fmtBytes = extensible ? 40 : 16;
    const std::uint32_t sampleBytes = spec.bits / 8;
    const std::uint32_t dataBytes = frames * spec.channels * sampleBytes;
    const std::uint32_t pad = dataBytes & 1U;
    std::vector<Uint8> wav(12 + 8 + fmtBytes + 8 + dataBytes + pad, 0);
    std::memcpy(wav.data(), "RIFF", 4);
    put32(wav, 4, static_cast<std::uint32_t>(wav.size() - 8));
    std::memcpy(wav.data() + 8, "WAVEfmt ", 8);
    put32(wav, 16, fmtBytes);
    put16(wav, 20, spec.tag);
    put16(wav, 22, spec.channels);
    put32(wav, 24, spec.rate);
    put32(wav, 28, spec.rate * spec.channels * sampleBytes);
    put16(wav, 32, spec.channels * sampleBytes);
    put16(wav, 34, spec.bits);
    std::size_t at = 36;
    if (extensible) {
        put16(wav, 36, 22);
        put16(wav, 38, spec.validBits);
        put32(wav, 40, spec.channels == 1 ? 0x4U : 0x3U);
        // KSDATAFORMAT_SUBTYPE_*: the tag, then the fixed GUID tail.
        constexpr Uint8 tail[14] = {0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x80, 0x00, 0x00, 0xAA, 0x00, 0x38, 0x9B, 0x71};
        put16(wav, 44, spec.subformat);
        std::memcpy(wav.data() + 46, tail, sizeof(tail));
        at = 60;
    }
    std::memcpy(wav.data() + at, "data", 4);
    put32(wav, at + 4, dataBytes);
    at += 8;
    for (std::uint32_t frame = 0; frame < frames; ++frame) {
        const auto sample = static_cast<std::uint32_t>(static_cast<std::int32_t>(value(frame)));
        for (std::uint16_t channel = 0; channel < spec.channels; ++channel) {
            for (std::uint32_t byte = 0; byte < sampleBytes; ++byte) {
                wav[at++] = static_cast<Uint8>(sample >> (8 * byte));
            }
        }
    }
    return wav;
}

bool pcm24Import() {
    // 24-bit values survive: 37 LSB is below one 16-bit step. SDL's SIMD path scales
    // by 1/8388607, so allow a relative error of 1e-6.
    const auto fine = [](std::uint32_t frame) { return frame % 2 == 0 ? 37 : -0x400000; };
    WavClip clip;
    CHECK(clip.loadPcm16(makeWav(WavSpec{}, 4'800, fine), 48'000));
    CHECK(clip.frames() == 4'800 && clip.samples().size() == 9'600);
    const auto same = [](float value, double expected) {
        return std::fabs(static_cast<double>(value) - expected) <= 1e-6 * std::fabs(expected) + 1e-12;
    };
    CHECK(same(clip.samples()[0], 37.0 / 8388608.0) && clip.samples()[1] == clip.samples()[0] &&
          same(clip.samples()[2], -0.5));
    // Stereo at 44.1 kHz is converted to the output rate.
    WavSpec stereo;
    stereo.channels = 2;
    stereo.rate = 44'100;
    CHECK(clip.loadPcm16(makeWav(stereo, 44'100, [](std::uint32_t) { return 0x200000; }), 48'000));
    CHECK(clip.frames() == 48'000 && std::fabs(clip.samples()[48'000] - 0.25F) < 1e-3F); // resampler ripple
    // WAVE_FORMAT_EXTENSIBLE with the PCM subformat, 16 and 24 bit.
    WavSpec extensible;
    extensible.tag = 0xFFFEU;
    CHECK(clip.loadPcm16(makeWav(extensible, 480, fine), 48'000) && clip.frames() == 480 &&
          same(clip.samples()[2], -0.5));
    extensible.bits = extensible.validBits = 16;
    CHECK(clip.loadPcm16(makeWav(extensible, 480, [](std::uint32_t) { return -16384; }), 48'000) &&
          clip.samples()[0] == -0.5F);
    // 30 s of 24-bit stereo at 48 kHz (8.6 MB) fits.
    WavSpec long24;
    long24.channels = 2;
    CHECK(clip.loadPcm16(makeWav(long24, 30 * 48'000, [](std::uint32_t) { return 1000; }), 48'000) &&
          clip.frames() == 30 * 48'000);
    const auto kept = clip.frames();
    // Refused, leaving the clip unchanged: one frame over 30 s, a file over 12 MiB,
    // 32-bit and 8-bit PCM, float, extensible float or with fewer valid bits,
    // and a data chunk cut short.
    CHECK(!clip.loadPcm16(makeWav(long24, 30 * 48'000 + 1, [](std::uint32_t) { return 0; }), 48'000));
    WavSpec big = long24;
    big.rate = 96'000;
    CHECK(!clip.loadPcm16(makeWav(big, 22 * 96'000, [](std::uint32_t) { return 0; }), 48'000));
    WavSpec wide;
    wide.bits = 32;
    CHECK(!clip.loadPcm16(makeWav(wide, 480, [](std::uint32_t) { return 1; }), 48'000));
    WavSpec narrow;
    narrow.bits = 8;
    CHECK(!clip.loadPcm16(makeWav(narrow, 480, [](std::uint32_t) { return 1; }), 48'000));
    WavSpec floating;
    floating.tag = 3;
    floating.bits = 32;
    CHECK(!clip.loadPcm16(makeWav(floating, 480, [](std::uint32_t) { return 0; }), 48'000));
    WavSpec extensibleFloat;
    extensibleFloat.tag = 0xFFFEU;
    extensibleFloat.subformat = 3;
    CHECK(!clip.loadPcm16(makeWav(extensibleFloat, 480, fine), 48'000));
    WavSpec padded;
    padded.tag = 0xFFFEU;
    padded.validBits = 20;
    CHECK(!clip.loadPcm16(makeWav(padded, 480, fine), 48'000));
    auto cut = makeWav(WavSpec{}, 480, fine);
    cut.resize(cut.size() - 3);
    put32(cut, 4, static_cast<std::uint32_t>(cut.size() - 8));
    CHECK(!clip.loadPcm16(cut, 48'000));
    CHECK(clip.frames() == kept);
    return true;
}

std::vector<Uint8> monoPcm16(std::uint32_t frames, float level) {
    WavSpec spec;
    spec.bits = 16;
    return makeWav(spec, frames, [&](std::uint32_t) { return static_cast<int>(std::lround(level * 32768.0F)); });
}

bool sidechainDucking() {
    WavClip body;  // pad 1: a steady 0.5 on bus A
    WavClip kick;  // pad 0: the key, silent so only the bus is heard
    CHECK(body.loadPcm16(monoPcm16(48'000, 0.5F), 48'000) && kick.loadPcm16(monoPcm16(2'000, 0.0F), 48'000));
    PadVoices::Views views{};
    views[0] = {&kick, 0, kick.frames()};
    views[1] = {&body, 0, body.frames()};
    MixerSettings settings;
    settings.pads[1].bus = 1;
    settings.buses[0].duck = maxBusDuck;
    settings.duckKey = 0;
    settings.duckRelease = 200; // 9600 frames
    CHECK(settings.valid());
    const WavClip fallback;
    const auto run = [&](PadVoices& voices, std::size_t frames) {
        std::vector<float> out(frames * 2, 0.0F);
        voices.render(out.data(), frames, 0, views, fallback);
        return out;
    };
    PadVoices voices;
    voices.setMixer(settings, 0, 48'000);
    voices.trigger(1, 1, views);
    const auto steady = run(voices, 1'000);
    const float level = steady[999 * 2];
    CHECK(level > 0.1F && voices.duckLevel() == 0.0F);
    // The key hit: 2 ms attack to silence, then a linear 200 ms release.
    std::vector<float> ducked(12'000 * 2, 0.0F);
    heapOperations.store(0);
    watchHeap.store(true);
    voices.trigger(0, 2, views);
    voices.render(ducked.data(), 12'000, 0, views, fallback);
    watchHeap.store(false);
    CHECK(heapOperations.load() == 0);
    CHECK(std::fabs(ducked[0]) < level && std::fabs(ducked[100 * 2]) < 1e-3F);
    CHECK(std::fabs(ducked[(96 + 4'800) * 2] - level * 0.5F) < level * 0.02F);
    CHECK(std::fabs(ducked[(96 + 9'600 + 50) * 2] - level) < 1e-5F && voices.duckLevel() == 0.0F);
    for (std::size_t i = 1; i < 12'000; ++i) {
        CHECK(std::isfinite(ducked[i * 2]) && (i < 96 || ducked[i * 2] + 1e-6F >= ducked[(i - 1) * 2]));
    }
    // Half depth stops at half the level.
    auto half = settings;
    half.buses[0].duck = 50;
    PadVoices halfVoices;
    halfVoices.setMixer(half, 0, 48'000);
    halfVoices.trigger(1, 1, views);
    static_cast<void>(run(halfVoices, 1'000));
    halfVoices.trigger(0, 2, views);
    const auto halfOut = run(halfVoices, 200);
    CHECK(std::fabs(halfOut[100 * 2] - level * 0.5F) < level * 0.01F);
    // No key, another pad as key, or a bus with no depth: nothing moves.
    for (const auto& variant : {[&] { auto s = settings; s.duckKey = noDuckKey; return s; }(),
                                [&] { auto s = settings; s.duckKey = 5; return s; }(),
                                [&] { auto s = settings; s.buses[0].duck = 0; return s; }()}) {
        PadVoices other;
        other.setMixer(variant, 0, 48'000);
        other.trigger(1, 1, views);
        static_cast<void>(run(other, 1'000));
        other.trigger(0, 2, views);
        const auto out = run(other, 500);
        CHECK(std::fabs(out[100 * 2] - level) < 1e-6F);
    }
    // With no pad on a bus the key starts no envelope, so none is left pending.
    auto unrouted = settings;
    unrouted.pads[1].bus = 0;
    PadVoices plain;
    plain.setMixer(unrouted, 0, 48'000);
    plain.trigger(0, 2, views);
    static_cast<void>(run(plain, 500));
    CHECK(plain.duckLevel() == 0.0F);
    return true;
}

KitPad assetPad(const std::vector<Uint8>& wav) {
    auto asset = std::make_shared<PerformAsset>();
    asset->wav = wav;
    if (!asset->clip.loadPcm16(asset->wav, 48'000)) {
        return {};
    }
    return wholePad(std::shared_ptr<const PerformAsset>{asset});
}

bool flattenPad() {
    // A ramp, so pitch, reverse and position can be read back.
    WavSpec spec;
    spec.bits = 16;
    const auto ramp = makeWav(spec, 4'800, [](std::uint32_t frame) { return static_cast<int>(frame * 6); });
    KitAssets kit;
    kit[3] = assetPad(ramp);
    CHECK(kit[3]);
    const auto& clip = kit[3].asset->clip;
    std::vector<float> out;
    bool cut = true;
    std::string error;
    // One-shot: the clip as the voice plays it (a constant gain).
    CHECK(renderPadOffline(kit, 3, 48'000, out, cut, error) && !cut && out.size() == clip.samples().size());
    const float gain = out[200] / clip.samples()[200];
    for (std::size_t i = 2; i < out.size(); ++i) {
        CHECK(std::fabs(out[i] - gain * clip.samples()[i]) < 1e-6F);
    }
    // An octave up is half as long; reverse starts from the end.
    kit[3].pitch = 12;
    CHECK(renderPadOffline(kit, 3, 48'000, out, cut, error) && out.size() / 2 >= 2'398 && out.size() / 2 <= 2'400);
    kit[3].pitch = 0;
    kit[3].reverse = true;
    CHECK(renderPadOffline(kit, 3, 48'000, out, cut, error) && out[0] > out[2'000 * 2]);
    // A loop pad renders exactly one pass.
    kit[3].reverse = false;
    kit[3].loop = true;
    CHECK(renderPadOffline(kit, 3, 48'000, out, cut, error) && out.size() / 2 == 4'800 && !cut);
    kit[3].pitch = -12;
    CHECK(renderPadOffline(kit, 3, 48'000, out, cut, error) && out.size() / 2 == 9'600);
    // 10 s two octaves down would last 40 s: cut at 30 s with a fade to silence.
    KitAssets longKit;
    longKit[0] = assetPad(monoPcm16(480'000, 0.25F));
    CHECK(longKit[0]);
    longKit[0].pitch = -24;
    CHECK(renderPadOffline(longKit, 0, 48'000, out, cut, error) && cut && out.size() / 2 == 30 * 48'000 &&
          out[out.size() - 1] == 0.0F && out[out.size() / 2] != 0.0F);
    // Refused: an empty pad, an out-of-range pad or rate, a silent pad.
    CHECK(!renderPadOffline(kit, 4, 48'000, out, cut, error) && error == "NO WAV ON PAD" && out.empty());
    CHECK(!renderPadOffline(kit, performPadCount, 48'000, out, cut, error));
    CHECK(!renderPadOffline(kit, 3, 0, out, cut, error));
    KitAssets silent;
    silent[0] = assetPad(monoPcm16(480, 0.0F));
    CHECK(!renderPadOffline(silent, 0, 48'000, out, cut, error) && error == "PAD IS SILENT");
    return true;
}

std::string readText(const fs::path& file) {
    std::ifstream input{file, std::ios::binary};
    return std::string{std::istreambuf_iterator<char>{input}, {}};
}

bool kitColoursAndMixerV4() {
    using namespace pocket_lofi::storage;
    constexpr auto scratch = "sampler-audio-kit";
    std::error_code ignored;
    fs::remove_all(scratch, ignored);
    CHECK(fs::create_directory(scratch));
    struct Cleanup {
        ~Cleanup() {
            std::error_code error;
            fs::remove_all("sampler-audio-kit", error);
        }
    } cleanup;
    // A 24-bit asset keeps its bytes in the kit and opens again.
    KitAssets assets;
    assets[0] = assetPad(makeWav(WavSpec{}, 4'800, [](std::uint32_t frame) { return static_cast<int>(frame * 300); }));
    assets[1] = assets[0];
    CHECK(assets[0]);
    assets[1].color = 4;
    std::string error;
    const auto coloured = fs::path{scratch} / "coloured";
    CHECK(savePerformAssets(coloured.string().c_str(), assets, error));
    CHECK(readText(coloured / "generation-1" / "format") == kitFormatV9);
    const auto pads = readText(coloured / "generation-1" / "pads");
    CHECK(pads.find("A01 S01 0 4800 0 - 0 C 0\n") != std::string::npos &&
          pads.find("A02 S01 0 4800 0 - 0 C 4\n") != std::string::npos);
    KitLayout layout;
    KitAssets reopened;
    CHECK(loadKitLayout(coloured.string().c_str(), layout, error) && prepareKitLayout(layout, 48'000, reopened, error));
    CHECK(reopened[0] && reopened[1] && reopened[0].color == 0 && reopened[1].color == 4 &&
          reopened[1].asset->clip.frames() == 4'800);
    // Without colours the older format is kept.
    const auto plain = fs::path{scratch} / "plain";
    assets[1].color = 0;
    CHECK(savePerformAssets(plain.string().c_str(), assets, error) &&
          readText(plain / "generation-1" / "format") != kitFormatV9);
    // A colour outside 0..6, a missing one and a v8 line with one are refused.
    for (const auto& [format, line] : {std::pair{kitFormatV9, std::string{"A01 S01 0 4800 0 - 0 C 7\n"}},
                                       std::pair{kitFormatV9, std::string{"A01 S01 0 4800 0 - 0 C\n"}},
                                       std::pair{kitFormatV9, std::string{"A01 S01 0 4800 0 - 0 C 12\n"}},
                                       std::pair{kitFormatV8, std::string{"A01 S01 0 4800 0 - 0 C 3\n"}}}) {
        {
            std::ofstream file{coloured / "generation-1" / "format", std::ios::binary | std::ios::trunc};
            file << format;
        }
        {
            std::ofstream file{coloured / "generation-1" / "pads", std::ios::binary | std::ios::trunc};
            file << line;
        }
        KitLayout rejected;
        CHECK(!loadKitLayout(coloured.string().c_str(), rejected, error));
    }

    // Mixer v4: the DUCK line after the buses.
    MixerSettings ducked;
    ducked.pads[3].bus = 1;
    ducked.buses[0].duck = 60;
    ducked.buses[2].duck = 100;
    ducked.duckKey = 0;
    ducked.duckRelease = 150;
    const auto text = formatMixer(ducked);
    CHECK(text == "pocket-lofi-mixer 4\nA04 0 0 0 A -\nDUCK A01 150 60 0 100\n");
    MixerSettings parsed;
    CHECK(parseMixer(text, parsed, error) && parsed == ducked);
    // Depth alone keeps the bus line out; a key alone is still ducking.
    MixerSettings keyOnly;
    keyOnly.duckKey = 63;
    CHECK(formatMixer(keyOnly) == "pocket-lofi-mixer 4\nDUCK D16 200 0 0 0\n" &&
          parseMixer(formatMixer(keyOnly), parsed, error) && parsed == keyOnly);
    MixerSettings plainMixer;
    CHECK(formatMixer(plainMixer).rfind("pocket-lofi-mixer 1\n", 0) == 0);
    const std::string bad[] = {
        "pocket-lofi-mixer 4\nA04 0 0 0 A -\n",                          // v4 without DUCK
        "pocket-lofi-mixer 4\nDUCK - 200 0 0 0\n",                       // neutral ducking
        "pocket-lofi-mixer 4\nDUCK A01 120 60 0 100\n",                  // release not in the list
        "pocket-lofi-mixer 4\nDUCK A01 150 60 0 101\n",                  // depth over 100
        "pocket-lofi-mixer 4\nDUCK E01 150 60 0 100\n",                  // unknown pad
        "pocket-lofi-mixer 4\nDUCK A01 150 60 0\n",                      // missing depth
        "pocket-lofi-mixer 4\nDUCK A01 150 60 0 100\nA04 0 0 0 A -\n",   // pads after DUCK
        "pocket-lofi-mixer 4\nDUCK A01 150 60 0 100\nDUCK A01 150 60 0 100\n", // twice
        "pocket-lofi-mixer 3\nDUCK A01 150 60 0 100\n",                  // DUCK needs v4
    };
    for (const auto& body : bad) {
        MixerSettings untouched = ducked;
        if (parseMixer(body, untouched, error) || untouched != ducked) {
            std::fprintf(stderr, "Accepted mixer: %s", body.c_str());
            return false;
        }
    }
    // Saved with the kit and read back.
    const auto withMixer = fs::path{scratch} / "with-mixer";
    MixerSettings loaded;
    CHECK(savePerformAssets(withMixer.string().c_str(), assets, error, {}, {}, {}, ducked) &&
          readText(withMixer / "generation-1" / "mixer") == text &&
          loadKitMixer(withMixer.string().c_str(), loaded, error) && loaded == ducked);
    return true;
}

// The worker side: FLAT-NNN.wav replaces the pad keeping its modes; a skip-back
// take is stored as SKIP-NNN.wav.
bool flattenAndSkipFiles() {
    using namespace pocket_lofi::ui;
    constexpr auto scratch = "sampler-audio-library";
    std::error_code ignored;
    fs::remove_all(scratch, ignored);
    struct Cleanup {
        ~Cleanup() {
            std::error_code error;
            fs::remove_all("sampler-audio-library", error);
        }
    } cleanup;
    std::string error;
    const auto folders = prepareDataFolders(scratch, error);
    CHECK(folders);
    DesktopLibrary library{*folders};
    const auto wait = [&]() -> std::optional<LibraryResult> {
        for (int i = 0; i < 5'000; ++i) {
            if (auto result = library.poll()) {
                return result;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        return std::nullopt;
    };
    WavSpec spec;
    spec.bits = 16;
    KitAssets kit;
    kit[2] = assetPad(makeWav(spec, 4'800, [](std::uint32_t frame) { return static_cast<int>(frame * 6); }));
    CHECK(kit[2]);
    kit[2].pitch = 12;
    kit[2].reverse = true;
    kit[2].loop = true;
    kit[2].choke = 3;
    kit[2].color = 5;
    library.flattenPad(2, 48'000, kit);
    auto result = wait();
    CHECK(result && result->success && result->message == "FLATTENED FLAT-001.WAV TO A03");
    const auto& flat = result->assets[2];
    CHECK(flat && flat.pitch == 0 && !flat.reverse && flat.loop && flat.choke == 3 && flat.color == 5 &&
          flat.asset->clip.frames() == 2'400 && fs::exists(folders->samples / "FLAT-001.wav"));
    // The original asset is untouched; a second flatten never overwrites.
    CHECK(kit[2].asset->clip.frames() == 4'800);
    library.flattenPad(2, 48'000, kit);
    result = wait();
    CHECK(result && result->success && fs::exists(folders->samples / "FLAT-002.wav"));
    // An empty pad: nothing written, the pad unchanged.
    library.flattenPad(9, 48'000, kit);
    result = wait();
    CHECK(result && !result->success && result->message == "NO WAV ON PAD" &&
          !fs::exists(folders->samples / "FLAT-003.wav"));
    // A skip-back take.
    std::vector<float> take(9'600, 0.25F);
    library.saveRecording(take, 48'000, 4, kit, "SKIP");
    result = wait();
    CHECK(result && result->success && result->message == "RECORDED SKIP-001.WAV TO A05" &&
          result->assets[4].asset->clip.frames() == 4'800 && fs::exists(folders->samples / "SKIP-001.wav"));
    return true;
}

struct OutputFixture {
    static constexpr auto path = "sampler-audio-pad.wav";
    AudioOutput output;
    bool open() {
        if (SDL_WasInit(SDL_INIT_AUDIO) == 0 && SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
            return false;
        }
        const auto wav = monoPcm16(4'800, 0.5F);
        std::ofstream file{path, std::ios::binary | std::ios::trunc};
        file.write(reinterpret_cast<const char*>(wav.data()), static_cast<std::streamsize>(wav.size()));
        file.close();
        PerformWavPaths paths{};
        paths.front() = path;
        return file.good() && output.open(paths, AudioOutput::Mode::Perform);
    }
    ~OutputFixture() {
        output.close();
        std::error_code error;
        fs::remove(path, error);
    }
};

template <typename Ready>
bool waitFor(Ready ready, int milliseconds = 3'000) {
    for (int waited = 0; waited < milliseconds; waited += 5) {
        if (ready()) {
            return true;
        }
        SDL_Delay(5);
    }
    return ready();
}

bool skipBack() {
    OutputFixture fixture;
    CHECK(fixture.open());
    auto& output = fixture.output;
    const auto rate = static_cast<std::size_t>(output.sampleRate());
    CHECK(output.skipBackBytes() >= rate * AudioOutput::skipBackSeconds * 2 * sizeof(float));
    std::vector<float> take{1.0F};
    // Nothing played yet: an empty take.
    CHECK(!output.takeSkipBack(take) && output.requestSkipBack() && output.skipBackPending() &&
          !output.requestSkipBack());
    CHECK(waitFor([&] { return output.takeSkipBack(take); }) && take.empty() && !output.skipBackPending());
    // A pad hit is in the next take, which starts at the first sound.
    CHECK(output.playPad(0));
    SDL_Delay(300);
    CHECK(output.requestSkipBack());
    CHECK(waitFor([&] { return output.takeSkipBack(take); }));
    CHECK(!take.empty() && take.size() % 2 == 0 && take.size() <= rate * AudioOutput::skipBackSeconds * 2 &&
          take.size() / 2 >= 4'800 * rate / 48'000 - 10 && std::fabs(take[0]) > 0.0F);
    CHECK(std::all_of(take.begin(), take.end(), [](float v) { return std::isfinite(v) && std::fabs(v) <= 1.0F; }));
    // Writing resumed: another request works.
    CHECK(output.requestSkipBack() && waitFor([&] { return output.takeSkipBack(take); }));
    output.close();
    CHECK(output.skipBackBytes() == 0 && !output.requestSkipBack());
    return true;
}

bool rollAndHistory() {
    OutputFixture fixture;
    CHECK(fixture.open());
    auto& output = fixture.output;
    const auto rate = static_cast<double>(output.sampleRate());
    Pattern pattern;
    pattern.bpm = 120;
    constexpr std::uint64_t identity = 4242;
    CHECK(output.submitPattern(pattern, false, identity));
    CHECK(waitFor([&] { return !output.patternPending(); }));
    HistoryHit hit;
    // Stopped: hits are not kept for RECALL.
    const auto first = output.triggerPad(0);
    CHECK(first != 0);
    SDL_Delay(50);
    output.releasePad(0, first);
    SDL_Delay(50);
    CHECK(!output.popHistory(hit));
    // Playing with ROLL 1/16: the press and its repeats, a sixteenth apart.
    output.play();
    CHECK(waitFor([&] { return output.playing(); }));
    output.setRoll(RollDivision::Sixteenth);
    CHECK(output.roll() == RollDivision::Sixteenth);
    const auto id = output.triggerPad(0);
    CHECK(id != 0);
    SDL_Delay(700);
    output.releasePad(0, id);
    SDL_Delay(150);
    std::vector<HistoryHit> hits;
    while (output.popHistory(hit)) {
        hits.push_back(hit);
    }
    const double sixteenth = rate * 60.0 * stepTicks / (120.0 * sequencePpq);
    CHECK(hits.size() >= 4 && hits.size() <= 8);
    for (std::size_t i = 0; i < hits.size(); ++i) {
        CHECK(hits[i].pad == 0 && hits[i].patternIdentity == identity && hits[i].velocity == defaultVelocity);
        if (i >= 2) {
            const auto gap = static_cast<double>(hits[i].frame - hits[i - 1].frame);
            CHECK(std::fabs(gap - sixteenth) <= 1.0);
        }
    }
    // Released: no more repeats.
    SDL_Delay(200);
    CHECK(!output.popHistory(hit) && output.droppedHistory() == 0);
    // ROLL OFF while held stops the repeats at the next block.
    const auto held = output.triggerPad(1);
    SDL_Delay(300);
    output.setRoll(RollDivision::Off);
    SDL_Delay(50);
    while (output.popHistory(hit)) {
    }
    SDL_Delay(300);
    CHECK(!output.popHistory(hit));
    output.releasePad(1, held);
    output.stopTransport();
    return true;
}

} // namespace

int main() {
    SDL_SetMainReady();
    const bool pcm24 = pcm24Import();
    const bool ducking = sidechainDucking();
    const bool flatten = flattenPad();
    const bool kit = kitColoursAndMixerV4() && flattenAndSkipFiles();
    const bool skip = skipBack();
    const bool roll = rollAndHistory();
    SDL_Quit();
    if (!pcm24 || !ducking || !flatten || !kit || !skip || !roll) {
        std::fprintf(stderr, "Sampler audio: pcm24=%d ducking=%d flatten=%d kit=%d skip=%d roll=%d\n", pcm24, ducking,
                     flatten, kit, skip, roll);
        return 1;
    }
    return 0;
}
