#pragma once

#include <SDL.h>

#include "wav_clip.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace pocket_lofi::audio {

class AudioOutput;

class DiagnosticTone final {
public:
    static constexpr float peakAmplitude = 0.0630957344F; // -24 dBFS
    static constexpr double frequencyHz = 440.0;

    [[nodiscard]] bool prepare(int sampleRate, double frequency,
                               std::uint64_t durationFrames,
                               std::uint64_t fadeFrames) noexcept;
    void requestStart() noexcept;

    static void callback(void* userdata, Uint8* stream, int length) noexcept;

private:
    friend class AudioOutput;

    void render(float* interleaved, std::size_t frames) noexcept;
    void start() noexcept;

    std::atomic<bool> pendingStart_{false};
    double phase_ = 0.0;
    double phaseStep_ = 0.0;
    std::uint64_t cursor_ = 0;
    std::uint64_t durationFrames_ = 0;
    std::uint64_t fadeFrames_ = 0;
    bool prepared_ = false;
    bool active_ = false;
};

class AudioOutput final {
public:
    AudioOutput() = default;
    AudioOutput(const AudioOutput&) = delete;
    AudioOutput& operator=(const AudioOutput&) = delete;
    ~AudioOutput();

    [[nodiscard]] bool open() noexcept;
    void close() noexcept;
    [[nodiscard]] bool handle(const SDL_Event& event) noexcept;
    [[nodiscard]] bool playTestClip() noexcept;
    [[nodiscard]] const char* status() const noexcept { return status_.data(); }
    [[nodiscard]] bool available() const noexcept { return device_ != 0; }

private:
    enum class Request : std::uint8_t { None, Tone, Wav };
    enum class Playback : std::uint8_t { Silent, Tone, Wav };
    static_assert(std::atomic<Request>::is_always_lock_free,
                  "Audio playback requests must not use a lock in the callback.");

    static void callback(void* userdata, Uint8* stream, int length) noexcept;

    SDL_AudioDeviceID device_ = 0;
    SDL_AudioSpec obtained_{};
    DiagnosticTone tone_{};
    WavClip clip_{};
    // Single producer; pending requests coalesce to the latest command per audio block.
    std::atomic<Request> pending_{Request::None};
    Playback playback_ = Playback::Silent;
    std::size_t clipCursor_ = 0;
    std::array<char, 64> status_{'A', 'U', 'D', 'I', 'O', ' ', 'O', 'F', 'F', '\0'};
};

} // namespace pocket_lofi::audio
