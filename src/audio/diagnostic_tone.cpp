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

constexpr std::uint64_t previewPresent = std::uint64_t{1} << 63;
constexpr std::uint64_t previewStop = std::uint64_t{1} << 62;
// Bits 0-23 length - 1, 24-47 start, 48-53 pad, 54-59 pitch + 24, 60 reverse,
// 61 loop, 62 stop, 63 present. Start < 2^24 and length <= 2^24 fit 24 bits each.
constexpr int previewStartShift = 24;
constexpr int previewPadShift = previewStartShift * 2;
constexpr int previewPitchShift = previewPadShift + 6;
constexpr std::uint64_t previewReverse = std::uint64_t{1} << 60;
constexpr std::uint64_t previewLoop = std::uint64_t{1} << 61;
constexpr std::uint64_t previewFrameMask = (std::uint64_t{1} << previewStartShift) - 1;
static_assert(maxRegionFrames - 1 <= previewFrameMask && performPadCount <= 64 &&
              maxPadPitch - minPadPitch < 64 && previewPitchShift + 6 <= 60,
              "Preview frames, pad, pitch and mode must fit in their packed fields.");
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
            kits_[0][pad] = wholePad(std::move(asset));
        }
        if (!buildViews(kits_[0], kitViews_[0])) {
            close();
            std::snprintf(status_.data(), status_.size(), "KIT UNAVAILABLE");
            return false;
        }
    } catch (...) {
        close();
        std::snprintf(status_.data(), status_.size(), "KIT UNAVAILABLE");
        return false;
    }

    std::snprintf(status_.data(), status_.size(), "AUDIO %dHz F32 %uch %uf P:TONE V:WAV READY",
                  obtained_.freq, static_cast<unsigned>(obtained_.channels),
                  static_cast<unsigned>(obtained_.samples));
    // The callback is not running yet, so the clock can be configured here.
    clock_.configure(static_cast<std::uint32_t>(obtained_.freq));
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
    commands_.reset();
    recorded_.reset();
    recordArmed_.store(false, std::memory_order_relaxed);
    droppedRecords_.store(0, std::memory_order_relaxed);
    liveUntil_ = {};
    pendingPattern_.store(-1, std::memory_order_relaxed);
    activePattern_.store(0, std::memory_order_relaxed);
    patterns_ = {};
    transport_.store(Transport::None, std::memory_order_relaxed);
    clock_ = {};
    playing_.store(false, std::memory_order_relaxed);
    playStep_.store(0, std::memory_order_relaxed);
    fallbackMask_.store(0, std::memory_order_relaxed);
    for (auto& release : fallbackRelease_) {
        release.store(0, std::memory_order_relaxed);
    }
    panic_.store(false, std::memory_order_relaxed);
    pendingPreview_.store(0, std::memory_order_relaxed);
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

std::uint32_t AudioOutput::triggerPad(std::size_t pad) noexcept {
    if (device_ == 0 || pad >= performPadCount) {
        return 0;
    }
    if (++nextTrigger_ == 0) {
        nextTrigger_ = 1; // 0 means "no trigger"
    }
    const AudioCommand command{AudioCommandType::Trigger, static_cast<std::uint8_t>(pad), nextTrigger_};
    if (!commands_.push(command, releaseReserve)) {
        ++rejectedTriggers_;
        return 0;
    }
    return nextTrigger_;
}

void AudioOutput::releasePad(std::size_t pad, std::uint32_t trigger) noexcept {
    if (device_ == 0 || pad >= performPadCount || trigger == 0) {
        return;
    }
    if (!commands_.push({AudioCommandType::Release, static_cast<std::uint8_t>(pad), trigger})) {
        // Newer than everything queued, so the callback applies it after the queue.
        ++fallbackReleases_;
        fallbackRelease_[pad].store(trigger, std::memory_order_relaxed);
        fallbackMask_.fetch_or(std::uint64_t{1} << pad, std::memory_order_release);
    }
}

void AudioOutput::panic() noexcept {
    if (device_ != 0) {
        panic_.store(true, std::memory_order_release);
    }
}

bool AudioOutput::submitPattern(const Pattern& pattern, bool atNextBar) noexcept {
    if (device_ == 0 || patternPending() || pattern.bpm < minBpm || pattern.bpm > maxBpm ||
        pattern.swing < minSwing || pattern.swing > maxSwing || pattern.count > maxPatternEvents ||
        pattern.bars < 1 || pattern.bars > maxBars) {
        return false;
    }
    const int slot = 1 - activePattern_.load(std::memory_order_acquire);
    patterns_[slot] = pattern;
    pendingAtBar_.store(atNextBar, std::memory_order_relaxed);
    pendingPattern_.store(slot, std::memory_order_release);
    return true;
}

void AudioOutput::setRecording(bool armed) noexcept {
    recordArmed_.store(armed, std::memory_order_relaxed);
}

bool AudioOutput::popRecorded(RecordedHit& hit) noexcept {
    return recorded_.pop(hit);
}

void AudioOutput::play() noexcept {
    if (device_ != 0) {
        transport_.store(Transport::Play, std::memory_order_release);
    }
}

void AudioOutput::stopTransport() noexcept {
    if (device_ != 0) {
        transport_.store(Transport::Stop, std::memory_order_release);
    }
}

bool AudioOutput::previewRegion(std::size_t pad, SampleRegion region, int pitch, bool reverse,
                                bool loop) noexcept {
    if (device_ == 0 || kitPending() || pad >= performPadCount || !validPadPitch(pitch)) {
        return false;
    }
    const auto& kitPad = kit()[pad];
    if (!kitPad) {
        return false;
    }
    const auto& clip = kitPad.asset->clip;
    const auto output = mapRegion(region, clip.sourceFrames(), clip.frames());
    if (!output) {
        return false;
    }
    pendingPreview_.store(previewPresent |
                              (static_cast<std::uint64_t>(pitch - minPadPitch) << previewPitchShift) |
                              (static_cast<std::uint64_t>(pad) << previewPadShift) |
                              (static_cast<std::uint64_t>(output->start) << previewStartShift) |
                              (static_cast<std::uint64_t>(output->end - output->start) - 1) |
                              (reverse ? previewReverse : 0) | (loop ? previewLoop : 0),
                          std::memory_order_release);
    return true;
}

void AudioOutput::stopPreview() noexcept {
    if (device_ != 0) {
        pendingPreview_.store(previewPresent | previewStop, std::memory_order_release);
    }
}

bool AudioOutput::submitKit(KitAssets kit) noexcept {
    if (!available() || kitPending() || kitBytes(kit) > maxPerformKitBytes) {
        return false;
    }
    const int slot = 1 - activeKit_.load(std::memory_order_acquire);
    PadVoices::Views views{};
    if (!buildViews(kit, views)) {
        return false;
    }
    kits_[slot] = std::move(kit);
    kitViews_[slot] = views;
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
        // Main refuses previews while a kit is pending, so a request seen here
        // was prepared against the previous kit.
        output->pendingPreview_.store(0, std::memory_order_relaxed);
        output->padVoices_.stopPreview();
        slot = pending;
        output->activeKit_.store(slot, std::memory_order_release);
        output->pendingKit_.store(-1, std::memory_order_release);
    }
    const auto preview = output->pendingPreview_.exchange(0, std::memory_order_acquire);
    if ((preview & previewPresent) != 0) {
        if ((preview & previewStop) != 0) {
            output->padVoices_.stopPreview();
        } else {
            const auto start = static_cast<std::size_t>((preview >> previewStartShift) & previewFrameMask);
            output->padVoices_.startPreview(static_cast<std::size_t>((preview >> previewPadShift) & 0x3fU), start,
                                            start + static_cast<std::size_t>(preview & previewFrameMask) + 1,
                                            output->kitViews_[slot],
                                            pitchStep(static_cast<int>((preview >> previewPitchShift) & 0x3fU) +
                                                      minPadPitch),
                                            (preview & previewReverse) != 0, (preview & previewLoop) != 0);
        }
    }

    // Transport, then pattern snapshot, both at the block start and before the
    // commands, so a pad recorded in this block lands at the block start position.
    // The transport is read first: main publishes the pattern before Play, so
    // acquiring Play makes that pattern visible to the check below.
    const auto transport = output->transport_.exchange(Transport::None, std::memory_order_acquire);
    int patternSlot = output->activePattern_.load(std::memory_order_relaxed);
    const int pendingPattern = output->pendingPattern_.load(std::memory_order_acquire);
    // A pattern queued for the next bar waits while playing; renderSequenced
    // switches on the bar line. Stopped (or starting now), it applies at once.
    const bool queued = pendingPattern >= 0 && output->pendingAtBar_.load(std::memory_order_relaxed) &&
                        output->clock_.playing() && transport != Transport::Play;
    if (pendingPattern >= 0 && !queued) {
        patternSlot = pendingPattern;
        output->activePattern_.store(patternSlot, std::memory_order_release);
        output->pendingPattern_.store(-1, std::memory_order_release);
        output->clock_.update(output->patterns_[patternSlot]);
    }
    const auto& pattern = output->patterns_[patternSlot];
    if (transport == Transport::Play) {
        output->clock_.start(pattern);
    } else if (transport == Transport::Stop) {
        output->clock_.stop();
    }

    const auto request = output->pending_.exchange(Request::None, std::memory_order_acquire);
    const bool recording = output->recordArmed_.load(std::memory_order_relaxed) && output->clock_.playing();
    // Commands in FIFO order, then fallback releases (newer than the queue), then
    // the panic. All loops are bounded by the queue capacity and the pad count.
    bool padActivity = false;
    const auto& views = output->kitViews_[slot];
    AudioCommand command;
    while (output->commands_.pop(command)) {
        padActivity = true;
        if (command.type == AudioCommandType::Trigger) {
            output->padVoices_.trigger(command.pad, command.trigger, views);
            // Overdub: main quantizes and stores it; a full return queue drops it and counts.
            if (recording) {
                if (!output->recorded_.push({command.pad, output->clock_.position(pattern)})) {
                    output->droppedRecords_.fetch_add(1, std::memory_order_relaxed);
                }
                // The hit may be quantized forward; skip the same pad if the sequencer
                // reaches it within half a sixteenth, so this pass does not double it.
                output->liveUntil_[command.pad] = output->clock_.frame() + output->clock_.frameOfTicks(stepTicks / 2);
            }
        } else {
            output->padVoices_.release(command.pad, command.trigger, views);
        }
    }
    auto fallback = output->fallbackMask_.exchange(0, std::memory_order_acquire);
    for (std::size_t pad = 0; fallback != 0; ++pad, fallback >>= 1) {
        if ((fallback & 1U) != 0) {
            output->padVoices_.release(pad, output->fallbackRelease_[pad].exchange(0, std::memory_order_relaxed),
                                       views);
        }
    }
    if (output->panic_.exchange(false, std::memory_order_acquire)) {
        output->padVoices_.panic();
    }
    if (padActivity) {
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
        if (renderSequenced(output->padVoices_, output->clock_, pattern, samples, frames, views, output->clip_,
                            &output->liveUntil_, queued ? &output->patterns_[pendingPattern] : nullptr)) {
            patternSlot = pendingPattern;
            output->activePattern_.store(patternSlot, std::memory_order_release);
            output->pendingPattern_.store(-1, std::memory_order_release);
        }
    }
    output->playing_.store(output->clock_.playing(), std::memory_order_relaxed);
    output->playStep_.store(output->clock_.step(output->patterns_[patternSlot]), std::memory_order_relaxed);
    const auto renderedBytes = frames * frameBytes;
    if (renderedBytes < byteCount) {
        std::memset(stream + renderedBytes, 0, byteCount - renderedBytes);
    }
}

} // namespace pocket_lofi::audio
