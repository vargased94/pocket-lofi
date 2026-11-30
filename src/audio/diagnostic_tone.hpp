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

    enum class Mode { Diagnostic, Perform };
    [[nodiscard]] bool open(const PerformWavPaths& padWavPaths = {},
                            Mode mode = Mode::Diagnostic, const PerformWavPaths& labels = {}) noexcept;
    void close() noexcept;
    [[nodiscard]] bool handle(const SDL_Event& event) noexcept;
    [[nodiscard]] bool playTestClip() noexcept;
    [[nodiscard]] bool playPad(std::size_t pad) noexcept;
    [[nodiscard]] bool submitKit(KitAssets kit) noexcept;
    void retireKit() noexcept;
    [[nodiscard]] bool kitPending() const noexcept { return pendingKit_.load(std::memory_order_acquire) >= 0; }
    [[nodiscard]] const KitAssets& kit() const noexcept {
        return kits_[activeKit_.load(std::memory_order_acquire)];
    }
    void summarizeFallback(std::span<WaveformColumn> columns) const noexcept { clip_.summarize(columns); }
    [[nodiscard]] const char* status() const noexcept { return status_.data(); }
    [[nodiscard]] bool available() const noexcept { return device_ != 0; }
    [[nodiscard]] int sampleRate() const noexcept { return obtained_.freq; }
    [[nodiscard]] Uint16 blockFrames() const noexcept { return obtained_.samples; }

private:
    enum class Request : std::uint8_t { None, Tone, Wav };
    static_assert(std::atomic<Request>::is_always_lock_free && std::atomic<std::uint64_t>::is_always_lock_free &&
                  std::atomic<int>::is_always_lock_free,
                  "Audio playback requests must not use a lock in the callback.");

    static void callback(void* userdata, Uint8* stream, int length) noexcept;

    SDL_AudioDeviceID device_ = 0;
    SDL_AudioSpec obtained_{};
    DiagnosticTone tone_{};
    WavClip clip_{};
    // Owners are written and retired by main only. Audio reads raw pointers from
    // the active slot and acknowledges the switch before main may reuse the old slot.
    std::array<KitAssets, 2> kits_{};
    std::array<PadVoices::Clips, 2> kitViews_{};
    std::atomic<int> activeKit_{0};
    std::atomic<int> pendingKit_{-1};
    PadVoices padVoices_{};
    // Single producer; pending requests coalesce to the latest command per audio block.
    std::atomic<Request> pending_{Request::None};
    // One bit per pad preserves simultaneous pads and coalesces repeated hits on one pad.
    std::atomic<std::uint64_t> pendingPads_{0};
    Request playback_ = Request::None;
    std::size_t clipCursor_ = 0;
    std::array<char, 64> status_{'A', 'U', 'D', 'I', 'O', ' ', 'O', 'F', 'F', '\0'};
};

} // namespace pocket_lofi::audio
