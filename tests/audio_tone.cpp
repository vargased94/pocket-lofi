#include "audio/diagnostic_tone.hpp"
#include "audio/wav_clip.hpp"
#include "storage/perform_kit.hpp"
#include "ui/desktop_library.hpp"

#include <SDL.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iterator>
#include <fstream>
#include <limits>
#include <new>
#include <numbers>
#include <string_view>
#include <thread>
#include <vector>

namespace {
std::atomic<bool> watchHeap{false};
std::atomic<unsigned> heapOperations{0};

void noteHeapOperation() noexcept {
    if (watchHeap.load(std::memory_order_relaxed)) {
        heapOperations.fetch_add(1, std::memory_order_relaxed);
    }
}
}

void* operator new(std::size_t size) {
    noteHeapOperation();
    if (void* memory = std::malloc(size == 0 ? 1 : size)) {
        return memory;
    }
    throw std::bad_alloc{};
}

void* operator new[](std::size_t size) {
    noteHeapOperation();
    if (void* memory = std::malloc(size == 0 ? 1 : size)) {
        return memory;
    }
    throw std::bad_alloc{};
}

void operator delete(void* memory) noexcept {
    noteHeapOperation();
    std::free(memory);
}

void operator delete[](void* memory) noexcept {
    noteHeapOperation();
    std::free(memory);
}

void operator delete(void* memory, std::size_t) noexcept { ::operator delete(memory); }
void operator delete[](void* memory, std::size_t) noexcept { ::operator delete[](memory); }

namespace {
using pocket_lofi::audio::AudioOutput;
using pocket_lofi::audio::DiagnosticTone;

float maxAbs(const float* samples, std::size_t firstFrame, std::size_t frameCount) {
    float peak = 0.0F;
    for (std::size_t frame = firstFrame; frame < firstFrame + frameCount; ++frame) {
        peak = std::max(peak, std::abs(samples[frame * 2]));
        peak = std::max(peak, std::abs(samples[frame * 2 + 1]));
    }
    return peak;
}

bool toneValidation() {
    DiagnosticTone tone;
    if (tone.prepare(0, 440.0, 48000, 480) ||
        tone.prepare(48000, std::numeric_limits<double>::quiet_NaN(), 48000, 480) ||
        tone.prepare(48000, std::numeric_limits<double>::infinity(), 48000, 480) ||
        tone.prepare(48000, -1.0, 48000, 480) ||
        tone.prepare(48000, 24000.0, 48000, 480) ||
        tone.prepare(48000, 440.0, 0, 0) ||
        tone.prepare(48000, 440.0, 100, 51)) {
        return false;
    }
    return tone.prepare(48000, DiagnosticTone::frequencyHz, 48000, 480);
}

bool toneCallback() {
    DiagnosticTone tone;
    constexpr std::size_t totalFrames = 48000;
    constexpr std::size_t fadeFrames = 480;
    if (!tone.prepare(48000, DiagnosticTone::frequencyHz, totalFrames, fadeFrames)) {
        return false;
    }

    std::vector<float> output(totalFrames * 2, 1.0F);
    tone.requestStart();
    tone.requestStart(); // Multiple pending triggers coalesce.
    heapOperations.store(0, std::memory_order_relaxed);
    watchHeap.store(true, std::memory_order_relaxed);
    for (std::size_t offset = 0; offset < totalFrames;) {
        const auto frames = std::min<std::size_t>(257, totalFrames - offset);
        const auto bytes = static_cast<int>(frames * 2 * sizeof(float));
        DiagnosticTone::callback(&tone,
                                 reinterpret_cast<Uint8*>(output.data() + offset * 2),
                                 bytes);
        offset += frames;
    }
    watchHeap.store(false, std::memory_order_relaxed);

    const auto peak = maxAbs(output.data(), 0, totalFrames);
    if (heapOperations.load(std::memory_order_relaxed) != 0 ||
        output.front() != 0.0F || output[1] != 0.0F ||
        output[(totalFrames - 1) * 2] != 0.0F ||
        output[(totalFrames - 1) * 2 + 1] != 0.0F ||
        maxAbs(output.data(), 0, fadeFrames / 2) > DiagnosticTone::peakAmplitude / 2.0F ||
        maxAbs(output.data(), totalFrames - fadeFrames / 2, fadeFrames / 2) > DiagnosticTone::peakAmplitude / 2.0F ||
        peak < DiagnosticTone::peakAmplitude - 0.001F ||
        peak > DiagnosticTone::peakAmplitude + 0.000001F) {
        return false;
    }

    for (std::size_t frame = 0; frame < totalFrames; ++frame) {
        if (!std::isfinite(output[frame * 2]) || !std::isfinite(output[frame * 2 + 1]) ||
            output[frame * 2] != output[frame * 2 + 1] ||
            std::abs(output[frame * 2]) > DiagnosticTone::peakAmplitude) {
            return false;
        }
    }

    std::array<float, 32> silence{};
    silence.fill(1.0F);
    DiagnosticTone::callback(&tone, reinterpret_cast<Uint8*>(silence.data()),
                             static_cast<int>(silence.size() * sizeof(float)));
    if (!std::all_of(silence.begin(), silence.end(), [](float value) { return value == 0.0F; })) {
        return false;
    }

    std::array<Uint8, 9> malformed{};
    malformed.fill(0xff);
    DiagnosticTone::callback(nullptr, malformed.data(), static_cast<int>(malformed.size()));
    return std::all_of(malformed.begin(), malformed.end(), [](Uint8 value) { return value == 0; });
}

void writeU16(std::vector<Uint8>& bytes, std::size_t offset, std::uint16_t value) {
    bytes[offset] = static_cast<Uint8>(value & 0xffU);
    bytes[offset + 1] = static_cast<Uint8>(value >> 8);
}

void writeU32(std::vector<Uint8>& bytes, std::size_t offset, std::uint32_t value) {
    bytes[offset] = static_cast<Uint8>(value & 0xffU);
    bytes[offset + 1] = static_cast<Uint8>((value >> 8) & 0xffU);
    bytes[offset + 2] = static_cast<Uint8>((value >> 16) & 0xffU);
    bytes[offset + 3] = static_cast<Uint8>(value >> 24);
}

struct WavFixture {
    static constexpr auto path = "audio-tone-fixture.wav";
    static constexpr auto oversizedPath = "audio-tone-oversized.wav";

    ~WavFixture() {
        std::error_code error;
        std::filesystem::remove(path, error);
        std::filesystem::remove(oversizedPath, error);
    }

    bool prepare() const {
        const auto wav = pocket_lofi::audio::makeSyntheticPcm16Wav();
        std::ofstream file{path, std::ios::binary | std::ios::trunc};
        file.write(reinterpret_cast<const char*>(wav.data()),
                   static_cast<std::streamsize>(wav.size()));
        file.close();

        std::ofstream oversized{oversizedPath, std::ios::binary | std::ios::trunc};
        oversized.seekp(1024 * 1024);
        oversized.put('x');
        oversized.close();
        return file.good() && oversized.good();
    }
};

bool wavLoadingAndPlayback() {
    const auto validWav = pocket_lofi::audio::makeSyntheticPcm16Wav();
    pocket_lofi::audio::WavClip clip;
    if (!clip.loadPcm16File(WavFixture::path, 48000)) {
        std::fprintf(stderr, "Generated PCM16 WAV was rejected\n");
        return false;
    }
    const auto validFrames = clip.frames();
    if (validFrames < 11'900 || validFrames > 12'100 || clip.loadPcm16(validWav, 0) ||
        clip.loadPcm16File("", 48000) || clip.loadPcm16File(".", 48000) ||
        clip.loadPcm16File(WavFixture::oversizedPath, 48000) || clip.frames() != validFrames) {
        std::fprintf(stderr, "WAV frame count/output-rate check failed: %zu\n", validFrames);
        return false;
    }

    auto truncated = validWav;
    truncated.pop_back();
    if (clip.loadPcm16(truncated, 48000)) {
        std::fprintf(stderr, "Truncated WAV was accepted\n");
        return false;
    }

    constexpr std::uint32_t sourceFrames = 5'513;
    constexpr std::uint32_t sampleRate = 22'050;
    constexpr std::uint32_t dataBytes = sourceFrames * static_cast<std::uint32_t>(sizeof(float));
    std::vector<Uint8> unsupported(44 + dataBytes, 0);
    std::memcpy(unsupported.data(), validWav.data(), 44);
    writeU32(unsupported, 4, static_cast<std::uint32_t>(unsupported.size() - 8));
    writeU16(unsupported, 20, 3); // IEEE float WAVE, not accepted by this PCM16 loader.
    writeU32(unsupported, 28, sampleRate * static_cast<std::uint32_t>(sizeof(float)));
    writeU16(unsupported, 32, static_cast<std::uint16_t>(sizeof(float)));
    writeU16(unsupported, 34, 32);
    writeU32(unsupported, 40, dataBytes);
    if (clip.loadPcm16(unsupported, 48000) || clip.frames() != validFrames) {
        std::fprintf(stderr, "Unsupported WAV check failed\n");
        return false;
    }

    std::vector<float> rendered((validFrames + 32) * 2, 1.0F);
    std::size_t cursor = 0;
    heapOperations.store(0, std::memory_order_relaxed);
    watchHeap.store(true, std::memory_order_relaxed);
    clip.render(rendered.data(), validFrames + 32, cursor);
    watchHeap.store(false, std::memory_order_relaxed);

    float peak = 0.0F;
    for (std::size_t frame = 0; frame < validFrames; ++frame) {
        const auto left = rendered[frame * 2];
        const auto right = rendered[frame * 2 + 1];
        if (!std::isfinite(left) || !std::isfinite(right) || left != right || std::abs(left) > 0.07F) {
            std::fprintf(stderr, "WAV rendered sample invalid at %zu: %f %f\n", frame, left, right);
            return false;
        }
        peak = std::max(peak, std::abs(left));
    }
    if (!(cursor == validFrames && peak > 0.05F &&
           heapOperations.load(std::memory_order_relaxed) == 0 &&
           std::all_of(rendered.end() - 64, rendered.end(), [](float value) { return value == 0.0F; }))) {
        std::fprintf(stderr, "WAV render summary failed: cursor=%zu frames=%zu peak=%f heap=%u tail=%d\n",
                     cursor, validFrames, peak, heapOperations.load(std::memory_order_relaxed),
                     std::all_of(rendered.end() - 64, rendered.end(), [](float value) { return value == 0.0F; }));
        return false;
    }
    return true;
}

bool padVoicesMixAndRetrigger() {
    using pocket_lofi::audio::PadVoices;
    using pocket_lofi::audio::WavClip;
    auto wav = pocket_lofi::audio::makeSyntheticPcm16Wav();
    wav.resize(44 + 8);
    writeU32(wav, 4, static_cast<std::uint32_t>(wav.size() - 8));
    writeU32(wav, 24, 48000);
    writeU32(wav, 28, 96000);
    writeU32(wav, 40, 8);
    for (std::size_t frame = 0; frame < 4; ++frame) {
        writeU16(wav, 44 + frame * 2, static_cast<std::uint16_t>(8192 * frame));
    }

    WavClip fallback;
    PadVoices::Views clips{};
    WavClip localClip;
    if (!fallback.loadPcm16(wav, 48000)) {
        return false;
    }
    std::array<pocket_lofi::audio::WaveformColumn, 2> waveform{};
    fallback.summarize(waveform);
    std::array<pocket_lofi::audio::WaveformColumn, 8> detailed{};
    fallback.summarize(detailed);
    if (waveform[0].minimum != 0.0F || waveform[0].maximum != 0.25F ||
        waveform[1].minimum != 0.0F || waveform[1].maximum != 0.75F ||
        detailed.front().maximum != 0.0F || detailed.back().maximum != 0.75F) {
        return false;
    }
    for (std::size_t frame = 0; frame < 4; ++frame) {
        writeU16(wav, 44 + frame * 2, 16384);
    }
    if (!localClip.loadPcm16(wav, 48000)) {
        return false;
    }

    clips[0] = {&localClip, 0, localClip.frames()};
    PadVoices voices;
    std::array<float, 4> start{};
    std::array<float, 6> retrigger{};
    std::array<float, 8> tails{};
    std::array<float, 8> allPads{};
    std::array<float, 8> lastPad{};
    PadVoices crossBank;
    std::array<float, 2> firstBank{};
    std::array<float, 4> layeredBanks{};
    heapOperations.store(0, std::memory_order_relaxed);
    watchHeap.store(true, std::memory_order_relaxed);
    voices.render(start.data(), 2, 0b0011, clips, fallback);
    voices.render(retrigger.data(), 3, 0b0001, clips, fallback);
    voices.render(tails.data(), 4, 0, clips, fallback);
    voices.render(allPads.data(), 4, ~std::uint64_t{0}, clips, fallback);
    voices.render(lastPad.data(), 4, std::uint64_t{1} << (PadVoices::count - 1), clips, fallback);
    crossBank.render(firstBank.data(), 1, 1, clips, fallback);
    crossBank.render(layeredBanks.data(), 2, std::uint64_t{1} << pocket_lofi::performBankSize, clips, fallback);
    watchHeap.store(false, std::memory_order_relaxed);
    return heapOperations.load(std::memory_order_relaxed) == 0 &&
           start == std::array{0.25F, 0.25F, 0.375F, 0.375F} &&
           retrigger == std::array{0.5F, 0.5F, 0.625F, 0.625F, 0.25F, 0.25F} &&
           tails == std::array{0.25F, 0.25F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F} &&
           allPads == std::array{0.25F, 0.25F, 1.0F, 1.0F, 1.0F, 1.0F, 1.0F, 1.0F} &&
           lastPad == std::array{0.0F, 0.0F, 0.125F, 0.125F, 0.25F, 0.25F, 0.375F, 0.375F} &&
           firstBank == std::array{0.25F, 0.25F} &&
           layeredBanks == std::array{0.25F, 0.25F, 0.375F, 0.375F};
}

std::vector<Uint8> rampWav() {
    // Eight mono frames at 48 kHz; frame f holds f / 16 after conversion.
    auto wav = pocket_lofi::audio::makeSyntheticPcm16Wav();
    wav.resize(44 + 16);
    writeU32(wav, 4, static_cast<std::uint32_t>(wav.size() - 8));
    writeU32(wav, 24, 48000);
    writeU32(wav, 28, 96000);
    writeU32(wav, 40, 16);
    for (std::size_t frame = 0; frame < 8; ++frame) {
        writeU16(wav, 44 + frame * 2, static_cast<std::uint16_t>(2048 * frame));
    }
    return wav;
}

std::vector<Uint8> monoWav48k(const std::vector<float>& values) {
    auto wav = pocket_lofi::audio::makeSyntheticPcm16Wav();
    const auto dataBytes = static_cast<std::uint32_t>(values.size() * 2);
    wav.resize(44 + dataBytes);
    writeU32(wav, 4, static_cast<std::uint32_t>(wav.size() - 8));
    writeU32(wav, 24, 48000);
    writeU32(wav, 28, 96000);
    writeU32(wav, 40, dataBytes);
    for (std::size_t frame = 0; frame < values.size(); ++frame) {
        writeU16(wav, 44 + frame * 2, static_cast<std::uint16_t>(static_cast<std::int16_t>(
                                           std::lround(values[frame] * 32768.0F))));
    }
    return wav;
}

// SAMPLER "seno pitch": a positive 1 kHz sine keeps its shape at any pitch, so
// silence marks the end of the voice and interpolated frames can be checked.
bool pitchedVoices() {
    using namespace pocket_lofi::audio;
    using pocket_lofi::pitchStep;
    using pocket_lofi::unityPitchStep;
    constexpr std::size_t frames = 4800;
    const auto ideal = [](double position) {
        return 0.25 + 0.2 * std::sin(std::numbers::pi_v<double> * position / 24.0);
    };
    std::vector<float> sine(frames);
    for (std::size_t frame = 0; frame < frames; ++frame) {
        sine[frame] = static_cast<float>(ideal(static_cast<double>(frame)));
    }
    // PCM16 quantization is what the clip actually holds.
    std::vector<float> pcm(frames);
    for (std::size_t frame = 0; frame < frames; ++frame) {
        pcm[frame] = static_cast<float>(std::lround(sine[frame] * 32768.0F)) / 32768.0F;
    }
    WavClip clip;
    WavClip fallback;
    if (!clip.loadPcm16(monoWav48k(sine), 48000) || clip.frames() != frames || !fallback.loadPcm16(rampWav(), 48000)) {
        return false;
    }
    // Sentinels outside [10, 20) would be heard if interpolation read past the region.
    std::vector<float> guarded(30, 0.875F);
    std::fill(guarded.begin() + 10, guarded.begin() + 20, 0.125F);
    WavClip guard;
    if (!guard.loadPcm16(monoWav48k(guarded), 48000)) {
        return false;
    }
    const std::array<int, 5> pitches{0, 12, -12, 7, -24};
    PadVoices::Views views{};
    for (std::size_t pad = 0; pad < pitches.size(); ++pad) {
        views[pad] = {&clip, 0, frames, pitchStep(pitches[pad])};
    }
    views[5] = {&guard, 10, 20, pitchStep(-24)};
    views[6] = {&guard, 10, 20, pitchStep(7)};
    // Whole 128-frame blocks; -24 semitones needs four times the clip length.
    constexpr std::size_t block = 128;
    constexpr std::size_t capacity = (frames * 4 / block + 1) * block;
    std::vector<std::vector<float>> rendered(7, std::vector<float>(capacity * 2, 1.0F));
    std::vector<float> preview(capacity * 2, 1.0F);
    std::vector<float> retired(256, 1.0F);
    auto changed = views;
    changed[0].step = pitchStep(1);
    PadVoices voices;
    heapOperations.store(0, std::memory_order_relaxed);
    watchHeap.store(true, std::memory_order_relaxed);
    for (std::size_t pad = 0; pad < rendered.size(); ++pad) {
        // Small blocks check that the fractional position carries across callbacks.
        for (std::size_t first = 0; first < capacity; first += block) {
            voices.render(rendered[pad].data() + first * 2, block, first == 0 ? std::uint64_t{1} << pad : 0,
                          views, fallback);
        }
    }
    voices.startPreview(1, 100, 200, views, pitchStep(12));
    voices.render(preview.data(), capacity, 0, views, fallback);
    voices.startPreview(1, 0, 10, views, 0);
    const bool zeroStepRejected = !voices.previewActive();
    voices.startPreview(1, 0, 10, views, pitchStep(24) + 1);
    const bool fastStepRejected = !voices.previewActive();
    voices.render(retired.data(), 64, 1, views, fallback);
    voices.retireChanged(views, changed);
    voices.render(retired.data() + 128, 64, 0, changed, fallback);
    watchHeap.store(false, std::memory_order_relaxed);

    const auto length = [](const std::vector<float>& out) {
        std::size_t last = 0;
        for (std::size_t frame = 0; frame < out.size() / 2; ++frame) {
            if (out[frame * 2] != 0.0F) last = frame + 1;
        }
        return last;
    };
    const auto expectedLength = [](std::size_t count, std::uint64_t step) {
        return static_cast<std::size_t>(((static_cast<std::uint64_t>(count) << 32) + step - 1) / step);
    };
    bool shapes = true;
    double worst = 0.0;
    for (std::size_t pad = 0; pad < pitches.size(); ++pad) {
        const auto step = pitchStep(pitches[pad]);
        const auto& out = rendered[pad];
        if (length(out) != expectedLength(frames, step)) {
            std::fprintf(stderr, "Pitch %d length %zu, expected %zu\n", pitches[pad], length(out),
                         expectedLength(frames, step));
            shapes = false;
        }
        for (std::size_t frame = 1; frame + 3 < length(out); ++frame) {
            const auto position = static_cast<double>(frame * step) / static_cast<double>(unityPitchStep);
            const auto index = static_cast<std::size_t>(frame * step >> 32);
            if ((frame * step & 0xffffffffULL) == 0 && out[frame * 2] != pcm[index] * 0.5F) {
                shapes = false; // whole frames are copied exactly
            }
            // The first and last intervals repeat edge frames so reads stay inside the
            // region; the guarded clips below cover them. Interior frames follow the sine.
            if (index >= 1 && index + 2 < frames) {
                worst = std::max(worst, std::abs(out[frame * 2] - 0.5 * ideal(position)));
            }
            shapes = shapes && out[frame * 2] == out[frame * 2 + 1];
        }
    }
    bool guardedRegion = true;
    for (std::size_t pad = 5; pad < 7; ++pad) {
        for (std::size_t frame = 0; frame < length(rendered[pad]); ++frame) {
            guardedRegion = guardedRegion && std::abs(rendered[pad][frame * 2] - 0.0625F) < 1e-6F;
        }
    }
    if (heapOperations.load(std::memory_order_relaxed) != 0 || !shapes || worst > 5e-5 ||
        length(rendered[5]) != 40 || length(rendered[6]) != expectedLength(10, pitchStep(7)) || !guardedRegion ||
        length(preview) != 50 || preview[2] != pcm[102] * 0.5F || !zeroStepRejected || !fastStepRejected ||
        std::any_of(retired.begin() + 128, retired.begin() + 256, [](float v) { return v != 0.0F; })) {
        std::fprintf(stderr, "Pitched voices failed: heap=%u shapes=%d worst=%g guard=%d preview=%zu\n",
                     heapOperations.load(std::memory_order_relaxed), shapes, worst, guardedRegion, length(preview));
        return false;
    }
    // Views carry the pitch and reject values outside ±24 semitones.
    auto asset = std::make_shared<PerformAsset>();
    asset->wav = rampWav();
    if (!asset->clip.loadPcm16(asset->wav, 48000)) {
        return false;
    }
    KitAssets kit;
    kit[0] = wholePad(asset);
    kit[0].pitch = 5;
    PadVoices::Views built{};
    if (!buildViews(kit, built) || built[0].step != pitchStep(5)) {
        return false;
    }
    kit[0].pitch = 25;
    return !buildViews(kit, built);
}

// SAMPLER asks for reverse and loop to be handled explicitly: exact order, a
// seamless loop, the toggle and no reads outside the region.
bool reverseAndLoopVoices() {
    using namespace pocket_lofi::audio;
    using pocket_lofi::pitchStep;
    using pocket_lofi::unityPitchStep;
    WavClip ramp;
    if (!ramp.loadPcm16(rampWav(), 48000)) {
        return false;
    }
    const auto at = [](std::size_t frame) { return static_cast<float>(frame) / 16.0F * 0.5F; };
    // One exact 48-frame period of a positive sine, so a looped period is continuous.
    const auto ideal = [](double position) {
        return 0.25 + 0.2 * std::sin(std::numbers::pi_v<double> * position / 24.0);
    };
    std::vector<float> sine(600);
    for (std::size_t frame = 0; frame < sine.size(); ++frame) {
        sine[frame] = static_cast<float>(ideal(static_cast<double>(frame)));
    }
    WavClip periodic;
    std::vector<float> guarded(30, 0.875F);
    std::fill(guarded.begin() + 10, guarded.begin() + 20, 0.125F);
    WavClip guard;
    if (!periodic.loadPcm16(monoWav48k(sine), 48000) || !guard.loadPcm16(monoWav48k(guarded), 48000)) {
        return false;
    }
    PadVoices::Views views{};
    views[0] = {&ramp, 2, 6, unityPitchStep, true, false};            // reverse
    views[1] = {&ramp, 2, 5, unityPitchStep, false, true};            // loop
    views[2] = {&ramp, 2, 5, unityPitchStep, true, true};             // reverse loop
    views[3] = {&ramp, 2, 5, pitchStep(24), false, true};             // loop faster than its length
    views[4] = {&ramp, 3, 4, pitchStep(-24), false, true};            // one-frame loop
    views[5] = {&periodic, 480, 528, pitchStep(7), false, true};      // seam, forward
    views[6] = {&periodic, 480, 528, pitchStep(-12), true, true};     // seam, reverse
    views[7] = {&guard, 10, 20, pitchStep(7), true, true};
    views[8] = {&guard, 10, 20, pitchStep(-24), true, true};
    std::array<float, 10> reversed{};
    std::array<float, 16> looped{};
    std::array<float, 8> toggled{};
    std::array<float, 4> restarted{};
    std::array<float, 12> reverseLoop{};
    std::array<float, 8> fast{};
    std::array<float, 8> single{};
    std::vector<float> forwardSeam(4000), reverseSeam(4000), guardA(400), guardB(400), retired(16, 1.0F);
    std::array<float, 14> preview{};
    auto changed = views;
    changed[1].reverse = true;
    PadVoices voices;
    heapOperations.store(0, std::memory_order_relaxed);
    watchHeap.store(true, std::memory_order_relaxed);
    voices.render(reversed.data(), 5, 1U << 0, views, ramp);
    voices.render(looped.data(), 8, 1U << 1, views, ramp);
    const bool stillLooping = voices.voiceActive(1);
    voices.render(toggled.data(), 4, 1U << 1, views, ramp);     // second press stops the loop
    const bool stopped = !voices.voiceActive(1);
    voices.render(restarted.data(), 2, 1U << 1, views, ramp);   // third press starts again
    voices.render(retired.data(), 0, 0, views, ramp);
    voices.retireChanged(views, changed);                       // a mode change resets the voice
    const bool modeRetired = !voices.voiceActive(1);
    // Loops keep sounding, so each scenario below gets its own voices.
    std::array<PadVoices, 8> isolated{};
    isolated[0].render(reverseLoop.data(), 6, 1U << 2, views, ramp);
    isolated[1].render(fast.data(), 4, 1U << 3, views, ramp);
    isolated[2].render(single.data(), 4, 1U << 4, views, ramp);
    isolated[3].render(forwardSeam.data(), forwardSeam.size() / 2, 1U << 5, views, ramp);
    isolated[4].render(reverseSeam.data(), reverseSeam.size() / 2, 1U << 6, views, ramp);
    isolated[5].render(guardA.data(), guardA.size() / 2, 1U << 7, views, ramp);
    isolated[6].render(guardB.data(), guardB.size() / 2, 1U << 8, views, ramp);
    isolated[7].startPreview(0, 2, 5, views, unityPitchStep, true, true);
    isolated[7].render(preview.data(), 7, 0, views, ramp);
    const bool previewLoops = isolated[7].previewActive();
    isolated[7].stopPreview();
    watchHeap.store(false, std::memory_order_relaxed);

    const auto stereo = [](std::initializer_list<float> mono) {
        std::vector<float> out;
        for (float value : mono) {
            out.push_back(value);
            out.push_back(value);
        }
        return out;
    };
    const auto equals = [](const auto& out, const std::vector<float>& expected) {
        return std::equal(expected.begin(), expected.end(), out.begin());
    };
    bool seams = true;
    double worst = 0.0;
    const double step7 = static_cast<double>(pitchStep(7)) / static_cast<double>(unityPitchStep);
    for (std::size_t frame = 0; frame < forwardSeam.size() / 2; ++frame) {
        const double forward = std::fmod(static_cast<double>(frame) * step7, 48.0);
        const double backward = std::fmod(static_cast<double>(frame) * 0.5, 48.0);
        worst = std::max({worst, std::abs(forwardSeam[frame * 2] - 0.5 * ideal(480.0 + forward)),
                          std::abs(reverseSeam[frame * 2] - 0.5 * ideal(527.0 - backward))});
        seams = seams && forwardSeam[frame * 2] == forwardSeam[frame * 2 + 1];
    }
    const bool guardedRegion = std::all_of(guardA.begin(), guardA.end(), [](float v) { return std::abs(v - 0.0625F) < 1e-6F; }) &&
                               std::all_of(guardB.begin(), guardB.end(), [](float v) { return std::abs(v - 0.0625F) < 1e-6F; });
    PadVoices::Views built{};
    KitAssets kit;
    auto asset = std::make_shared<PerformAsset>();
    asset->wav = rampWav();
    if (!asset->clip.loadPcm16(asset->wav, 48000)) {
        return false;
    }
    kit[0] = wholePad(asset);
    kit[0].reverse = true;
    kit[0].loop = true;
    const bool viewsCarryMode = buildViews(kit, built) && built[0].reverse && built[0].loop;
    const bool passed = heapOperations.load(std::memory_order_relaxed) == 0 &&
        equals(reversed, stereo({at(5), at(4), at(3), at(2), 0.0F})) &&
        equals(looped, stereo({at(2), at(3), at(4), at(2), at(3), at(4), at(2), at(3)})) && stillLooping &&
        equals(toggled, stereo({0.0F, 0.0F, 0.0F, 0.0F})) && stopped &&
        equals(restarted, stereo({at(2), at(3)})) && modeRetired &&
        equals(reverseLoop, stereo({at(4), at(3), at(2), at(4), at(3), at(2)})) &&
        equals(fast, stereo({at(2), at(3), at(4), at(2)})) &&
        equals(single, stereo({at(3), at(3), at(3), at(3)})) &&
        seams && worst < 5e-5 && guardedRegion && previewLoops &&
        equals(preview, stereo({at(4), at(3), at(2), at(4), at(3), at(2), at(4)})) && viewsCarryMode;
    if (!passed) {
        std::fprintf(stderr, "Reverse/loop failed: heap=%u worst=%g seams=%d guard=%d preview=%d stopped=%d\n",
                     heapOperations.load(std::memory_order_relaxed), worst, seams, guardedRegion, previewLoops, stopped);
    }
    return passed;
}

// ADR-022: gate releases by trigger identity, choke groups and the panic all fade
// over releaseFadeFrames with exact gains, without heap operations.
bool gateChokeAndPanic() {
    using namespace pocket_lofi::audio;
    WavClip flat;
    WavClip fallback;
    if (!flat.loadPcm16(monoWav48k(std::vector<float>(1000, 0.5F)), 48000) || !fallback.loadPcm16(rampWav(), 48000)) {
        return false;
    }
    PadVoices::Views views{};
    views[0] = {&flat, 0, 1000, pocket_lofi::unityPitchStep, false, false, true, 0};  // gate
    views[1] = {&flat, 0, 10, pocket_lofi::unityPitchStep, false, true, true, 0};    // gate + loop
    views[2] = {&flat, 0, 1000};                                                      // one-shot
    views[3] = {&flat, 0, 1000, pocket_lofi::unityPitchStep, false, false, false, 1};
    views[4] = {&flat, 0, 1000, pocket_lofi::unityPitchStep, false, false, false, 1};
    views[5] = {&flat, 0, 1000, pocket_lofi::unityPitchStep, false, false, false, 2};
    constexpr float full = 0.25F; // 0.5 sample at the 0.5 voice gain
    const auto faded = [](std::size_t frame) {
        return 0.5F * (0.5F * (static_cast<float>(releaseFadeFrames - frame) * (1.0F / static_cast<float>(releaseFadeFrames))));
    };
    // Voices are summed in pad order, so a fading voice before others adds first.
    const auto isFade = [&](const std::vector<float>& out, float after) {
        for (std::size_t frame = 0; frame < out.size() / 2; ++frame) {
            float expected = frame < releaseFadeFrames ? faded(frame) : 0.0F;
            for (float remaining = after; remaining > 0.0F; remaining -= full) {
                expected += full;
            }
            if (out[frame * 2] != expected || out[frame * 2 + 1] != expected) {
                return false;
            }
        }
        return true;
    };
    const auto steady = [](const std::vector<float>& out, float value) {
        return std::all_of(out.begin(), out.end(), [value](float v) { return v == value; });
    };
    std::vector<float> held(20), wrongId(10), release(220), oneShot(220), loopHeld(100), loopRelease(220),
        choked(220), panicked(220), retrigger(20), stale(10), latest(220);
    std::array<PadVoices, 6> voices{};
    heapOperations.store(0, std::memory_order_relaxed);
    watchHeap.store(true, std::memory_order_relaxed);
    voices[0].trigger(0, 7, views);
    voices[0].render(held.data(), 10, 0, views, fallback);
    voices[0].release(0, 6, views);                       // another press: ignored
    voices[0].render(wrongId.data(), 5, 0, views, fallback);
    voices[0].release(0, 7, views);
    voices[0].render(release.data(), 110, 0, views, fallback);
    const bool gateEnded = !voices[0].voiceActive(0);
    voices[0].trigger(0, 8, views);                       // a new press restarts at full level
    voices[0].render(retrigger.data(), 10, 0, views, fallback);

    voices[1].trigger(2, 1, views);
    voices[1].release(2, 1, views);                       // one-shot ignores releases
    voices[1].render(oneShot.data(), 110, 0, views, fallback);

    voices[2].trigger(1, 3, views);
    voices[2].render(loopHeld.data(), 50, 0, views, fallback); // loops past its 10 frames while held
    voices[2].trigger(1, 4, views);                       // gated loops restart instead of toggling
    const bool gatedLoopRestarted = voices[2].voiceActive(1);
    voices[2].release(1, 3, views);                       // stale press
    voices[2].render(stale.data(), 5, 0, views, fallback);
    voices[2].release(1, 4, views);
    voices[2].render(loopRelease.data(), 110, 0, views, fallback);

    voices[3].trigger(3, 1, views);
    voices[3].trigger(5, 2, views);
    voices[3].trigger(4, 3, views);                       // chokes pad 3, not pad 5 (group 2) nor itself
    voices[3].render(choked.data(), 110, 0, views, fallback);
    const bool chokeEnded = !voices[3].voiceActive(3) && voices[3].voiceActive(4) && voices[3].voiceActive(5);

    voices[4].trigger(0, 1, views);
    voices[4].trigger(2, 2, views);
    voices[4].startPreview(1, 0, 10, views, pocket_lofi::unityPitchStep, false, true);
    voices[4].panic();
    voices[4].render(panicked.data(), 110, 0, views, fallback);
    const bool panicEnded = !voices[4].voiceActive(0) && !voices[4].voiceActive(2) && !voices[4].previewActive();

    voices[5].trigger(0, 1, views);
    voices[5].trigger(0, 2, views);                       // the release of press 1 must not stop press 2
    voices[5].release(0, 1, views);
    voices[5].release(0, 2, views);
    voices[5].render(latest.data(), 110, 0, views, fallback);
    watchHeap.store(false, std::memory_order_relaxed);

    const bool passed = heapOperations.load(std::memory_order_relaxed) == 0 &&
        steady(held, full) && steady(wrongId, full) && isFade(release, 0.0F) && gateEnded &&
        steady(retrigger, full) && steady(oneShot, full) &&
        steady(loopHeld, full) && gatedLoopRestarted && steady(stale, full) && isFade(loopRelease, 0.0F) &&
        isFade(choked, 2.0F * full) && chokeEnded &&
        isFade(panicked, 0.0F) == false && panicEnded &&
        std::all_of(panicked.begin() + releaseFadeFrames * 2, panicked.end(), [](float v) { return v == 0.0F; }) &&
        isFade(latest, 0.0F);
    if (!passed) {
        std::fprintf(stderr, "Gate/choke/panic failed: heap=%u release=%d loop=%d choke=%d panic=%d latest=%d\n",
                     heapOperations.load(std::memory_order_relaxed), isFade(release, 0.0F),
                     isFade(loopRelease, 0.0F), isFade(choked, 2.0F * full), panicEnded, isFade(latest, 0.0F));
    }
    return passed;
}

// Sequencer hits start on their exact frame inside the block (ADR-008), with no
// heap operations, and the real output publishes the transport.
bool sequencedRender() {
    using namespace pocket_lofi::audio;
    using pocket_lofi::Pattern;
    WavClip flat;
    WavClip fallback;
    if (!flat.loadPcm16(monoWav48k(std::vector<float>(100, 0.5F)), 48000) || !fallback.loadPcm16(rampWav(), 48000)) {
        return false;
    }
    PadVoices::Views views{};
    views[0] = {&flat, 0, 100};
    views[1] = {&flat, 0, 100, pocket_lofi::unityPitchStep, false, true}; // a loop restarts on each step
    Pattern pattern;
    pattern.bpm = 120; // a sixteenth is 6000 frames at 48 kHz
    pattern.setStep(0, 0, true);
    pattern.setStep(0, 1, true);
    pattern.setStep(1, 2, true);
    pattern.setStep(1, 3, true);
    pocket_lofi::SequencerClock clock;
    clock.configure(48000);
    clock.start(pattern);
    PadVoices voices;
    std::vector<float> out(24000 * 2, 1.0F);
    heapOperations.store(0, std::memory_order_relaxed);
    watchHeap.store(true, std::memory_order_relaxed);
    for (std::size_t first = 0; first < 24000; first += 128) {
        const auto frames = std::min<std::size_t>(128, 24000 - first);
        renderSequenced(voices, clock, pattern, out.data() + first * 2, frames, views, fallback);
    }
    watchHeap.store(false, std::memory_order_relaxed);
    const auto at = [&](std::size_t frame) { return out[frame * 2]; };
    // Step 0 at frame 0, step 1 at 6000 (inside a block: 6000 = 46 x 128 + 112),
    // the looped pad at 12000 restarts at 18000 instead of stopping.
    const bool exact = at(0) == 0.25F && at(99) == 0.25F && at(100) == 0.0F && at(5999) == 0.0F &&
                       at(6000) == 0.25F && at(6099) == 0.25F && at(6100) == 0.0F && at(11999) == 0.0F &&
                       at(12000) == 0.25F && at(17999) == 0.25F && at(18000) == 0.25F && at(23999) == 0.25F;
    if (!exact || heapOperations.load(std::memory_order_relaxed) != 0) {
        std::fprintf(stderr, "Sequenced render failed: heap=%u\n", heapOperations.load(std::memory_order_relaxed));
        return false;
    }
    // Velocity scales the voice linearly; 100 keeps the previous level exactly.
    PadVoices::Views flatViews{};
    flatViews[0] = {&flat, 0, 100};
    std::array<float, 4> loud{};
    std::array<float, 4> quiet{};
    std::array<float, 4> unity{};
    PadVoices a;
    PadVoices b;
    PadVoices c;
    a.trigger(0, 1, flatViews, true, 127);
    a.render(loud.data(), 2, 0, flatViews, fallback);
    b.trigger(0, 1, flatViews, true, 50);
    b.render(quiet.data(), 2, 0, flatViews, fallback);
    c.trigger(0, 1, flatViews, true, 100);
    c.render(unity.data(), 2, 0, flatViews, fallback);
    if (unity[0] != 0.25F || quiet[0] != 0.5F * (0.5F * 0.5F) || loud[0] != 0.5F * (0.5F * (127.0F / 100.0F))) {
        std::fprintf(stderr, "Velocity gain failed: %g %g %g\n", unity[0], quiet[0], loud[0]);
        return false;
    }
    // Sequencer hits carry their velocity into the voice.
    Pattern soft;
    soft.bpm = 120;
    if (!soft.insert({0, 0, 50})) {
        return false;
    }
    pocket_lofi::SequencerClock softClock;
    softClock.configure(48000);
    softClock.start(soft);
    PadVoices softVoices;
    std::array<float, 8> softOut{};
    renderSequenced(softVoices, softClock, soft, softOut.data(), 4, flatViews, fallback);
    if (softOut[0] != 0.5F * (0.5F * 0.5F)) {
        std::fprintf(stderr, "Sequenced velocity failed: %g\n", softOut[0]);
        return false;
    }
    // A queued pattern starts on the bar line inside a block: at 110 BPM the bar
    // ends at frame 104727, which is not a multiple of 128.
    Pattern first;
    first.bpm = 110;
    Pattern second;
    second.bpm = 110;
    if (!first.setStep(0, 0, true) || !second.setStep(0, 0, true)) {
        return false;
    }
    pocket_lofi::SequencerClock switching;
    switching.configure(48000);
    switching.start(first);
    PadVoices switchVoices;
    std::vector<float> switchOut(106000 * 2);
    std::size_t switchedBlock = 0;
    bool switchedOnce = false;
    for (std::size_t start = 0; start < 106000; start += 128) {
        const auto frames = std::min<std::size_t>(128, 106000 - start);
        const bool now = renderSequenced(switchVoices, switching, switchedOnce ? second : first,
                                         switchOut.data() + start * 2, frames, flatViews, fallback, nullptr,
                                         switchedOnce ? nullptr : &second);
        if (now) {
            switchedOnce = true;
            switchedBlock = start;
        }
    }
    if (!switchedOnce || switchedBlock != 818 * 128 || switchOut[104726 * 2] != 0.0F ||
        switchOut[104727 * 2] != 0.25F || switchOut[0] != 0.25F) {
        std::fprintf(stderr, "Pattern switch failed at block %zu\n", switchedBlock);
        return false;
    }
    // Regression: at 300 BPM the bar line (38400) is a block start. The block that
    // ends on it renders PTN A whole and switches; PTN B plays from the next block.
    first.bpm = 300;
    second.bpm = 300;
    pocket_lofi::SequencerClock aligned;
    aligned.configure(48000);
    aligned.start(first);
    PadVoices alignedVoices;
    std::vector<float> alignedOut(128 * 2);
    std::size_t alignedBlock = 0;
    bool alignedSwitch = false;
    for (std::size_t start = 0; start < 80000 && !alignedSwitch; start += 128) {
        alignedSwitch = renderSequenced(alignedVoices, aligned, first, alignedOut.data(), 128, flatViews, fallback,
                                        nullptr, &second);
        alignedBlock = start;
    }
    const float alignedTail = alignedOut[127 * 2];
    renderSequenced(alignedVoices, aligned, second, alignedOut.data(), 128, flatViews, fallback);
    if (!alignedSwitch || alignedBlock != 38400 - 128 || alignedTail != 0.0F || alignedOut[0] != 0.25F ||
        aligned.step(second) != 0) {
        std::fprintf(stderr, "Aligned pattern switch failed at block %zu\n", alignedBlock);
        return false;
    }
    // A pad just recorded live is not doubled: its sequencer hit is skipped before
    // the limit and plays from the limit on.
    const auto skipped = [&](std::uint64_t limit) {
        std::array<std::uint64_t, pocket_lofi::performPadCount> liveUntil{};
        liveUntil[0] = limit;
        pocket_lofi::SequencerClock again;
        again.configure(48000);
        again.start(pattern);
        PadVoices fresh;
        std::vector<float> block(6200 * 2);
        for (std::size_t first = 0; first < 6200; first += 128) {
            renderSequenced(fresh, again, pattern, block.data() + first * 2, std::min<std::size_t>(128, 6200 - first),
                            views, fallback, &liveUntil);
        }
        return block[6000 * 2] == 0.0F && block[0] == 0.0F;
    };
    if (!skipped(6001) || skipped(6000)) {
        std::fprintf(stderr, "Live hit suppression failed\n");
        return false;
    }

    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        return false;
    }
    struct Quit {
        ~Quit() { SDL_QuitSubSystem(SDL_INIT_AUDIO); }
    } quit;
    AudioOutput output;
    pocket_lofi::PerformWavPaths paths{};
    paths[0] = WavFixture::path;
    Pattern invalid = pattern;
    invalid.bpm = 29;
    Pattern slow = pattern;
    slow.swing = 76;
    Pattern bars = pattern;
    bars.bars = pocket_lofi::maxBars + 1;
    if (output.submitPattern(pattern) || !output.open(paths, AudioOutput::Mode::Perform) ||
        output.submitPattern(invalid) || output.submitPattern(slow) || output.submitPattern(bars) ||
        !output.submitPattern(pattern, false, 5)) {
        return false;
    }
    // Hits while stopped or disarmed are not recorded.
    output.setRecording(true);
    static_cast<void>(output.triggerPad(0));
    SDL_Delay(30);
    AudioOutput::RecordedHit hit;
    const bool nothingWhileStopped = !output.popRecorded(hit);
    output.play();
    for (int i = 0; !output.playing() && i < 200; ++i) {
        SDL_Delay(1);
    }
    const bool started = output.playing() && !output.patternPending();
    // Armed and playing: each applied trigger comes back once with its pad and a
    // position inside the bar.
    for (const std::size_t pad : {3U, 17U, 3U}) {
        static_cast<void>(output.triggerPad(pad));
        SDL_Delay(15);
    }
    SDL_Delay(30);
    std::vector<AudioOutput::RecordedHit> hits;
    while (output.popRecorded(hit)) {
        hits.push_back(hit);
    }
    const auto length = static_cast<std::uint64_t>(pocket_lofi::barTicks) * pocket_lofi::timeScale;
    const bool recorded = hits.size() == 3 && hits[0].pad == 3 && hits[1].pad == 17 && hits[2].pad == 3 &&
                          hits[0].time < length && hits[1].time < length && hits[0].time < hits[2].time &&
                          hits[0].patternIdentity == 5 && hits[1].patternIdentity == 5 && hits[2].patternIdentity == 5 &&
                          output.droppedRecords() == 0;
    output.setRecording(false);
    static_cast<void>(output.triggerPad(5));
    SDL_Delay(30);
    const bool disarmed = !output.popRecorded(hit) && !output.recording();
    if (!nothingWhileStopped || !recorded || !disarmed) {
        std::fprintf(stderr, "Recording failed: stopped=%d hits=%zu disarmed=%d\n", nothingWhileStopped, hits.size(), disarmed);
        output.close();
        return false;
    }
    // A pattern queued for the next bar stays pending while playing, then
    // applies on the bar line without stopping the transport.
    Pattern fast = pattern;
    fast.bpm = 300; // bar = 38400 frames
    if (!output.submitPattern(fast)) {
        return false;
    }
    for (int i = 0; output.patternPending() && i < 200; ++i) {
        SDL_Delay(1);
    }
    Pattern other = fast;
    static_cast<void>(other.setStep(5, 3, true));
    const bool queued = output.submitPattern(other, true, 9) && output.patternPending();
    // Once audio claims the queued pattern, a newer choice replaces it before the
    // bar line, so only the latest one plays (ADR-024).
    Pattern third = fast;
    static_cast<void>(third.setStep(6, 2, true));
    bool replaced = false;
    for (int i = 0; !replaced && i < 200; ++i) {
        replaced = output.submitPattern(third, true, 11);
        if (!replaced) SDL_Delay(1);
    }
    const bool stillQueued = replaced && output.patternPending();
    for (int i = 0; output.patternPending() && i < 2000; ++i) {
        SDL_Delay(1);
    }
    const bool switched = !output.patternPending() && output.playing() && output.activePatternIdentity() == 11;
    // Choosing the sounding pattern again cancels a queued switch. A bar line can
    // win the race within the few milliseconds before the cancel, so retry then.
    // Each attempt queues a new identity, so a lost race can never look like a cancel.
    bool cancelled = false;
    for (int attempt = 0; attempt < 3 && !cancelled; ++attempt) {
        const auto sounding = output.activePatternIdentity();
        if (!output.submitPattern(other, true, 13 + static_cast<std::uint64_t>(attempt))) {
            break;
        }
        output.cancelQueuedPattern();
        for (int i = 0; output.patternPending() && i < 2000; ++i) {
            SDL_Delay(1);
        }
        cancelled = !output.patternPending() && output.playing() && output.activePatternIdentity() == sounding;
    }
    if (!queued || !stillQueued || !switched || !cancelled) {
        std::fprintf(stderr, "Queued switch failed: %d %d %d %d\n", queued, stillQueued, switched, cancelled);
        output.close();
        return false;
    }
    const auto soundingIdentity = output.activePatternIdentity();
    output.setRecording(true);
    if (output.setRecordingCompensation(~std::uint32_t{0}) || !output.setRecordingCompensation(10)) {
        return false;
    }
    const auto probeTrigger = output.triggerPad(0, 1);
    bool compensatedReceipt = false;
    AudioOutput::TriggerReceipt receipt{};
    for (int i = 0; i < 200 && !compensatedReceipt; ++i) {
        compensatedReceipt = output.popTriggerReceipt(receipt);
        if (!compensatedReceipt) SDL_Delay(1);
    }
    bool compensatedRecord = false;
    for (int i = 0; i < 200 && !compensatedRecord; ++i) {
        compensatedRecord = output.popRecorded(hit);
        if (!compensatedRecord) SDL_Delay(1);
    }
    if (!compensatedReceipt || !compensatedRecord || receipt.trigger != probeTrigger ||
        hit.patternIdentity != soundingIdentity || hit.pad != 0 || hit.time >= length || !output.setRecordingCompensation(0)) {
        return false;
    }
    output.stopTransport();
    for (int i = 0; output.playing() && i < 200; ++i) {
        SDL_Delay(1);
    }
    const bool stopped = !output.playing() && output.playStep() == pocket_lofi::patternSteps;
    using pocket_lofi::PatternChain;
    std::vector<Pattern> chainPatterns(pocket_lofi::maxPatterns);
    chainPatterns[0] = fast;
    PatternChain chain{};
    if (!stopped || output.playChain(chain, chainPatterns)) {
        return false;
    }
    chain = PatternChain{{static_cast<std::uint8_t>(pocket_lofi::maxPatterns)}, 1};
    if (output.playChain(chain, chainPatterns)) {
        return false;
    }
    chain = PatternChain{{0}, 1};
    output.setRecording(true);
    if (!output.playChain(chain, chainPatterns) || output.submitPattern(fast)) {
        return false;
    }
    chainPatterns[0].bpm = 75;
    for (int i = 0; !output.chainPlayback() && i < 200; ++i) {
        SDL_Delay(1);
    }
    const auto chainState = output.chainPlayback();
    static_cast<void>(output.triggerPad(0));
    SDL_Delay(30);
    const bool recordingSuspended = !output.popRecorded(hit);
    output.stopTransport();
    for (int i = 0; output.chainBusy() && i < 200; ++i) {
        SDL_Delay(1);
    }
    const bool retired = !output.chainBusy() && !output.playing() && output.submitPattern(fast);
    output.close();
    return started && stopped && chainState && chainState->entry == 0 && chainState->bpm == 300 &&
           recordingSuspended && retired && !output.playing();
}

bool chainRender() {
    using namespace pocket_lofi;
    using namespace audio;
    WavClip pulse;
    if (!pulse.loadPcm16(monoWav48k({0.5F}), 48000)) {
        return false;
    }
    PadVoices::Views views{};
    views[0] = {&pulse, 0, 1};
    std::vector<Pattern> patterns(maxPatterns);
    patterns[0].bpm = 300;
    patterns[1].bpm = 110;
    patterns[1].bars = 2;
    patterns[2].bpm = 300;
    if (!patterns[0].setStep(0, 0, true) || !patterns[1].setStep(0, 0, true) ||
        !patterns[1].setStep(0, patternSteps, true)) {
        return false;
    }
    // Slot 2 is silent, and slot 0 occurs twice in every loop. The render uses the
    // chain and patterns as reopened from their kit files (ADR-028).
    PatternChain chain;
    std::string reopenError;
    if (!storage::parseSong(storage::formatSong(PatternChain{{0, 1, 2, 0}, 4}), chain, reopenError) ||
        chain.count != 4) {
        return false;
    }
    for (std::size_t slot = 0; slot < 3; ++slot) {
        Pattern reopened;
        if (!storage::parsePattern(storage::formatPattern(patterns[slot]), reopened, reopenError)) {
            return false;
        }
        patterns[slot] = reopened;
    }
    constexpr std::size_t bar300 = 38400;
    constexpr std::size_t bar110 = 48000 * 60 * 4 / 110;
    constexpr std::size_t wrap = 3 * bar300 + 48000 * 60 * 8 / 110;
    constexpr std::size_t frames = wrap + 1;
    constexpr std::array<std::size_t, 5> attacks{0, bar300, bar300 + bar110, wrap - bar300, wrap};
    std::vector<float> mix(frames * 2, 1.0F);
    SequencerClock clock;
    clock.configure(48000);
    clock.start(patterns[0]);
    PadVoices voices;
    std::size_t entry = 0;
    bool aligned = false;
    heapOperations.store(0, std::memory_order_relaxed);
    watchHeap.store(true, std::memory_order_relaxed);
    for (std::size_t first = 0; first < frames; first += 128) {
        const auto block = std::min<std::size_t>(128, frames - first);
        renderChain(voices, clock, chain, patterns, entry, mix.data() + first * 2, block, views, pulse);
        if (first + block == bar300) {
            aligned = entry == 1;
        }
    }
    clock.stop();
    std::array<float, 2> stopped{1.0F, 1.0F};
    renderChain(voices, clock, chain, patterns, entry, stopped.data(), 1, views, pulse);
    watchHeap.store(false, std::memory_order_relaxed);
    if (!aligned || entry != 0 || stopped[0] != 0.0F || stopped[1] != 0.0F ||
        heapOperations.load(std::memory_order_relaxed) != 0) {
        return false;
    }
    for (std::size_t frame = 0; frame < frames; ++frame) {
        const auto expected = std::find(attacks.begin(), attacks.end(), frame) != attacks.end() ? 0.25F : 0.0F;
        if (mix[frame * 2] != expected || mix[frame * 2 + 1] != expected) {
            std::fprintf(stderr, "Chain waveform mismatch at frame %zu\n", frame);
            return false;
        }
    }

    // Repeating a fractional-length bar must retain its remainder at wraps.
    patterns[1].bars = 1;
    clock.start(patterns[1]);
    for (std::uint64_t bar = 1; bar <= 110; ++bar) {
        const auto boundary = clock.frameOf(static_cast<std::uint64_t>(barTicks) * timeScale);
        if (boundary != bar * 48000 * 60 * 4 / 110) {
            return false;
        }
        clock.advance(static_cast<std::uint32_t>(boundary - clock.frame()), patterns[1],
                      [](std::uint32_t, const SequenceEvent&) {});
        clock.advanceChain(patterns[1], patterns[1]);
    }
    return true;
}

bool commandQueueLimits() {
    using namespace pocket_lofi::audio;
    AudioOutput closed;
    if (closed.triggerPad(0) != 0) {
        return false;
    }
    closed.releasePad(0, 1);
    closed.panic();
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        return false;
    }
    struct Quit {
        ~Quit() { SDL_QuitSubSystem(SDL_INIT_AUDIO); }
    } quit;
    AudioOutput output;
    pocket_lofi::PerformWavPaths paths{};
    paths[0] = WavFixture::path;
    if (!output.open(paths, AudioOutput::Mode::Perform)) {
        return false;
    }
    // With the callback paused nothing drains: triggers stop at 256 - 64 entries,
    // releases use the reserve and then the per-pad fallback, never failing.
    SDL_PauseAudioDevice(output.device(), 1);
    std::uint32_t last = 0;
    bool increasing = true;
    for (int i = 0; i < 192; ++i) {
        const auto id = output.triggerPad(static_cast<std::size_t>(i % 64), static_cast<std::uint64_t>(1000 + i));
        increasing = increasing && id == last + 1;
        last = id;
    }
    const bool rejected = output.triggerPad(0, 9999) == 0 && output.rejectedTriggers() == 1 &&
                          output.triggerPad(pocket_lofi::performPadCount) == 0;
    for (int i = 0; i < 64; ++i) {
        output.releasePad(static_cast<std::size_t>(i), last);
    }
    const bool reserveUsed = output.fallbackReleases() == 0;
    output.releasePad(3, last);
    output.releasePad(4, last);
    output.releasePad(0, 0); // identifier 0 means no trigger and is ignored
    const bool fellBack = output.fallbackReleases() == 2;
    AudioOutput::TriggerReceipt receipt{};
    const bool emptyWhilePaused = !output.popTriggerReceipt(receipt);
    SDL_PauseAudioDevice(output.device(), 0);
    output.panic();
    std::size_t received = 0;
    std::uint64_t firstFrame = 0;
    bool receiptsMatch = true;
    for (int retry = 0; retry < 2000 && received < 192; ++retry) {
        while (output.popTriggerReceipt(receipt)) {
            if (received == 0) firstFrame = receipt.frame;
            receiptsMatch = receiptsMatch && receipt.frame == firstFrame && receipt.trigger == received + 1 &&
                            receipt.inputCounter == 1000 + received && receipt.pad == received % 64;
            ++received;
        }
        if (received < 192) SDL_Delay(1);
    }
    const bool drained = output.triggerPad(0) != 0;
    const bool traceComplete = received == 192 && receiptsMatch && output.droppedTriggerReceipts() == 0;
    output.close();
    return increasing && last == 192 && rejected && reserveUsed && fellBack && drained &&
           emptyWhilePaused && traceComplete;
}

bool chopRegionsShareClips() {
    namespace fs = std::filesystem;
    using namespace pocket_lofi::audio;
    using pocket_lofi::SampleRegion;
    const auto ramp = rampWav();
    auto prepared = std::make_shared<PerformAsset>();
    prepared->wav = ramp;
    prepared->name = "RAMP";
    if (!prepared->clip.loadPcm16(ramp, 48000) || prepared->clip.frames() != 8 ||
        prepared->clip.sourceFrames() != 8 || prepared->clip.sourceRate() != 48000) {
        return false;
    }
    prepared->clip.summarize(prepared->waveform);
    const std::shared_ptr<const PerformAsset> asset = prepared;

    constexpr std::size_t chopPad = 17;
    constexpr std::size_t oneFramePad = 18;
    KitAssets kit;
    kit[0] = wholePad(asset);
    const auto wholeBytes = kitBytes(kit);
    const auto chop = regionPad(asset, {2, 5});
    const auto oneFrame = regionPad(asset, {3, 4});
    const auto sameAsWhole = regionPad(asset, {0, 8});
    if (!chop || !oneFrame || !sameAsWhole || !sameAsWhole->wholeClip() ||
        regionPad(asset, {5, 5}) || regionPad(asset, {6, 2}) || regionPad(asset, {0, 9}) ||
        regionPad(nullptr, {0, 1})) {
        return false;
    }
    kit[chopPad] = *chop;
    kit[oneFramePad] = *oneFrame;
    // The chop pads reuse the prepared asset: no extra WAV or PCM memory.
    if (kit[chopPad].asset != kit[0].asset || kitBytes(kit) != wholeBytes || !kit[0].wholeClip() ||
        kit[chopPad].wholeClip() || kit[chopPad].region != SampleRegion{2, 5} ||
        kit[chopPad].waveform().back().maximum != 0.25F || kit[chopPad].waveform().front().minimum != 0.0F ||
        kit[chopPad].waveform().front().maximum != 0.125F || &kit[0].waveform() != &asset->waveform) {
        return false;
    }

    PadVoices::Views views{};
    KitAssets invalid = kit;
    invalid[1].asset = asset;
    invalid[1].region = {0, 9};
    if (!buildViews(kit, views) || buildViews(invalid, views) ||
        views[0] != PadView{&asset->clip, 0, 8} || views[chopPad] != PadView{&asset->clip, 2, 5} ||
        views[oneFramePad] != PadView{&asset->clip, 3, 4} || views[1].clip != nullptr) {
        return false;
    }

    WavClip fallback;
    if (!fallback.loadPcm16(ramp, 48000)) {
        return false;
    }
    PadVoices voices;
    std::array<float, 8> region{};
    std::array<float, 4> single{};
    std::array<float, 6> retrigger{};
    std::array<float, 6> preview{};
    std::array<float, 4> rejected{};
    auto changed = views;
    changed[0] = {};
    heapOperations.store(0, std::memory_order_relaxed);
    watchHeap.store(true, std::memory_order_relaxed);
    voices.render(region.data(), 4, std::uint64_t{1} << chopPad, views, fallback);
    voices.render(single.data(), 2, std::uint64_t{1} << oneFramePad, views, fallback);
    voices.render(retrigger.data(), 3, std::uint64_t{1} << chopPad, views, fallback);
    voices.startPreview(0, 6, 8, views);
    const bool previewStarted = voices.previewActive();
    voices.render(preview.data(), 3, 0, views, fallback);
    const bool previewEnded = !voices.previewActive();
    voices.startPreview(1, 0, 1, views);
    const bool emptyPadRejected = !voices.previewActive();
    voices.startPreview(0, 5, 5, views);
    const bool emptyRegionRejected = !voices.previewActive();
    voices.startPreview(0, 0, 9, views);
    const bool longRegionRejected = !voices.previewActive();
    voices.startPreview(PadVoices::count, 0, 1, views);
    const bool padRejected = !voices.previewActive();
    voices.startPreview(0, 0, 8, views);
    voices.retireChanged(views, changed);
    const bool previewRetired = !voices.previewActive();
    voices.render(rejected.data(), 2, 0, changed, fallback);
    watchHeap.store(false, std::memory_order_relaxed);
    if (heapOperations.load(std::memory_order_relaxed) != 0 ||
        region != std::array{0.0625F, 0.0625F, 0.09375F, 0.09375F, 0.125F, 0.125F, 0.0F, 0.0F} ||
        single != std::array{0.09375F, 0.09375F, 0.0F, 0.0F} ||
        retrigger != std::array{0.0625F, 0.0625F, 0.09375F, 0.09375F, 0.125F, 0.125F} ||
        preview != std::array{0.1875F, 0.1875F, 0.21875F, 0.21875F, 0.0F, 0.0F} ||
        rejected != std::array{0.0F, 0.0F, 0.0F, 0.0F} || !previewStarted || !previewEnded ||
        !emptyPadRejected || !emptyRegionRejected || !longRegionRejected || !padRejected || !previewRetired) {
        std::fprintf(stderr, "Chop region render failed\n");
        return false;
    }

    // Chop pads are saved as kit v2 (ADR-019): one WAV per asset plus regions.
    constexpr auto scratch = "audio-test-chop-save";
    struct Cleanup {
        ~Cleanup() {
            std::error_code error;
            fs::remove_all("audio-test-chop-save", error);
        }
    } cleanup;
    if (!fs::create_directory(scratch)) {
        return false;
    }
    const auto chopped = fs::path{scratch} / "chopped";
    const auto shared = fs::path{scratch} / "shared";
    const auto whole = fs::path{scratch} / "whole";
    KitAssets sharedKit;
    sharedKit[0] = wholePad(asset);
    sharedKit[1] = *sameAsWhole;
    KitAssets wholeKit;
    wholeKit[0] = wholePad(asset);
    std::string error;
    using namespace pocket_lofi::storage;
    const auto text = [](const fs::path& file) {
        std::ifstream input{file, std::ios::binary};
        return std::string{std::istreambuf_iterator<char>{input}, {}};
    };
    const auto files = [](const fs::path& directory) {
        std::size_t count = 0;
        for (const auto& entry : fs::recursive_directory_iterator(directory)) {
            count += entry.is_regular_file() ? 1 : 0;
        }
        return count;
    };
    const auto generation = chopped / "generation-1";
    if (!savePerformAssets(chopped.string().c_str(), kit, error) ||
        text(generation / "format") != kitFormatV2 ||
        text(generation / "pads") != "A01 S01 0 8\nB02 S01 2 5\nB03 S01 3 4\n" ||
        readWavFile((generation / "samples" / "S01.wav").string().c_str()) != ramp ||
        text(generation / "samples" / "S01.wav.name") != "RAMP" || files(generation) != 4 ||
        savePerformAssets(chopped.string().c_str(), wholeKit, error) ||
        !savePerformAssets(shared.string().c_str(), sharedKit, error) ||
        text(shared / "generation-1" / "pads") != "A01 S01 0 8\nA02 S01 0 8\n" ||
        !savePerformAssets(whole.string().c_str(), wholeKit, error) ||
        fs::exists(whole / "generation-1" / "format") ||
        readWavFile((whole / "generation-1" / "A01.wav").string().c_str()) != ramp) {
        std::fprintf(stderr, "Kit v2 save failed: %s\n", error.c_str());
        return false;
    }

    // Reopening shares one decoded asset between the pads and restores regions and names.
    KitLayout layout;
    KitAssets reopened;
    KitPaths legacyPaths;
    if (!loadKitLayout(chopped.string().c_str(), layout, error) || layout.samples.size() != 1 ||
        !prepareKitLayout(layout, 48000, reopened, error) || !reopened[0] || !reopened[chopPad] ||
        !reopened[oneFramePad] || reopened[1] || reopened[chopPad].asset != reopened[0].asset ||
        reopened[oneFramePad].asset != reopened[0].asset || !reopened[0].wholeClip() ||
        reopened[chopPad].region != SampleRegion{2, 5} || reopened[oneFramePad].region != SampleRegion{3, 4} ||
        reopened[chopPad].waveform() != kit[chopPad].waveform() || reopened[0].asset->name != "RAMP" ||
        kitBytes(reopened) != wholeBytes || reopened[0].asset->wav != ramp ||
        // Builds that only know the one-WAV-per-pad layout reject kit v2 explicitly.
        loadPerformKit(chopped.string().c_str(), legacyPaths, error)) {
        std::fprintf(stderr, "Kit v2 reopen failed: %s\n", error.c_str());
        return false;
    }
    // Pitch is saved as kit v3 (ADR-020) and restored on reopening.
    auto pitchedKit = kit;
    pitchedKit[chopPad].pitch = 5;
    auto pitchedWhole = wholeKit;
    pitchedWhole[0].pitch = -12;
    const auto pitched = fs::path{scratch} / "pitched";
    const auto pitchedOnly = fs::path{scratch} / "pitched-whole";
    KitAssets reopenedPitch;
    if (!savePerformAssets(pitched.string().c_str(), pitchedKit, error) ||
        text(pitched / "generation-1" / "format") != kitFormatV3 ||
        text(pitched / "generation-1" / "pads") != "A01 S01 0 8 0\nB02 S01 2 5 +5\nB03 S01 3 4 0\n" ||
        !savePerformAssets(pitchedOnly.string().c_str(), pitchedWhole, error) ||
        text(pitchedOnly / "generation-1" / "pads") != "A01 S01 0 8 -12\n" ||
        !loadKitLayout(pitched.string().c_str(), layout, error) ||
        !prepareKitLayout(layout, 48000, reopenedPitch, error) || reopenedPitch[chopPad].pitch != 5 ||
        reopenedPitch[0].pitch != 0 || reopenedPitch[chopPad].region != SampleRegion{2, 5} ||
        reopenedPitch[chopPad].asset != reopenedPitch[0].asset ||
        !loadKitLayout(pitchedOnly.string().c_str(), layout, error) ||
        !prepareKitLayout(layout, 48000, reopenedPitch, error) || reopenedPitch[0].pitch != -12 ||
        !reopenedPitch[0].wholeClip() || loadPerformKit(pitched.string().c_str(), legacyPaths, error)) {
        std::fprintf(stderr, "Kit v3 failed: %s\n", error.c_str());
        return false;
    }
    // Reverse and loop are saved as kit v4 (ADR-021) and restored on reopening.
    auto modedKit = pitchedKit;
    modedKit[chopPad].reverse = true;
    modedKit[oneFramePad].loop = true;
    const auto moded = fs::path{scratch} / "moded";
    KitAssets reopenedMode;
    if (!savePerformAssets(moded.string().c_str(), modedKit, error) ||
        text(moded / "generation-1" / "format") != kitFormatV4 ||
        text(moded / "generation-1" / "pads") != "A01 S01 0 8 0 -\nB02 S01 2 5 +5 R\nB03 S01 3 4 0 L\n" ||
        !loadKitLayout(moded.string().c_str(), layout, error) ||
        !prepareKitLayout(layout, 48000, reopenedMode, error) || !reopenedMode[chopPad].reverse ||
        reopenedMode[chopPad].loop || reopenedMode[chopPad].pitch != 5 || !reopenedMode[oneFramePad].loop ||
        reopenedMode[oneFramePad].reverse || reopenedMode[0].reverse || reopenedMode[0].loop ||
        reopenedMode[chopPad].asset != reopenedMode[0].asset) {
        std::fprintf(stderr, "Kit v4 failed: %s\n", error.c_str());
        return false;
    }
    // Gate and choke are saved as kit v5 (ADR-022) and restored on reopening.
    auto gatedKit = modedKit;
    gatedKit[0].gate = true;
    gatedKit[chopPad].choke = 2;
    gatedKit[oneFramePad].choke = 16;
    const auto gated = fs::path{scratch} / "gated";
    KitAssets reopenedGate;
    if (!savePerformAssets(gated.string().c_str(), gatedKit, error) ||
        text(gated / "generation-1" / "format") != kitFormatV5 ||
        text(gated / "generation-1" / "pads") != "A01 S01 0 8 0 G 0\nB02 S01 2 5 +5 R 2\nB03 S01 3 4 0 L 16\n" ||
        !loadKitLayout(gated.string().c_str(), layout, error) ||
        !prepareKitLayout(layout, 48000, reopenedGate, error) || !reopenedGate[0].gate ||
        reopenedGate[0].choke != 0 || reopenedGate[chopPad].choke != 2 || !reopenedGate[chopPad].reverse ||
        reopenedGate[chopPad].gate || reopenedGate[oneFramePad].choke != 16 || !reopenedGate[oneFramePad].loop) {
        std::fprintf(stderr, "Kit v5 failed: %s\n", error.c_str());
        return false;
    }
    // The pattern file travels with the kit (ADR-023); a kit without it opens empty.
    pocket_lofi::Pattern beat;
    beat.bpm = 92;
    beat.swing = 57;
    beat.setStep(0, 0, true);
    beat.setStep(17, 4, true);
    beat.setStep(0, 15, true);
    pocket_lofi::Pattern long4;
    long4.bpm = 70;
    if (!long4.setBars(4) || !long4.insert({15359, 63, 1}) || !long4.insert({7680, 2, 127})) {
        return false;
    }
    // Microtiming switches the file to version 2 with a fourth field (ADR-024).
    pocket_lofi::Pattern nudged = beat;
    nudged.nudge(17, 4, -12);
    const auto withMicro = fs::path{scratch} / "with-micro";
    pocket_lofi::Pattern reopenedMicro;
    if (!savePerformAssets(withMicro.string().c_str(), wholeKit, error, std::span<const pocket_lofi::Pattern>{&nudged, 1}) ||
        text(withMicro / "generation-1" / "pattern") !=
            "pocket-lofi-pattern 2\nbpm 92\nswing 57\nbars 1\nA01 0 100 0\nB02 960 100 -12\nA01 3600 100 0\n" ||
        !loadKitPattern(withMicro.string().c_str(), reopenedMicro, error) || reopenedMicro.events != nudged.events ||
        reopenedMicro.microInStep(17, 4) != -12) {
        std::fprintf(stderr, "Pattern v2 failed: %s\n", error.c_str());
        return false;
    }
    // PTN01..PTN16: one file per pattern with hits (ADR-024).
    std::vector<pocket_lofi::Pattern> sixteen(pocket_lofi::maxPatterns);
    sixteen[0] = beat;
    sixteen[1] = nudged;
    sixteen[1].count = 0; // cleared: no payload or metadata is written
    sixteen[2] = nudged;
    sixteen[3] = nudged; // copied to an independent slot
    sixteen[15] = long4;
    const auto withSixteen = fs::path{scratch} / "with-sixteen";
    std::vector<pocket_lofi::Pattern> reopenedSixteen(pocket_lofi::maxPatterns);
    std::vector<pocket_lofi::Pattern> wrongSize(3);
    if (!savePerformAssets(withSixteen.string().c_str(), wholeKit, error, sixteen) ||
        !fs::exists(withSixteen / "generation-1" / "pattern") || fs::exists(withSixteen / "generation-1" / "pattern-02") ||
        text(withSixteen / "generation-1" / "pattern-03") != formatPattern(nudged) ||
        !fs::exists(withSixteen / "generation-1" / "pattern-16") ||
        !loadKitPatterns(withSixteen.string().c_str(), reopenedSixteen, error) ||
        reopenedSixteen[0].events != beat.events || reopenedSixteen[1].count != 0 ||
        reopenedSixteen[1].bpm != pocket_lofi::defaultBpm ||
        reopenedSixteen[1].swing != pocket_lofi::minSwing || reopenedSixteen[1].bars != 1 ||
        reopenedSixteen[2].events != nudged.events ||
        formatPattern(reopenedSixteen[3]) != formatPattern(nudged) || reopenedSixteen[15].bars != 4 ||
        loadKitPatterns(withSixteen.string().c_str(), wrongSize, error)) {
        std::fprintf(stderr, "Sixteen patterns failed: %s\n", error.c_str());
        return false;
    }
    // A broken pattern-NN rejects the kit's patterns with its number.
    std::ofstream{withSixteen / "generation-1" / "pattern-07", std::ios::binary} << "pocket-lofi-pattern 1\nbpm 999\n";
    if (loadKitPatterns(withSixteen.string().c_str(), reopenedSixteen, error) || error.find(" 7") == std::string::npos) {
        return false;
    }
    const auto withLong = fs::path{scratch} / "with-long";
    pocket_lofi::Pattern reopenedLong;
    if (!savePerformAssets(withLong.string().c_str(), wholeKit, error, std::span<const pocket_lofi::Pattern>{&long4, 1}) ||
        !loadKitPattern(withLong.string().c_str(), reopenedLong, error) || reopenedLong.bars != 4 ||
        reopenedLong.count != 2 || reopenedLong.events != long4.events) {
        std::fprintf(stderr, "Four-bar pattern failed: %s\n", error.c_str());
        return false;
    }
    const auto withBeat = fs::path{scratch} / "with-beat";
    pocket_lofi::Pattern reopenedBeat;
    pocket_lofi::Pattern none;
    none.bpm = 140;
    if (!savePerformAssets(withBeat.string().c_str(), wholeKit, error, std::span<const pocket_lofi::Pattern>{&beat, 1}) ||
        text(withBeat / "generation-1" / "pattern") !=
            "pocket-lofi-pattern 1\nbpm 92\nswing 57\nbars 1\nA01 0 100\nB02 960 100\nA01 3600 100\n" ||
        !loadKitPattern(withBeat.string().c_str(), reopenedBeat, error) || reopenedBeat.bpm != 92 ||
        reopenedBeat.swing != 57 || reopenedBeat.count != 3 || reopenedBeat.events != beat.events ||
        fs::exists(whole / "generation-1" / "pattern") || !loadKitPattern(whole.string().c_str(), none, error) ||
        none.bpm != pocket_lofi::defaultBpm || none.count != 0 ||
        !loadKitLayout(withBeat.string().c_str(), layout, error)) {
        std::fprintf(stderr, "Pattern save failed: %s\n", error.c_str());
        return false;
    }
    // The SONG chain travels with the kit (ADR-028): order, repeats and empty slots.
    const auto withSong = fs::path{scratch} / "with-song";
    const pocket_lofi::PatternChain chain{{0, 15, 0, 1}, 4}; // PTN02 is empty in `sixteen`.
    pocket_lofi::PatternChain reopenedChain;
    if (!savePerformAssets(withSong.string().c_str(), wholeKit, error, sixteen, chain) ||
        text(withSong / "generation-1" / "song") != "pocket-lofi-song 1\nPTN01\nPTN16\nPTN01\nPTN02\n" ||
        !loadKitSong(withSong.string().c_str(), reopenedChain, error) || reopenedChain.count != 4 ||
        reopenedChain.slots != chain.slots || !loadKitPatterns(withSong.string().c_str(), reopenedSixteen, error) ||
        reopenedSixteen[1].count != 0) {
        std::fprintf(stderr, "Song round trip failed: %s\n", error.c_str());
        return false;
    }
    pocket_lofi::PatternChain full;
    for (std::size_t i = 0; i < full.slots.size(); ++i) {
        full.slots[i] = static_cast<std::uint8_t>(full.slots.size() - 1 - i);
    }
    full.count = full.slots.size();
    const auto withFull = fs::path{scratch} / "with-full-song";
    const auto withoutSong = fs::path{scratch} / "without-song";
    pocket_lofi::PatternChain reopenedFull;
    pocket_lofi::PatternChain stale{{3}, 1};
    if (!savePerformAssets(withFull.string().c_str(), wholeKit, error, sixteen, full) ||
        !loadKitSong(withFull.string().c_str(), reopenedFull, error) || reopenedFull.count != full.count ||
        reopenedFull.slots != full.slots ||
        // An empty chain writes no file, and kits without `song` open with an empty chain.
        !savePerformAssets(withoutSong.string().c_str(), wholeKit, error, sixteen, {}) ||
        fs::exists(withoutSong / "generation-1" / "song") ||
        !loadKitSong(withoutSong.string().c_str(), stale, error) || stale.count != 0 ||
        !loadKitSong(whole.string().c_str(), stale, error) || stale.count != 0) {
        std::fprintf(stderr, "Song limits failed: %s\n", error.c_str());
        return false;
    }
    // An invalid chain is refused before anything is created.
    const auto badChainKit = fs::path{scratch} / "bad-chain";
    if (savePerformAssets(badChainKit.string().c_str(), wholeKit, error, sixteen, {{16}, 1}) ||
        savePerformAssets(badChainKit.string().c_str(), wholeKit, error, sixteen, {{}, 17}) ||
        fs::exists(badChainKit)) {
        return false;
    }
    // Unknown versions, oversized files and symlinks keep the kit closed.
    const auto songFile = withSong / "generation-1" / "song";
    std::ofstream{songFile, std::ios::binary | std::ios::trunc} << "pocket-lofi-song 2\nPTN01\n";
    if (loadKitSong(withSong.string().c_str(), reopenedChain, error) || reopenedChain.count != 4) {
        return false;
    }
    std::ofstream{songFile, std::ios::binary | std::ios::trunc} << "pocket-lofi-song 1\n" << std::string(240, '\n');
    if (loadKitSong(withSong.string().c_str(), reopenedChain, error)) {
        return false;
    }
    fs::remove(songFile);
    std::error_code songLink;
    fs::create_symlink(withFull / "generation-1" / "song", songFile, songLink);
    if (!songLink && loadKitSong(withSong.string().c_str(), reopenedChain, error)) {
        return false;
    }
    // The original layout still opens through the same reader.
    KitAssets legacy;
    if (!loadKitLayout(whole.string().c_str(), layout, error) || layout.pads[0].region ||
        !prepareKitLayout(layout, 48000, legacy, error) || !legacy[0] || !legacy[0].wholeClip() ||
        legacy[0].asset->wav != ramp) {
        return false;
    }
    return asset->wav == ramp;
}

bool regionKitRejectsInvalidInput() {
    namespace fs = std::filesystem;
    using namespace pocket_lofi::storage;
    constexpr auto scratch = "audio-test-kit-v2-invalid";
    struct Cleanup {
        ~Cleanup() {
            std::error_code error;
            fs::remove_all("audio-test-kit-v2-invalid", error);
        }
    } cleanup;
    if (!fs::create_directory(scratch)) {
        return false;
    }
    const auto ramp = rampWav();
    int index = 0;
    // Writes a kit v2 by hand and reports whether reading and preparing it succeeds.
    const auto opens = [&](std::string_view format, std::string_view pads, bool sample = true,
                           bool linkSample = false, std::string* message = nullptr) {
        const auto root = fs::path{scratch} / std::to_string(index++);
        const auto generation = root / "generation-1";
        fs::create_directories(generation / "samples");
        std::ofstream{generation / "format", std::ios::binary} << format;
        std::ofstream{generation / "pads", std::ios::binary} << pads;
        const auto wav = generation / "samples" / "S01.wav";
        if (linkSample) {
            const auto outside = root / "outside.wav";
            std::ofstream{outside, std::ios::binary}.write(reinterpret_cast<const char*>(ramp.data()),
                                                           static_cast<std::streamsize>(ramp.size()));
            std::error_code linkError;
            fs::create_symlink(fs::absolute(outside), wav, linkError);
        } else if (sample) {
            std::ofstream{wav, std::ios::binary}.write(reinterpret_cast<const char*>(ramp.data()),
                                                       static_cast<std::streamsize>(ramp.size()));
        }
        KitLayout layout;
        pocket_lofi::audio::KitAssets assets;
        std::string error;
        const bool result = loadKitLayout(root.string().c_str(), layout, error) &&
                            prepareKitLayout(layout, 48000, assets, error);
        if (message != nullptr) {
            *message = error;
        }
        return result;
    };
    const std::string v2{kitFormatV2};
    const std::string v3{kitFormatV3};
    const std::string v4{kitFormatV4};
    const bool modesValid = opens(v4, "A01 S01 0 8 0 -\nA02 S01 0 8 +2 RL\nA03 S01 0 8 -2 R\nA04 S01 0 8 0 L\n");
    const std::string v5{kitFormatV5};
    const bool gateValid = opens(v5, "A01 S01 0 8 0 - 0\nA02 S01 0 8 +2 RLG 16\nA03 S01 0 8 0 G 1\nA04 S01 0 8 0 LG 0\n");
    const bool gateRejected = !opens(v5, "A01 S01 0 8 0 GR 0\n") && !opens(v5, "A01 S01 0 8 0 RGL 0\n") &&
                              !opens(v4, "A01 S01 0 8 0 G\n") && !opens(v5, "A01 S01 0 8 0 - 17\n") &&
                              !opens(v5, "A01 S01 0 8 0 - 01\n") && !opens(v5, "A01 S01 0 8 0 - -1\n") &&
                              !opens(v5, "A01 S01 0 8 0 -\n") && !opens(v4, "A01 S01 0 8 0 - 0\n") &&
                              !opens(v5, "A01 S01 0 8 0 GG 0\n");
    const bool modesRejected = !opens(v4, "A01 S01 0 8 0 LR\n") && !opens(v4, "A01 S01 0 8 0 r\n") &&
                               !opens(v4, "A01 S01 0 8 0 --\n") && !opens(v4, "A01 S01 0 8 0\n") &&
                               !opens(v4, "A01 S01 0 8 0 R L\n") && !opens(v3, "A01 S01 0 8 0 R\n") &&
                               !opens("pocket-lofi-kit 5\n", "A01 S01 0 8 0 -\n");
    std::string message;
    const bool valid = opens(v2, "A01 S01 0 8\nD16 S01 7 8\n") &&
                       opens(v3, "A01 S01 0 8 +24\nA02 S01 0 8 -24\nA03 S01 2 4 0\nA04 S01 0 8 -7\n");
    const bool pitchRejected = !opens(v3, "A01 S01 0 8 +25\n") && !opens(v3, "A01 S01 0 8 -0\n") &&
                               !opens(v3, "A01 S01 0 8 +03\n") && !opens(v3, "A01 S01 0 8 3\n") &&
                               !opens(v3, "A01 S01 0 8 ++3\n") && !opens(v3, "A01 S01 0 8 +\n") &&
                               !opens(v3, "A01 S01 0 8\n") &&           // v3 needs the pitch
                               !opens(v2, "A01 S01 0 8 +3\n") &&        // v2 has no pitch
                               !opens(v3, "A01 S01 0 8 +3 1\n");
    const bool regionPastEnd = !opens(v2, "A01 S01 0 9\n", true, false, &message) &&
                               message == "Invalid region for A01";
    // Patterns: header, ranges, order and line format are strict.
    const auto pattern = [](std::string_view body) {
        pocket_lofi::Pattern parsed;
        std::string message;
        return parsePattern(body, parsed, message);
    };
    const std::string head = "pocket-lofi-pattern 1\nbpm 85\nswing 50\nbars 1\n";
    const bool patternsValid = pattern(head) && pattern(head + "A01 0 100\nA02 0 1\nD16 3839 127\n") &&
                               pattern("pocket-lofi-pattern 1\nbpm 30\nswing 75\nbars 1\n") &&
                               pattern("pocket-lofi-pattern 1\nbpm 300\nswing 50\nbars 1\n") &&
                               pattern("pocket-lofi-pattern 1\nbpm 85\nswing 50\nbars 2\nA01 7679 100\n") &&
                               pattern("pocket-lofi-pattern 1\nbpm 85\nswing 50\nbars 4\nD16 15359 1\n");
    const bool patternsRejected =
        !pattern("pocket-lofi-pattern 9\nbpm 85\nswing 50\nbars 1\n") &&
        !pattern("pocket-lofi-pattern 1\nbpm 29\nswing 50\nbars 1\n") &&
        !pattern("pocket-lofi-pattern 1\nbpm 301\nswing 50\nbars 1\n") &&
        !pattern("pocket-lofi-pattern 1\nbpm 85\nswing 49\nbars 1\n") &&
        !pattern("pocket-lofi-pattern 1\nbpm 85\nswing 76\nbars 1\n") &&
        !pattern("pocket-lofi-pattern 1\nbpm 85\nswing 50\nbars 5\n") &&
        !pattern("pocket-lofi-pattern 1\nbpm 85\nswing 50\nbars 0\n") &&
        !pattern("pocket-lofi-pattern 1\nbpm 85\nswing 50\nbars 2\nA01 7680 100\n") &&
        !pattern("pocket-lofi-pattern 1\nswing 50\nbpm 85\nbars 1\n") &&
        !pattern("pocket-lofi-pattern 1\nbpm 085\nswing 50\nbars 1\n") &&
        !pattern(head + "A01 3840 100\n") && !pattern(head + "A01 0 0\n") && !pattern(head + "A01 0 128\n") &&
        !pattern(head + "E01 0 100\n") && !pattern(head + "A01 0 100\nA01 0 100\n") &&
        !pattern(head + "A02 0 100\nA01 0 100\n") && !pattern(head + "A01 240 100\nA01 0 100\n") &&
        !pattern(head + "A01 0 100") && !pattern(head + "A01  0 100\n") && !pattern(head + "A01 0 100 1\n") &&
        !pattern(head + "A01 -1 100\n") && !pattern(head + "A01 0 100\r\n");
    const std::string head2 = "pocket-lofi-pattern 2\nbpm 85\nswing 50\nbars 1\n";
    const bool microValid = pattern(head2 + "A01 0 100 0\nA02 0 100 +119\nA03 240 1 -119\n") && pattern(head2);
    const bool microRejected = !pattern(head2 + "A01 0 100\n") && !pattern(head + "A01 0 100 0\n") &&
                               !pattern(head2 + "A01 0 100 +120\n") && !pattern(head2 + "A01 0 100 -0\n") &&
                               !pattern(head2 + "A01 0 100 +07\n") && !pattern(head2 + "A01 0 100 7\n") &&
                               !pattern(head2 + "A01 0 100 ++7\n") && !pattern(head2 + "A01 0 100 +\n") &&
                               !pattern(head2 + "A01 0 100 +7 1\n") &&
                               !pattern("pocket-lofi-pattern 3\nbpm 85\nswing 50\nbars 1\n");
    const auto song = [](std::string_view body) {
        pocket_lofi::PatternChain parsed;
        std::string message;
        return parseSong(body, parsed, message);
    };
    const std::string songHead{pocket_lofi::storage::songHeader};
    std::string seventeen = songHead;
    for (int i = 0; i < 17; ++i) {
        seventeen += "PTN01\n";
    }
    const bool songValid = song(songHead + "PTN01\n") && song(songHead + "PTN16\nPTN16\n") &&
                           song(seventeen.substr(0, seventeen.size() - 6));
    const bool songRejected = !song(songHead) && !song(seventeen) && !song("pocket-lofi-song 2\nPTN01\n") &&
                              !song("pocket-lofi-song 1\r\nPTN01\n") && !song(songHead + "PTN00\n") &&
                              !song(songHead + "PTN17\n") && !song(songHead + "PTN1\n") &&
                              !song(songHead + "PTN001\n") && !song(songHead + "ptn01\n") &&
                              !song(songHead + "PTN01") && !song(songHead + "PTN01\r\n") &&
                              !song(songHead + "PTN01 \n") && !song(songHead + "\n") &&
                              !song(songHead + "PTN+1\n") && !song(songHead + std::string(300, 'P'));
    return valid && regionPastEnd && pitchRejected && modesValid && modesRejected && gateValid && gateRejected &&
           patternsValid && patternsRejected && microValid && microRejected && songValid && songRejected &&
           !opens("pocket-lofi-kit 3\n", "A01 S01 0 8\n") &&   // future version
           !opens(v2, "") &&                                     // no pads
           !opens(v2, "A01 S01 0 8") &&                          // missing newline
           !opens(v2, "A01 S01 4 4\n") &&                       // empty region
           !opens(v2, "A01 S01 5 4\n") &&                       // reversed region
           !opens(v2, "A02 S01 0 8\nA01 S01 0 8\n") &&          // pad order
           !opens(v2, "A01 S01 0 8\nA01 S01 0 4\n") &&          // duplicate pad
           !opens(v2, "E01 S01 0 8\n") &&                       // unknown pad
           !opens(v2, "A01 S00 0 8\n") && !opens(v2, "A01 S65 0 8\n") &&
           !opens(v2, "A01 S02 0 8\n") &&                       // missing sample file
           !opens(v2, "A01 S01 00 8\n") && !opens(v2, "A01 S01 -1 8\n") &&
           !opens(v2, "A01 S01 0 99999999\n") &&                // above the frame limit
           !opens(v2, "A01  S01 0 8\n") && !opens(v2, "A01 S01 0 8 9\n") &&
           !opens(v2, "A01 S01 0 8\r\n") &&
           !opens(v2, "A01 S01 0 8\n", false) &&                // sample missing
           !opens(v2, "A01 S01 0 8\n", true, true) &&           // symlinked sample
           !opens(v2, std::string(pocket_lofi::performPadCount * 32 + 1, 'A'));
}

bool chopOutput() {
    using namespace pocket_lofi::audio;
    using pocket_lofi::SampleRegion;
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        return false;
    }
    struct Quit {
        ~Quit() { SDL_QuitSubSystem(SDL_INIT_AUDIO); }
    } quit;
    const auto source = readWavFile(WavFixture::path);
    AudioOutput output;
    pocket_lofi::PerformWavPaths paths{};
    paths[0] = WavFixture::path;
    if (!output.open(paths, AudioOutput::Mode::Perform)) {
        return false;
    }
    const auto frames = output.kit()[0].asset->clip.sourceFrames();
    const bool previews = output.previewRegion(0, {0, frames}) && output.previewRegion(0, {100, 101}) &&
        !output.previewRegion(1, {0, 1}) && !output.previewRegion(0, {5, 5}) &&
        !output.previewRegion(0, {0, frames + 1}) && !output.previewRegion(pocket_lofi::performPadCount, {0, 1}) &&
        output.previewRegion(0, {0, frames}, 12) && output.previewRegion(0, {0, frames}, -24) &&
        !output.previewRegion(0, {0, frames}, 25) && !output.previewRegion(0, {0, frames}, -25) &&
        output.previewRegion(0, {0, frames}, 3, true, true);
    output.stopPreview();

    constexpr std::size_t target = 20;
    const auto before = kitBytes(output.kit());
    auto broken = output.kit();
    broken[target].asset = broken[0].asset;
    broken[target].region = {0, frames + 5};
    auto updated = output.kit();
    const auto chop = regionPad(updated[0].asset, {10, 200});
    if (!previews || output.submitKit(std::move(broken)) || !chop) {
        return false;
    }
    updated[target] = *chop;
    if (!output.submitKit(std::move(updated))) {
        return false;
    }
    for (int i = 0; output.kitPending() && i < 200; ++i) {
        SDL_Delay(1);
    }
    output.retireKit();
    const auto& kit = output.kit();
    const bool assigned = !output.kitPending() && kit[target].asset == kit[0].asset &&
        kit[target].region == SampleRegion{10, 200} && kitBytes(kit) == before &&
        output.previewRegion(target, kit[target].region) && output.playPad(target);
    output.close();
    return assigned && readWavFile(WavFixture::path) == source;
}

bool kitRoundTripAndRejection() {
    namespace fs = std::filesystem;
    using namespace pocket_lofi::storage;
    constexpr auto scratch = "audio-test-kit-work";
    if (!fs::create_directory(scratch)) {
        return false;
    }
    struct Cleanup {
        const char* path;
        ~Cleanup() {
            std::error_code error;
            fs::remove_all(path, error);
        }
    } cleanup{scratch};

    const auto kit = (fs::path{scratch} / "saved").string();
    const auto incomplete = (fs::path{scratch} / "incomplete").string();
    const auto missing = (fs::path{scratch} / "missing.wav").string();
    pocket_lofi::PerformWavPaths paths{};
    paths.front() = paths.back() = WavFixture::path;
    std::string error;
    KitPaths loaded{};
    if (!savePerformKit(kit.c_str(), paths, error) ||
        savePerformKit(kit.c_str(), paths, error) ||
        !loadPerformKit(kit.c_str(), loaded, error)) {
        return false;
    }
    const auto source = pocket_lofi::audio::readWavFile(WavFixture::path);
    if (loaded.front().empty() || !loaded[1].empty() || loaded.back().empty() ||
        pocket_lofi::audio::readWavFile(loaded.front().c_str()) != source ||
        pocket_lofi::audio::readWavFile(loaded.back().c_str()) != source) {
        return false;
    }
    paths.back() = missing.c_str();
    if (savePerformKit(incomplete.c_str(), paths, error) || fs::exists(incomplete) ||
        loadPerformKit(incomplete.c_str(), loaded, error) ||
        !fs::remove(loaded.back())) {
        return false;
    }
    return !loadPerformKit(kit.c_str(), loaded, error) &&
           error == "Invalid or missing kit entry: D16.wav" &&
           pocket_lofi::audio::readWavFile(WavFixture::path) == source;
}

bool desktopKitWorkflow() {
    namespace fs = std::filesystem;
    using namespace pocket_lofi;
    using namespace pocket_lofi::ui;
    constexpr auto scratch = "desktop-workflow-test";
    if (!fs::create_directory(scratch)) {
        return false;
    }
    struct Cleanup {
        ~Cleanup() {
            std::error_code error;
            fs::remove_all("desktop-workflow-test", error);
        }
    } cleanup;

    std::string error;
    const auto folders = prepareDataFolders(scratch, error);
    if (!folders) {
        return false;
    }
    const auto source = folders->samples / "Test Sample.WAV";
    if (!fs::copy_file(WavFixture::path, source)) {
        return false;
    }
    const auto outside = folders->root / "samples-other" / "Outside.wav";
    if (!fs::create_directory(outside.parent_path()) || !fs::copy_file(source, outside) ||
        resolveInside(folders->samples, outside) ||
        resolveInside(folders->samples, folders->root)) {
        return false;
    }
    std::error_code linkError;
    const auto escaped = folders->samples / "Escaped.wav";
    fs::create_symlink(outside, escaped, linkError);
    if (!linkError && resolveInside(folders->samples, escaped)) {
        return false;
    }
    const auto original = audio::readWavFile(source.string().c_str());
    const auto bad = folders->samples / "Broken.wav";
    std::ofstream{bad} << "invalid";

    DesktopLibrary library{*folders};
    const auto wait = [&]() -> std::optional<LibraryResult> {
        for (int i = 0; i < 1000; ++i) {
            if (auto result = library.poll()) {
                return result;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        return std::nullopt;
    };
    library.list(folders->samples, false);
    auto result = wait();
    if (!result || !result->success || result->entries.size() != 2 || validKitName("../bad")) {
        return false;
    }
    audio::KitAssets assets;
    constexpr auto secondBank = *parsePadId("B02");
    constexpr auto lastBank = *parsePadId("D16");
    library.list(folders->root, false);
    result = wait();
    if (!result || result->success) {
        return false;
    }
    library.import(outside, secondBank, 48000, assets);
    result = wait();
    if (!result || result->success || result->message != "ADD WAV TO SAMPLES FOLDER / PAD UNCHANGED") {
        return false;
    }
    if (!linkError) {
        library.import(escaped, secondBank, 48000, assets);
        result = wait();
        if (!result || result->success) {
            return false;
        }
    }
    library.open(outside.parent_path(), 48000);
    result = wait();
    if (!result || result->success) {
        return false;
    }
    library.import(source, secondBank, 48000, assets);
    result = wait();
    if (!result || !result->success || !result->assets[secondBank]) {
        return false;
    }
    assets = std::move(result->assets);
    library.import(bad, secondBank, 48000, assets);
    result = wait();
    if (!result || result->success || assets[secondBank].asset->wav != original) {
        return false;
    }
    library.import(source, lastBank, 48000, assets);
    result = wait();
    if (!result || !result->success || !result->assets[lastBank] || !fs::remove(source)) {
        return false;
    }
    library.save("TEST KIT", std::move(result->assets), std::vector<Pattern>(maxPatterns), PatternChain{{2, 2, 0}, 3});
    result = wait();
    if (!result || !result->success || result->entries.size() != 1) {
        return false;
    }
    library.open(result->entries.front().path, 48000);
    result = wait();
    if (!result || !result->success || result->song.count != 3 || result->song.slots[0] != 2 ||
        result->song.slots[1] != 2 || result->song.slots[2] != 0) {
        return false;
    }
    const auto& reopened = result->assets;
    return !reopened[0] && reopened[secondBank] && reopened[lastBank] &&
        reopened[secondBank].asset->wav == original && reopened[lastBank].asset->wav == original &&
        reopened[lastBank].asset->name == "Test Sample.WAV";
}

bool outputLifecycle() {
    AudioOutput beforeInit;
    if (beforeInit.open() || beforeInit.available() ||
        std::string_view{beforeInit.status()} != "AUDIO OFF") {
        return false;
    }
    beforeInit.close();
    beforeInit.close();

    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        std::fprintf(stderr, "SDL audio init failed: %s\n", SDL_GetError());
        return false;
    }
    AudioOutput output;
    const bool rejected = !output.open({WavFixture::path, "."}) && !output.available() &&
        std::string_view{output.status()} == "A02 WAV REJECTED" && !output.playPad(0);
    pocket_lofi::PerformWavPaths paths{};
    paths.front() = paths.back() = WavFixture::path;
    const bool opened = output.open(paths, AudioOutput::Mode::Perform) && output.available() &&
        std::string_view{output.status()}.find("F32 2ch 128f") != std::string_view::npos &&
        std::string_view{output.status()}.find("V:WAV") != std::string_view::npos;
    if (opened) {
        SDL_Event play{};
        play.type = SDL_KEYDOWN;
        play.key.keysym.scancode = SDL_SCANCODE_P;
        const bool accepted = output.handle(play);
        play.key.repeat = 1;
        const bool repeatIgnored = !output.handle(play);
        play.key.repeat = 0;
        play.key.keysym.scancode = SDL_SCANCODE_V;
        const bool wavAccepted = output.handle(play);
        const bool padClipAccepted = output.playTestClip();
        const bool localAccepted = output.playPad(0) && output.playPad(pocket_lofi::performPadCount - 1) && !output.playPad(pocket_lofi::performPadCount);
        auto replacement = output.kit();
        replacement.back() = {};
        const bool submitted = output.submitKit(std::move(replacement));
        for (int i = 0; output.kitPending() && i < 100; ++i) {
            SDL_Delay(1);
        }
        const bool switched = !output.kitPending() && output.kit().front() && !output.kit().back();
        output.retireKit();
        output.close();
        const bool reset = output.open() &&
            std::string_view{output.status()}.find("F32 2ch 512f") != std::string_view::npos &&
            output.playPad(0) && output.playPad(pocket_lofi::performPadCount - 1) && !output.playPad(pocket_lofi::performPadCount);
        output.close();
        // A preferred block (from --audio-frames) goes first; an invalid one is ignored.
        const bool preferred = output.open(paths, AudioOutput::Mode::Perform, {}, 512) &&
            std::string_view{output.status()}.find("F32 2ch 512f") != std::string_view::npos;
        output.close();
        const bool ignored = output.open(paths, AudioOutput::Mode::Perform, {}, 100) &&
            std::string_view{output.status()}.find("F32 2ch 128f") != std::string_view::npos;
        output.close();
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return rejected && accepted && repeatIgnored && wavAccepted && padClipAccepted &&
               localAccepted && submitted && switched && reset && preferred && ignored && !output.available();
    }

    std::fprintf(stderr, "SDL audio output open failed: %s (%s)\n", output.status(), SDL_GetError());
    output.close();
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    return false;
}
}

int main() {
    SDL_SetMainReady();
    const WavFixture fixture;
    if (!fixture.prepare()) {
        std::fputs("Could not prepare WAV fixtures\n", stderr);
        return 1;
    }
    const bool validationPassed = toneValidation();
    const bool callbackPassed = toneCallback();
    const bool wavPassed = wavLoadingAndPlayback();
    const bool padsPassed = padVoicesMixAndRetrigger();
    const bool kitPassed = kitRoundTripAndRejection();
    const bool workflowPassed = desktopKitWorkflow();
    const bool lifecyclePassed = outputLifecycle();
    const bool chopPassed = chopRegionsShareClips() && pitchedVoices() && reverseAndLoopVoices() &&
                            gateChokeAndPanic() && commandQueueLimits() && sequencedRender() && chainRender();
    const bool chopOutputPassed = chopOutput();
    const bool kitFormatPassed = regionKitRejectsInvalidInput();
    if (!validationPassed || !callbackPassed || !wavPassed || !padsPassed || !kitPassed || !workflowPassed ||
        !lifecyclePassed || !chopPassed || !chopOutputPassed || !kitFormatPassed) {
        std::fprintf(stderr, "Audio tests: validation=%d callback=%d wav=%d pads=%d kit=%d workflow=%d lifecycle=%d chop=%d chopOutput=%d kitFormat=%d\n",
                     validationPassed, callbackPassed, wavPassed, padsPassed, kitPassed, workflowPassed, lifecyclePassed,
                     chopPassed, chopOutputPassed, kitFormatPassed);
        return 1;
    }
    return 0;
}
