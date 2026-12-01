#include "audio/beat_export.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>

namespace {
using namespace pocket_lofi;
using namespace pocket_lofi::audio;
namespace fs = std::filesystem;

#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition); \
            return false;                                                                \
        }                                                                                \
    } while (false)

constexpr int rate = 48'000;

// Mono PCM16 at 48 kHz with every sample at `value` (0.5 = 16384).
std::vector<Uint8> constantWav(std::uint32_t frames, std::int16_t value) {
    std::vector<Uint8> wav(44 + frames * 2, 0);
    const auto u32 = [&](std::size_t at, std::uint32_t v) {
        for (int i = 0; i < 4; ++i) wav[at + static_cast<std::size_t>(i)] = static_cast<Uint8>(v >> (8 * i));
    };
    const auto u16 = [&](std::size_t at, std::uint16_t v) {
        wav[at] = static_cast<Uint8>(v);
        wav[at + 1] = static_cast<Uint8>(v >> 8);
    };
    std::memcpy(wav.data(), "RIFF", 4);
    u32(4, static_cast<std::uint32_t>(wav.size() - 8));
    std::memcpy(wav.data() + 8, "WAVEfmt ", 8);
    u32(16, 16);
    u16(20, 1);
    u16(22, 1);
    u32(24, rate);
    u32(28, rate * 2);
    u16(32, 2);
    u16(34, 16);
    std::memcpy(wav.data() + 36, "data", 4);
    u32(40, frames * 2);
    for (std::uint32_t i = 0; i < frames; ++i) {
        u16(44 + i * 2, static_cast<std::uint16_t>(value));
    }
    return wav;
}

// A kit with a 50 ms block of 0.5 on A01 and A02.
KitAssets testKit() {
    auto asset = std::make_shared<PerformAsset>();
    asset->name = "BLOCK";
    asset->wav = constantWav(2'400, 16384);
    if (!asset->clip.loadPcm16(asset->wav, rate)) {
        return {};
    }
    KitAssets kit;
    kit[0] = wholePad(asset);
    kit[1] = wholePad(asset);
    return kit;
}

BeatExportRequest baseRequest() {
    BeatExportRequest request;
    request.kit = testKit();
    request.patterns.resize(maxPatterns);
    auto& pattern = request.patterns[0];
    pattern.bpm = 120; // one 4/4 bar = 2 s = 96 000 frames
    pattern.swing = minSwing;
    static_cast<void>(pattern.setStep(0, 0, true));            // A01 on beat 1
    static_cast<void>(pattern.setStep(1, 8, true));            // A02 on beat 3 (1 s)
    request.sampleRate = rate;
    return request;
}

std::vector<float> render(const BeatExportRequest& request, BeatExportResult& result, std::string& error) {
    std::vector<float> out;
    const BeatSink sink = [&](std::span<const float> block) {
        out.insert(out.end(), block.begin(), block.end());
        return true;
    };
    if (!renderBeat(request, sink, result, error)) {
        out.clear();
    }
    return out;
}

// Independent measurement of what was rendered (100 ms buckets, as the exporter).
double measured(const std::vector<float>& samples) {
    KWeighting weighting;
    weighting.prepare(rate);
    const std::size_t bucket = rate / 10;
    std::vector<double> buckets;
    for (std::size_t start = 0; start + bucket <= samples.size() / 2; start += bucket) {
        buckets.push_back(weighting.sumSquares(samples.data() + start * 2, samples.data() + start * 2 + 1, bucket, 2) /
                          static_cast<double>(bucket));
    }
    return integratedLufs(buckets);
}

bool silentBetween(const std::vector<float>& samples, std::size_t first, std::size_t last) {
    for (std::size_t i = first * 2; i < last * 2 && i < samples.size(); ++i) {
        if (samples[i] != 0.0F) {
            return false;
        }
    }
    return true;
}

bool patternPass() {
    BeatExportResult result;
    std::string error;
    const auto request = baseRequest();
    CHECK(request.kit[0]);
    const auto out = render(request, result, error);
    // Exactly one bar; the clip ends before the pass does, so there is no tail.
    CHECK(result.passFrames == 96'000 && result.tailFrames == 0 && !result.tailCapped);
    CHECK(out.size() == 96'000 * 2);
    CHECK(out[0] == 0.25F && out[1] == 0.25F && out[2'399 * 2] == 0.25F); // 0.5 x voice gain 0.5
    CHECK(silentBetween(out, 2'400, 48'000));
    CHECK(out[48'000 * 2] == 0.25F && silentBetween(out, 50'400, 96'000));
    CHECK(result.peak == 0.25F);
    // The reported loudness is that of the rendered samples (ME-01).
    CHECK(std::isfinite(result.integratedLufs) && std::fabs(result.integratedLufs - measured(out)) < 1e-9 &&
          result.integratedLufs < -10.0 && result.integratedLufs > -40.0);
    // Deterministic.
    BeatExportResult again;
    CHECK(render(request, again, error) == out);
    return true;
}

bool songPass() {
    auto request = baseRequest();
    auto& second = request.patterns[1];
    second.bpm = 60; // one bar = 4 s
    second.swing = minSwing;
    static_cast<void>(second.setStep(1, 0, true));
    request.song.slots = {0, 1};
    request.song.count = 2;
    request.pattern = 5; // ignored when SONG has entries
    BeatExportResult result;
    std::string error;
    const auto out = render(request, result, error);
    CHECK(result.passFrames == 96'000 + 192'000 && result.tailFrames == 0);
    CHECK(out[0] == 0.25F && out[48'000 * 2] == 0.25F && out[96'000 * 2] == 0.25F);
    CHECK(silentBetween(out, 98'400, 288'000));
    return true;
}

bool tails() {
    // A delay rings after the pass and ends with a quiet stretch.
    auto request = baseRequest();
    request.fx.delay = 100;
    request.fx.delayTime = 10; // 100 ms
    request.fx.feedback = 50;
    BeatExportResult result;
    std::string error;
    auto out = render(request, result, error);
    CHECK(result.passFrames == 96'000 && result.tailFrames > 0 && !result.tailCapped);
    CHECK(result.tailFrames < static_cast<std::uint64_t>(exportTailSeconds * rate));
    CHECK(out.size() == (result.passFrames + result.tailFrames) * 2);
    CHECK(std::fabs(out[out.size() - 2]) >= exportQuietLevel || std::fabs(out.back()) >= exportQuietLevel);
    // Crackle never stops: the tail is capped and faded to silence.
    request = baseRequest();
    request.fx.crackle = 100;
    out = render(request, result, error);
    CHECK(result.tailCapped && result.tailFrames == static_cast<std::uint64_t>(exportTailSeconds * rate));
    CHECK(out.back() == 0.0F && out[out.size() - 2] == 0.0F);
    for (const auto sample : out) {
        CHECK(std::isfinite(sample) && std::fabs(sample) <= 1.0F);
    }
    return true;
}

bool mixerAndValidation() {
    auto request = baseRequest();
    request.mixer.pads[0].mute = true;
    request.mixer.pads[1].mute = true;
    BeatExportResult result;
    std::string error;
    const auto out = render(request, result, error);
    CHECK(result.passFrames == 96'000 && silentBetween(out, 0, 96'000) && result.peak == 0.0F &&
          result.integratedLufs == silentLufs);
    // Invalid requests are refused before rendering anything.
    const auto refused = [&](BeatExportRequest bad) {
        std::size_t calls = 0;
        const BeatSink sink = [&](std::span<const float>) {
            ++calls;
            return true;
        };
        return !renderBeat(bad, sink, result, error) && calls == 0;
    };
    auto bad = baseRequest();
    bad.patterns.resize(3);
    CHECK(refused(bad));
    bad = baseRequest();
    bad.pattern = maxPatterns;
    CHECK(refused(bad));
    bad = baseRequest();
    bad.fx.feedback = 99;
    CHECK(refused(bad));
    bad = baseRequest();
    bad.mixer.pads[2].volumeDb = 40;
    CHECK(refused(bad));
    bad = baseRequest();
    bad.song.slots = {0, 16};
    bad.song.count = 2;
    CHECK(refused(bad));
    bad = baseRequest();
    bad.patterns[3].bpm = 10;
    CHECK(refused(bad));
    bad = baseRequest();
    bad.sampleRate = 0;
    CHECK(refused(bad));
    // A failing sink stops the export.
    const BeatSink failing = [](std::span<const float>) { return false; };
    CHECK(!renderBeat(baseRequest(), failing, result, error));
    return true;
}

bool encoding() {
    const auto header = pcm16StereoHeader(rate, 400);
    CHECK(header.size() == 44 && std::memcmp(header.data(), "RIFF", 4) == 0 && header[4] == 0xB4 && header[5] == 0x01);
    CHECK(header[22] == 2 && header[24] == 0x80 && header[25] == 0xBB && header[34] == 16 && header[40] == 0x90 &&
          header[41] == 0x01);
    Pcm16Encoder a;
    Pcm16Encoder b;
    std::vector<float> samples(20'000);
    for (std::size_t i = 0; i < samples.size(); ++i) {
        samples[i] = i % 7 == 0 ? 0.0F : static_cast<float>(std::sin(0.01 * static_cast<double>(i))) * 0.9F;
    }
    samples[1] = 1.0F;
    samples[2] = -1.0F;
    std::vector<std::uint8_t> first;
    std::vector<std::uint8_t> second;
    a.encode(samples, first);
    b.encode(samples, second);
    CHECK(first == second && first.size() == samples.size() * 2); // fixed seed
    bool dithered = false;
    for (std::size_t i = 0; i < samples.size(); ++i) {
        const auto value = static_cast<std::int16_t>(first[i * 2] | (first[i * 2 + 1] << 8));
        if (samples[i] == 0.0F) {
            CHECK(value == 0); // digital silence stays silent
            continue;
        }
        const double exact = samples[i] * 32767.0;
        CHECK(std::fabs(value - exact) <= 1.5 && value >= -32767 && value <= 32767);
        dithered = dithered || value != static_cast<std::int16_t>(std::lround(exact));
    }
    CHECK(dithered);
    return true;
}

bool fileExport() {
    const auto folder = fs::path{"beat-export-test-work"};
    std::error_code ignored;
    fs::remove_all(folder, ignored);
    fs::create_directory(folder);
    struct Cleanup {
        fs::path path;
        ~Cleanup() {
            std::error_code error;
            fs::remove_all(path, error);
        }
    } cleanup{folder};
    std::string written;
    std::string error;
    BeatExportResult result;
    const auto request = baseRequest();
    CHECK(exportBeatWav(folder, "Beat One", request, written, result, error) && written == "Beat One.wav");
    CHECK(exportBeatWav(folder, "Beat One", request, written, result, error) && written == "Beat One-2.wav");
    CHECK(fs::file_size(folder / "Beat One.wav") == 44 + 96'000 * 4);
    // Byte-identical renders, and no temporary file left behind.
    const auto bytes = readWavFile((folder / "Beat One.wav").string().c_str());
    CHECK(bytes == readWavFile((folder / "Beat One-2.wav").string().c_str()));
    std::size_t entries = 0;
    for ([[maybe_unused]] const auto& entry : fs::directory_iterator(folder)) {
        ++entries;
    }
    CHECK(entries == 2);
    // The app's own loader reads the export back (16-bit stereo, 48 kHz).
    WavClip clip;
    CHECK(clip.loadPcm16(bytes, rate) && clip.frames() == 96'000);
    // Names outside the kit-name alphabet, and a missing folder, are refused.
    CHECK(!exportBeatWav(folder, "../escape", request, written, result, error));
    CHECK(!exportBeatWav(folder, "", request, written, result, error));
    CHECK(!exportBeatWav(folder / "missing", "Beat", request, written, result, error));
    auto bad = request;
    bad.fx.wow = 101;
    CHECK(!exportBeatWav(folder, "Bad", bad, written, result, error) && !fs::exists(folder / "Bad.wav") &&
          !fs::exists(folder / ".export-Bad.wav.tmp"));
    return true;
}
}

int main() {
    SDL_SetMainReady();
    return patternPass() && songPass() && tails() && mixerAndValidation() && encoding() && fileExport() ? 0 : 1;
}
