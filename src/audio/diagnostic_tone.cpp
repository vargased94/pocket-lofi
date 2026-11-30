#include "diagnostic_tone.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <numbers>

namespace pocket_lofi::audio {
namespace {
static_assert(std::atomic<bool>::is_always_lock_free,
              "The audio trigger must not use a lock in the callback.");

constexpr int requestedSampleRate = 48'000;
constexpr Uint8 requestedChannels = 2;
constexpr Uint16 diagnosticFrames = 512;
constexpr std::array<Uint16, 3> performFrames{128, 256, diagnosticFrames};
constexpr std::uint64_t toneDurationSeconds = 1;
constexpr std::uint64_t fadeMilliseconds = 10;
constexpr int callbackChannels = 2;
constexpr double twoPi = 2.0 * std::numbers::pi_v<double>;
}

bool DiagnosticTone::prepare(int sampleRate, double frequency,
                             std::uint64_t durationFrames,
                             std::uint64_t fadeFrames) noexcept {
    if (sampleRate <= 0 || !std::isfinite(frequency) || frequency <= 0.0 ||
        frequency >= static_cast<double>(sampleRate) / 2.0 || durationFrames == 0 ||
        fadeFrames == 0 || fadeFrames > durationFrames / 2) {
        prepared_ = false;
        active_ = false;
        durationFrames_ = 0;
        fadeFrames_ = 0;
        return false;
    }

    phase_ = 0.0;
    phaseStep_ = twoPi * frequency / static_cast<double>(sampleRate);
    cursor_ = 0;
    durationFrames_ = durationFrames;
    fadeFrames_ = fadeFrames;
    active_ = false;
    prepared_ = std::isfinite(phaseStep_) && phaseStep_ > 0.0;
    return prepared_;
}

void DiagnosticTone::requestStart() noexcept {
    // Repeated requests before the next audio block coalesce into one trigger.
    pendingStart_.store(true, std::memory_order_release);
}

void DiagnosticTone::callback(void* userdata, Uint8* stream, int length) noexcept {
    if (stream == nullptr || length <= 0) {
        return;
    }

    auto* tone = static_cast<DiagnosticTone*>(userdata);
    const auto byteCount = static_cast<std::size_t>(length);
    if (tone == nullptr) {
        std::memset(stream, 0, byteCount);
        return;
    }

    if (tone->pendingStart_.exchange(false, std::memory_order_acquire)) {
        tone->start();
    }

    const auto frameBytes = static_cast<std::size_t>(callbackChannels) * sizeof(float);
    const auto frames = byteCount / frameBytes;
    tone->render(reinterpret_cast<float*>(stream), frames);
    const auto renderedBytes = frames * frameBytes;
    if (renderedBytes < byteCount) {
        std::memset(stream + renderedBytes, 0, byteCount - renderedBytes);
    }
}

void DiagnosticTone::start() noexcept {
    if (!prepared_) {
        active_ = false;
        return;
    }
    phase_ = 0.0;
    cursor_ = 0;
    active_ = true;
}

void DiagnosticTone::render(float* interleaved, std::size_t frames) noexcept {
    if (interleaved == nullptr) {
        return;
    }

    for (std::size_t i = 0; i < frames; ++i) {
        float sample = 0.0F;
        if (active_ && cursor_ < durationFrames_) {
            const auto remaining = durationFrames_ - cursor_;
            double envelope = 1.0;
            if (cursor_ < fadeFrames_) {
                envelope = static_cast<double>(cursor_) / static_cast<double>(fadeFrames_);
            }
            if (remaining <= fadeFrames_) {
                const auto fadeOut = static_cast<double>(remaining - 1) /
                                     static_cast<double>(fadeFrames_);
                envelope = std::min(envelope, fadeOut);
            }
            sample = peakAmplitude * static_cast<float>(envelope * std::sin(phase_));
            phase_ += phaseStep_;
            if (phase_ >= twoPi) {
                phase_ -= twoPi;
            }
            ++cursor_;
            if (cursor_ == durationFrames_) {
                active_ = false;
            }
        }
        interleaved[i * callbackChannels] = sample;
        interleaved[i * callbackChannels + 1] = sample;
    }
}

AudioOutput::~AudioOutput() { close(); }

bool AudioOutput::open(const PerformWavPaths& padWavPaths, Mode mode, const PerformWavPaths& labels) noexcept {
    if (device_ != 0) {
        return true;
    }
    if ((SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO) == 0) {
        std::snprintf(status_.data(), status_.size(), "AUDIO OFF");
        return false;
    }

    SDL_AudioSpec desired{};
    desired.freq = requestedSampleRate;
    desired.format = AUDIO_F32SYS;
    desired.channels = requestedChannels;
    desired.callback = &AudioOutput::callback;
    desired.userdata = this;

    const auto tryOpen = [&](Uint16 frames) {
        desired.samples = frames;
        device_ = SDL_OpenAudioDevice(nullptr, 0, &desired, &obtained_,
                                      SDL_AUDIO_ALLOW_FREQUENCY_CHANGE |
                                      SDL_AUDIO_ALLOW_SAMPLES_CHANGE);
        return device_ != 0;
    };
    if (mode == Mode::Perform) {
        for (const auto frames : performFrames) {
            if (tryOpen(frames)) {
                break;
            }
        }
    } else {
        tryOpen(diagnosticFrames);
    }
    if (device_ == 0) {
        std::snprintf(status_.data(), status_.size(), "AUDIO OFF");
        return false;
    }

    if (obtained_.freq <= 0 || obtained_.format != AUDIO_F32SYS ||
        obtained_.channels != requestedChannels || obtained_.samples == 0 ||
        !tone_.prepare(obtained_.freq, DiagnosticTone::frequencyHz,
                       static_cast<std::uint64_t>(obtained_.freq) * toneDurationSeconds,
                       static_cast<std::uint64_t>(obtained_.freq) * fadeMilliseconds / 1000)) {
        SDL_CloseAudioDevice(device_);
        device_ = 0;
        std::snprintf(status_.data(), status_.size(), "AUDIO FORMAT UNSUPPORTED");
        return false;
    }

    bool clipLoaded = false;
    try {
        const auto wav = makeSyntheticPcm16Wav();
        clipLoaded = clip_.loadPcm16(wav, obtained_.freq);
    } catch (...) {
        clipLoaded = false;
    }
    if (!clipLoaded) {
        SDL_CloseAudioDevice(device_);
        device_ = 0;
        std::snprintf(status_.data(), status_.size(), "WAV TEST UNAVAILABLE");
        return false;
    }

    try {
        for (std::size_t pad = 0; pad < padWavPaths.size(); ++pad) {
            const auto* path = padWavPaths[pad];
            if (path == nullptr) {
                continue;
            }
            auto asset = preparePerformAsset(path, obtained_.freq,
                labels[pad] == nullptr ? std::string_view{} : std::string_view{labels[pad]});
            if (!asset || kitBytes(kits_[0]) + asset->wav.size() + asset->clip.bytes() > maxPerformKitBytes) {
                close();
                const auto id = padId(pad);
                std::snprintf(status_.data(), status_.size(), "%s WAV REJECTED", id.data());
                SDL_SetError("Invalid WAV or kit memory limit: %s", path);
                return false;
            }
            kitViews_[0][pad] = &asset->clip;
            kits_[0][pad] = std::move(asset);
        }
    } catch (...) {
        close();
        std::snprintf(status_.data(), status_.size(), "KIT UNAVAILABLE");
        return false;
    }

    std::snprintf(status_.data(), status_.size(), "AUDIO %dHz F32 %uch %uf P:TONE V:WAV READY",
                  obtained_.freq, static_cast<unsigned>(obtained_.channels),
                  static_cast<unsigned>(obtained_.samples));
    SDL_PauseAudioDevice(device_, 0);
    return true;
}

void AudioOutput::close() noexcept {
    if (device_ == 0) {
        return;
    }
    SDL_PauseAudioDevice(device_, 1);
    SDL_CloseAudioDevice(device_);
    device_ = 0;
    obtained_ = {};
    pending_.store(Request::None, std::memory_order_relaxed);
    playback_ = Request::None;
    clipCursor_ = 0;
    pendingPads_.store(0, std::memory_order_relaxed);
    padVoices_ = {};
    pendingKit_.store(-1, std::memory_order_relaxed);
    activeKit_.store(0, std::memory_order_relaxed);
    kitViews_ = {};
    kits_ = {};
}

bool AudioOutput::handle(const SDL_Event& event) noexcept {
    if (event.type != SDL_KEYDOWN || event.key.repeat != 0 ||
        (event.key.keysym.scancode != SDL_SCANCODE_P &&
         event.key.keysym.scancode != SDL_SCANCODE_V)) {
        return false;
    }
    if (device_ != 0) {
        pending_.store(event.key.keysym.scancode == SDL_SCANCODE_P ? Request::Tone : Request::Wav,
                       std::memory_order_release);
    }
    return true;
}

bool AudioOutput::playTestClip() noexcept {
    if (device_ == 0) {
        return false;
    }
    pending_.store(Request::Wav, std::memory_order_release);
    return true;
}

bool AudioOutput::playPad(std::size_t pad) noexcept {
    if (device_ == 0 || pad >= performPadCount) {
        return false;
    }
    pendingPads_.fetch_or(std::uint64_t{1} << pad, std::memory_order_release);
    return true;
}

bool AudioOutput::submitKit(KitAssets kit) noexcept {
    if (!available() || kitPending() || kitBytes(kit) > maxPerformKitBytes) {
        return false;
    }
    const int slot = 1 - activeKit_.load(std::memory_order_acquire);
    kits_[slot] = std::move(kit);
    for (std::size_t pad = 0; pad < performPadCount; ++pad) {
        const auto* asset = kits_[slot][pad].get();
        kitViews_[slot][pad] = asset == nullptr ? nullptr : &asset->clip;
    }
    pendingKit_.store(slot, std::memory_order_release);
    return true;
}

void AudioOutput::retireKit() noexcept {
    if (!kitPending()) {
        const int slot = 1 - activeKit_.load(std::memory_order_acquire);
        kitViews_[slot] = {};
        kits_[slot] = {};
    }
}

void AudioOutput::callback(void* userdata, Uint8* stream, int length) noexcept {
    if (stream == nullptr || length <= 0) {
        return;
    }
    auto* output = static_cast<AudioOutput*>(userdata);
    const auto byteCount = static_cast<std::size_t>(length);
    if (output == nullptr) {
        std::memset(stream, 0, byteCount);
        return;
    }

    int slot = output->activeKit_.load(std::memory_order_relaxed);
    const int pending = output->pendingKit_.load(std::memory_order_acquire);
    if (pending >= 0) {
        output->padVoices_.retireChanged(output->kitViews_[slot], output->kitViews_[pending]);
        slot = pending;
        output->activeKit_.store(slot, std::memory_order_release);
        output->pendingKit_.store(-1, std::memory_order_release);
    }

    const auto request = output->pending_.exchange(Request::None, std::memory_order_acquire);
    const auto padTriggers = output->pendingPads_.exchange(0, std::memory_order_acquire);
    if (padTriggers != 0) {
        output->playback_ = Request::None;
    } else if (request != Request::None) {
        output->padVoices_ = {};
        output->playback_ = request;
        output->clipCursor_ = 0;
        if (request == Request::Tone) {
            output->tone_.start();
        }
    }

    constexpr auto frameBytes = static_cast<std::size_t>(callbackChannels) * sizeof(float);
    const auto frames = byteCount / frameBytes;
    auto* samples = reinterpret_cast<float*>(stream);
    if (output->playback_ == Request::Tone) {
        output->tone_.render(samples, frames);
    } else if (output->playback_ == Request::Wav) {
        output->clip_.render(samples, frames, output->clipCursor_);
    } else {
        output->padVoices_.render(samples, frames, padTriggers, output->kitViews_[slot], output->clip_);
    }
    const auto renderedBytes = frames * frameBytes;
    if (renderedBytes < byteCount) {
        std::memset(stream + renderedBytes, 0, byteCount - renderedBytes);
    }
}

} // namespace pocket_lofi::audio
