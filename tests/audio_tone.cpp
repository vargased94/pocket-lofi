#include "audio/diagnostic_tone.hpp"
#include "audio/wav_clip.hpp"

#include <SDL.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
#include <string_view>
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

bool wavLoadingAndPlayback() {
    const auto validWav = pocket_lofi::audio::makeSyntheticPcm16Wav();
    pocket_lofi::audio::WavClip clip;
    if (!clip.loadPcm16(validWav, 48000)) {
        std::fprintf(stderr, "Generated PCM16 WAV was rejected\n");
        return false;
    }
    const auto validFrames = clip.frames();
    if (validFrames < 11'900 || validFrames > 12'100 || clip.loadPcm16(validWav, 0)) {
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
    const bool opened = output.open() && output.available() &&
        std::string_view{output.status()}.find("F32 2ch") != std::string_view::npos &&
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
        output.close();
        output.close();
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return accepted && repeatIgnored && wavAccepted && padClipAccepted && !output.available();
    }

    std::fprintf(stderr, "SDL audio output open failed: %s (%s)\n", output.status(), SDL_GetError());
    output.close();
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    return false;
}
}

int main() {
    SDL_SetMainReady();
    const bool validationPassed = toneValidation();
    const bool callbackPassed = toneCallback();
    const bool wavPassed = wavLoadingAndPlayback();
    const bool lifecyclePassed = outputLifecycle();
    if (!validationPassed || !callbackPassed || !wavPassed || !lifecyclePassed) {
        std::fprintf(stderr, "Audio tests: validation=%d callback=%d wav=%d lifecycle=%d\n",
                     validationPassed, callbackPassed, wavPassed, lifecyclePassed);
        return 1;
    }
    return 0;
}
