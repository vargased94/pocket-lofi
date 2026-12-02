#include "diagnostic_tone.hpp"

#include <bit>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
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

bool AudioOutput::open(const PerformWavPaths& padWavPaths, Mode mode, const PerformWavPaths& labels,
                       int preferredFrames) noexcept {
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
        // A valid preferred block goes first (set from the launcher on the console).
        if (validBlock(preferredFrames)) {
            tryOpen(static_cast<Uint16>(preferredFrames));
        }
        for (const auto frames : performFrames) {
            if (device_ != 0 || tryOpen(frames)) {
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
        !prepareMasterFx() ||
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
    // The callback is not running yet, so the clock and the master chain can be set here.
    clock_.configure(static_cast<std::uint32_t>(obtained_.freq));
    appliedMasterFx_ = fxWords({}); // prepare restored the defaults
    appliedMixer_ = MixerSettings{}.pack(); // close reset the voices and their channels
    mixer_ = {};
    padVoices_.setMixer(mixer_, 0, obtained_.freq); // profile coefficients for this rate
    meterWeighting_.prepare(obtained_.freq);
    try {
        captureRing_.assign(captureCapacity, 0.0F); // main thread, before the device starts
    } catch (...) {
        captureRing_.clear(); // capture unavailable; playback is unaffected
    }
    captureWrite_.store(0, std::memory_order_relaxed);
    captureRead_.store(0, std::memory_order_relaxed);
    capturing_.store(false, std::memory_order_relaxed);
    // Skip-back (ADR-036): 30 s of float stereo, about 11 MiB at 48 kHz.
    try {
        skipFrames_ = static_cast<std::size_t>(obtained_.freq) * skipBackSeconds;
        skipRing_.assign(skipFrames_ * 2, 0.0F);
    } catch (...) {
        skipRing_.clear(); // skip-back unavailable; playback is unaffected
        skipFrames_ = 0;
    }
    skipWrite_ = 0;
    skipFilled_ = 0;
    skipFreeze_.store(0, std::memory_order_relaxed);
    skipFrozen_.store(0, std::memory_order_relaxed);
    skipToken_ = 0;
    callbackLoad_.reset();
    counterHz_ = SDL_GetPerformanceFrequency();
    lastCallbackStart_ = 0;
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
    triggerReceipts_.reset();
    meterBlocks_.reset();
    droppedTriggerReceipts_.store(0, std::memory_order_relaxed);
    callbackFrame_ = 0;
    recorded_.reset();
    history_.reset();
    droppedHistory_.store(0, std::memory_order_relaxed);
    roll_ = {};
    rollOnClock_ = false;
    std::vector<float>{}.swap(skipRing_);
    skipFrames_ = 0;
    skipWrite_ = 0;
    skipFilled_ = 0;
    skipFreeze_.store(0, std::memory_order_relaxed);
    skipFrozen_.store(0, std::memory_order_relaxed);
    skipToken_ = 0;
    recordArmed_.store(false, std::memory_order_relaxed);
    recordingLookback_.store(0, std::memory_order_relaxed);
    droppedRecords_.store(0, std::memory_order_relaxed);
    liveUntil_ = {};
    pendingPattern_.store(-1, std::memory_order_relaxed);
    queuedPattern_.store(-1, std::memory_order_relaxed);
    cancelQueued_.store(false, std::memory_order_relaxed);
    activePattern_.store(0, std::memory_order_relaxed);
    patterns_ = {};
    patternIdentities_ = {};
    transport_.store(Transport::None, std::memory_order_relaxed);
    chainPosition_.store(chainIdle, std::memory_order_relaxed);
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

std::uint32_t AudioOutput::triggerPad(std::size_t pad, std::uint64_t inputCounter) noexcept {
    if (device_ == 0 || pad >= performPadCount) {
        return 0;
    }
    if (++nextTrigger_ == 0) {
        nextTrigger_ = 1; // 0 means "no trigger"
    }
    const AudioCommand command{AudioCommandType::Trigger, static_cast<std::uint8_t>(pad), nextTrigger_, inputCounter};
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

bool AudioOutput::prepareMasterFx() noexcept {
    try {
        return masterFx_.prepare(obtained_.freq, obtained_.samples);
    } catch (...) {
        return false; // the wow delay line could not be allocated
    }
}

bool AudioOutput::setMasterFx(const MasterFxSettings& settings) noexcept {
    if (!settings.valid()) {
        return false;
    }
    masterFxWords_.publish(fxWords(settings));
    return true;
}

bool AudioOutput::startCapture() noexcept {
    if (device_ == 0 || captureRing_.size() != captureCapacity || capturing()) {
        return false;
    }
    // Audio does not write while not capturing, so main can drop old data here.
    captureRead_.store(captureWrite_.load(std::memory_order_acquire), std::memory_order_release);
    captureOverflow_.store(false, std::memory_order_relaxed);
    capturing_.store(true, std::memory_order_release);
    return true;
}

std::size_t AudioOutput::popCapture(std::span<float> out) noexcept {
    const auto read = captureRead_.load(std::memory_order_relaxed);
    const auto write = captureWrite_.load(std::memory_order_acquire);
    const auto count = std::min<std::size_t>((write - read) & ~std::size_t{1}, out.size() & ~std::size_t{1});
    for (std::size_t i = 0; i < count; ++i) {
        out[i] = captureRing_[(read + i) & (captureCapacity - 1)];
    }
    captureRead_.store(read + count, std::memory_order_release);
    return count;
}

bool AudioOutput::requestSkipBack() noexcept {
    if (device_ == 0 || skipRing_.empty() || skipToken_ != 0) {
        return false;
    }
    if (++skipCounter_ == 0) {
        ++skipCounter_;
    }
    skipToken_ = skipCounter_;
    skipFreeze_.store(skipToken_, std::memory_order_release);
    return true;
}

bool AudioOutput::takeSkipBack(std::vector<float>& out) {
    if (skipToken_ == 0 || skipFrozen_.load(std::memory_order_acquire) != skipToken_) {
        return false;
    }
    // Audio writes nothing until the freeze is lifted, so the ring and its
    // positions are main's to read here.
    out.clear();
    try {
        const auto count = skipFilled_;
        const auto first = (skipWrite_ + skipFrames_ - count) % skipFrames_;
        // Leading silence (below half a 16-bit step) is not kept.
        constexpr float quiet = 1.0F / 65536.0F;
        std::size_t lead = 0;
        while (lead < count) {
            const auto frame = (first + lead) % skipFrames_;
            if (std::fabs(skipRing_[frame * 2]) > quiet || std::fabs(skipRing_[frame * 2 + 1]) > quiet) {
                break;
            }
            ++lead;
        }
        out.reserve((count - lead) * 2);
        for (std::size_t i = lead; i < count; ++i) {
            const auto frame = (first + i) % skipFrames_;
            out.push_back(skipRing_[frame * 2]);
            out.push_back(skipRing_[frame * 2 + 1]);
        }
    } catch (...) {
        out.clear();
    }
    skipToken_ = 0;
    skipFreeze_.store(0, std::memory_order_release);
    return true;
}

bool AudioOutput::setMixer(const MixerSettings& settings) noexcept {
    if (!settings.valid()) {
        return false;
    }
    mixerWords_.publish(settings.pack());
    return true;
}

void AudioOutput::panic() noexcept {
    if (device_ != 0) {
        panic_.store(true, std::memory_order_release);
    }
}

bool AudioOutput::submitPattern(const Pattern& pattern, bool atNextBar, std::uint64_t identity) noexcept {
    if (device_ == 0 || chainBusy() || pendingPattern_.load(std::memory_order_acquire) >= 0 ||
        cancelQueued_.load(std::memory_order_acquire) || pattern.bpm < minBpm || pattern.bpm > maxBpm ||
        pattern.swing < minSwing || pattern.swing > maxSwing || pattern.count > maxPatternEvents ||
        pattern.bars < 1 || pattern.bars > maxBars) {
        return false;
    }
    // Queued first: audio stores the new active slot before it clears the queued
    // one, so a slot seen free here is not read by the callback.
    const int queued = queuedPattern_.load(std::memory_order_acquire);
    const int active = activePattern_.load(std::memory_order_acquire);
    int slot = 0;
    while (slot == queued || slot == active) {
        ++slot;
    }
    patterns_[slot] = pattern;
    patternIdentities_[slot] = identity;
    pendingAtBar_.store(atNextBar, std::memory_order_relaxed);
    pendingPattern_.store(slot, std::memory_order_release);
    return true;
}

void AudioOutput::cancelQueuedPattern() noexcept {
    if (device_ != 0) {
        cancelQueued_.store(true, std::memory_order_release);
    }
}

bool AudioOutput::playChain(const PatternChain& chain, std::span<const Pattern> patterns) noexcept {
    if (device_ == 0 || chainBusy() || playing() || kitPending() || patternPending() ||
        chain.count == 0 || chain.count > chain.slots.size() || patterns.size() != maxPatterns ||
        transport_.load(std::memory_order_acquire) != Transport::None) {
        return false;
    }
    for (std::size_t entry = 0; entry < chain.count; ++entry) {
        const auto slot = chain.slots[entry];
        if (slot >= patterns.size()) {
            return false;
        }
        const auto& pattern = patterns[slot];
        if (pattern.bpm < minBpm || pattern.bpm > maxBpm || pattern.swing < minSwing ||
            pattern.swing > maxSwing || pattern.bars < 1 || pattern.bars > maxBars ||
            pattern.count > maxPatternEvents) {
            return false;
        }
        for (std::size_t i = 0; i < pattern.count; ++i) {
            const auto& hit = pattern.events[i];
            if (hit.pad >= performPadCount || hit.tick >= pattern.lengthTicks() ||
                hit.velocity == 0 || hit.velocity > maxVelocity || hit.micro < -maxMicro || hit.micro > maxMicro) {
                return false;
            }
        }
    }
    std::copy(patterns.begin(), patterns.end(), chainPatterns_.begin());
    chain_ = chain;
    chainPosition_.store(chainStarting, std::memory_order_release);
    return true;
}

std::optional<AudioOutput::ChainPlayback> AudioOutput::chainPlayback() const noexcept {
    const auto position = chainPosition_.load(std::memory_order_acquire);
    if (position < 0) {
        return std::nullopt;
    }
    const auto entry = static_cast<std::size_t>(position);
    const auto slot = chain_.slots[entry];
    return ChainPlayback{entry, slot, chainPatterns_[slot].bpm};
}

bool AudioOutput::setRecordingCompensation(std::uint32_t milliseconds) noexcept {
    if (obtained_.freq <= 0) {
        return false;
    }
    const auto frames = (static_cast<std::uint64_t>(milliseconds) * static_cast<std::uint64_t>(obtained_.freq) +
                         500) / 1000;
    if (frames > std::numeric_limits<std::uint32_t>::max()) {
        return false;
    }
    recordingLookback_.store(static_cast<std::uint32_t>(frames), std::memory_order_relaxed);
    return true;
}

void AudioOutput::setRecording(bool armed) noexcept {
    recordArmed_.store(armed, std::memory_order_relaxed);
}

bool AudioOutput::popRecorded(RecordedHit& hit) noexcept {
    return recorded_.pop(hit);
}

void AudioOutput::play() noexcept {
    if (device_ != 0 && !chainBusy()) {
        transport_.store(Transport::Play, std::memory_order_release);
    }
}

void AudioOutput::stopTransport() noexcept {
    if (device_ != 0) {
        transport_.store(Transport::Stop, std::memory_order_release);
    }
}

bool AudioOutput::previewRegion(std::size_t pad, SampleRegion region, int pitch, bool reverse,
                                bool loop, SoundProfile profile) noexcept {
    if (device_ == 0 || kitPending() || pad >= performPadCount || !validPadPitch(pitch) ||
        profile >= SoundProfile::Count) {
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
    pendingPreviewProfile_.store(static_cast<std::uint8_t>(profile), std::memory_order_relaxed);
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
    // CON-06: the performance counter is a bounded clock read (no lock or wait).
    const auto callbackStart = SDL_GetPerformanceCounter();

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
    // Master FX: the latest published settings, once per block.
    // A torn read (main writing meanwhile) is dropped and retried on the next block.
    if (std::array<std::uint64_t, 2> fx{};
        output->masterFxWords_.read(fx) && fx != output->appliedMasterFx_) {
        MasterFxSettings settings;
        if (MasterFxSettings::unpack({fx[0], fx[1]}, settings)) {
            static_cast<void>(output->masterFx_.apply(settings));
        }
        output->appliedMasterFx_ = fx;
    }
    if (MixerSettings::Words mix{}; output->mixerWords_.read(mix) && mix != output->appliedMixer_) {
        if (MixerSettings::unpack(mix, output->mixer_)) {
            output->padVoices_.setMixer(output->mixer_, static_cast<std::uint32_t>(output->obtained_.freq / 100),
                                          output->obtained_.freq);
        }
        output->appliedMixer_ = mix;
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
                                            (preview & previewReverse) != 0, (preview & previewLoop) != 0,
                                            static_cast<SoundProfile>(std::min<std::uint8_t>(
                                                output->pendingPreviewProfile_.load(std::memory_order_relaxed),
                                                static_cast<std::uint8_t>(SoundProfile::Count) - 1)));
        }
    }

    // Transport, then pattern snapshot, both at the block start and before the
    // commands, so a pad recorded in this block lands at the block start position.
    // The transport is read first: main publishes the pattern before Play, so
    // acquiring Play makes that pattern visible to the check below.
    const auto transport = output->transport_.exchange(Transport::None, std::memory_order_acquire);
    const auto chainPosition = output->chainPosition_.load(std::memory_order_acquire);
    int patternSlot = output->activePattern_.load(std::memory_order_relaxed);
    int queuedSlot = output->queuedPattern_.load(std::memory_order_relaxed);
    // The cancel is read before the submission: main never submits while a cancel
    // is outstanding, so a submission seen here is older and the cancel covers it.
    const bool cancel = output->cancelQueued_.load(std::memory_order_acquire);
    const int pendingPattern = output->pendingPattern_.load(std::memory_order_acquire);
    // A pattern queued for the next bar waits while playing; renderSequenced
    // switches on the bar line. Stopped (or starting now), it applies at once.
    const bool waitForBar = output->clock_.playing() && transport != Transport::Play;
    if (pendingPattern >= 0) {
        if (output->pendingAtBar_.load(std::memory_order_relaxed) && waitForBar) {
            queuedSlot = pendingPattern; // replaces an older queued switch
        } else {
            queuedSlot = -1;
            patternSlot = pendingPattern;
        }
    }
    if (cancel) {
        queuedSlot = -1;
    }
    if (queuedSlot >= 0 && !waitForBar) {
        patternSlot = queuedSlot;
        queuedSlot = -1;
    }
    if (patternSlot != output->activePattern_.load(std::memory_order_relaxed)) {
        output->activePattern_.store(patternSlot, std::memory_order_release);
        output->clock_.update(output->patterns_[patternSlot]);
    }
    // Active before queued, queued before releasing the submission and the cancel.
    output->queuedPattern_.store(queuedSlot, std::memory_order_release);
    if (pendingPattern >= 0) {
        output->pendingPattern_.store(-1, std::memory_order_release);
    }
    if (cancel) {
        output->cancelQueued_.store(false, std::memory_order_release);
    }
    const auto& pattern = output->patterns_[patternSlot];
    bool chaining = chainPosition != chainIdle;
    auto chainEntry = chainPosition >= 0 ? static_cast<std::size_t>(chainPosition) : 0;
    if (transport == Transport::Stop || (chaining && pending >= 0)) {
        output->clock_.stop();
        chaining = false;
    } else if (chainPosition == chainStarting) {
        output->clock_.start(output->chainPatterns_[output->chain_.slots[0]]);
        output->playback_ = Request::None;
    } else if (transport == Transport::Play) {
        output->clock_.start(pattern);
    }

    const auto request = output->pending_.exchange(Request::None, std::memory_order_acquire);
    const bool recording = !chaining && output->recordArmed_.load(std::memory_order_relaxed) && output->clock_.playing();
    // Retroactive history (ADR-036): every applied hit while the transport runs.
    const bool keepHistory = !chaining && output->clock_.playing();
    // Note repeat (ADR-037): held pads keep their frame domain, rebased when the
    // transport starts or stops.
    const auto division = static_cast<RollDivision>(
        std::min<std::uint8_t>(output->rollDivision_.load(std::memory_order_relaxed),
                               static_cast<std::uint8_t>(RollDivision::Count) - 1));
    const bool onClock = output->clock_.playing();
    if (division == RollDivision::Off || request != Request::None) {
        output->roll_.clear();
    }
    if (onClock != output->rollOnClock_) {
        output->roll_.rebase(onClock ? output->clock_.frame() : output->callbackFrame_);
        output->rollOnClock_ = onClock;
    }
    const auto rollNow = onClock ? output->clock_.frame() : output->callbackFrame_;
    // DJFX repeat (ADR-038): beat phase at the block start.
    const auto sinceBeat = output->clock_.framesSinceGrid(sequencePpq);
    // Commands in FIFO order, then fallback releases (newer than the queue), then
    // the panic. All loops are bounded by the queue capacity and the pad count.
    bool padActivity = false;
    const auto& views = output->kitViews_[slot];
    AudioCommand command;
    while (output->commands_.pop(command)) {
        padActivity = true;
        if (command.type == AudioCommandType::Trigger) {
            output->padVoices_.trigger(command.pad, command.trigger, views);
            if (division != RollDivision::Off) {
                output->roll_.press(command.pad, command.trigger, rollNow);
            }
            if (keepHistory) {
                const auto lookback = output->recordingLookback_.load(std::memory_order_relaxed);
                // Device frames never restart with the transport, so passes of
                // different runs do not overlap in RECALL.
                if (!output->history_.push({command.pad, defaultVelocity, output->clock_.position(pattern, lookback),
                                            output->patternIdentities_[patternSlot], output->callbackFrame_})) {
                    output->droppedHistory_.fetch_add(1, std::memory_order_relaxed);
                }
            }
            if (command.inputCounter != 0 &&
                !output->triggerReceipts_.push({command.inputCounter, output->callbackFrame_,
                                                command.trigger, command.pad})) {
                output->droppedTriggerReceipts_.fetch_add(1, std::memory_order_relaxed);
            }
            // Overdub: main quantizes and stores it; a full return queue drops it and counts.
            if (recording) {
                const auto lookback = output->recordingLookback_.load(std::memory_order_relaxed);
                const auto time = output->clock_.position(pattern, lookback);
                if (!output->recorded_.push({command.pad, time, output->patternIdentities_[patternSlot]})) {
                    output->droppedRecords_.fetch_add(1, std::memory_order_relaxed);
                }
                // The hit may be quantized forward; skip the same pad if the sequencer
                // reaches it within half a sixteenth, so this pass does not double it.
                output->liveUntil_[command.pad] = output->clock_.frame() + output->clock_.frameOfTicks(stepTicks / 2);
            }
        } else {
            output->padVoices_.release(command.pad, command.trigger, views);
            output->roll_.release(command.pad, command.trigger);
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
        output->padVoices_.setMixer(output->mixer_, 0, output->obtained_.freq); // keep the channels across the reset
        output->playback_ = request;
        output->clipCursor_ = 0;
        if (request == Request::Tone) {
            output->tone_.start();
        }
    }

    constexpr auto frameBytes = static_cast<std::size_t>(callbackChannels) * sizeof(float);
    const auto frames = byteCount / frameBytes;
    auto* samples = reinterpret_cast<float*>(stream);
    // Pads and the sequencer, split at each note repeat so it lands on its frame.
    const auto renderSegment = [&](float* out, std::size_t count) {
        if (count == 0) {
            return;
        }
        if (chaining) {
            renderChain(output->padVoices_, output->clock_, output->chain_, output->chainPatterns_, chainEntry,
                        out, count, views, output->clip_);
        } else if (renderSequenced(output->padVoices_, output->clock_, output->patterns_[patternSlot], out, count,
                                   views, output->clip_, &output->liveUntil_,
                                   queuedSlot >= 0 ? &output->patterns_[queuedSlot] : nullptr)) {
            patternSlot = queuedSlot;
            queuedSlot = -1;
            output->activePattern_.store(patternSlot, std::memory_order_release);
            output->queuedPattern_.store(-1, std::memory_order_release);
        }
    };
    if (!chaining && output->playback_ == Request::Tone) {
        output->tone_.render(samples, frames);
    } else if (!chaining && output->playback_ == Request::Wav) {
        output->clip_.render(samples, frames, output->clipCursor_);
    } else {
        std::size_t done = 0;
        // Bounded: at most a few repeats per pad and block (1/32 at 300 BPM is 300 frames).
        for (std::size_t guard = 0; output->roll_.any() && guard < 4 * performPadCount; ++guard) {
            const auto now = onClock ? output->clock_.frame() : output->callbackFrame_ + done;
            const auto& current = chaining ? output->chainPatterns_[output->chain_.slots[chainEntry]]
                                           : output->patterns_[patternSlot];
            auto earliest = NoteRepeat::none;
            for (auto mask = output->roll_.mask(); mask != 0; mask &= mask - 1) {
                const auto pad = static_cast<std::size_t>(std::countr_zero(mask));
                const auto next = onClock ? output->roll_.nextOnClock(pad, output->clock_, division, current.swing)
                                          : output->roll_.nextFree(pad, division, current.bpm,
                                                                   static_cast<std::uint32_t>(output->obtained_.freq));
                earliest = std::min(earliest, next);
            }
            if (earliest == NoteRepeat::none || earliest >= now + (frames - done)) {
                break;
            }
            const auto offset = static_cast<std::size_t>(earliest > now ? earliest - now : 0);
            renderSegment(samples + done * 2, offset);
            done += offset;
            const auto& playing = output->patterns_[patternSlot];
            for (auto mask = output->roll_.mask(); mask != 0; mask &= mask - 1) {
                const auto pad = static_cast<std::size_t>(std::countr_zero(mask));
                const auto next = onClock ? output->roll_.nextOnClock(pad, output->clock_, division, current.swing)
                                          : output->roll_.nextFree(pad, division, current.bpm,
                                                                   static_cast<std::uint32_t>(output->obtained_.freq));
                if (next != earliest) {
                    continue;
                }
                output->padVoices_.trigger(pad, output->roll_.id(pad), views, false, defaultVelocity);
                output->roll_.played(pad, earliest);
                const auto time = output->clock_.position(playing);
                const auto identity = output->patternIdentities_[patternSlot];
                if (keepHistory && !output->history_.push({static_cast<std::uint8_t>(pad), defaultVelocity, time,
                                                           identity, output->callbackFrame_ + done})) {
                    output->droppedHistory_.fetch_add(1, std::memory_order_relaxed);
                }
                if (recording) {
                    if (!output->recorded_.push({static_cast<std::uint8_t>(pad), time, identity})) {
                        output->droppedRecords_.fetch_add(1, std::memory_order_relaxed);
                    }
                    output->liveUntil_[pad] = output->clock_.frame() + output->clock_.frameOfTicks(stepTicks / 2);
                }
            }
        }
        renderSegment(samples + done * 2, frames - done);
    }
    // Every source goes through the master chain; its defaults leave samples unchanged.
    // Synced delay times and stutters follow the tempo that is playing (FX-05).
    output->masterFx_.setTempo(chaining ? output->chainPatterns_[output->chain_.slots[chainEntry]].bpm
                                        : output->patterns_[patternSlot].bpm);
    output->masterFx_.setBeatPhase(sinceBeat);
    output->masterFx_.setMomentary(output->djfxHeld_.load(std::memory_order_relaxed));
    output->masterFx_.process(samples, samples + 1, frames, callbackChannels);
    // Meter: read-only pass over the finished block (bounded, no allocation).
    MeterBlock meter;
    for (std::size_t i = 0; i < frames; ++i) {
        meter.peakLeft = std::max(meter.peakLeft, std::fabs(samples[i * 2]));
        meter.peakRight = std::max(meter.peakRight, std::fabs(samples[i * 2 + 1]));
    }
    meter.kSumSquares = output->meterWeighting_.sumSquares(samples, samples + 1, frames, callbackChannels);
    meter.frames = static_cast<std::uint32_t>(frames);
    meter.limiterEnvelope = output->masterFx_.takeLowestEnvelope();
    output->padVoices_.takePadPeaks(meter.padPeaks);
    if (!output->meterBlocks_.push(meter)) {
        output->droppedMeterBlocks_.fetch_add(1, std::memory_order_relaxed);
    }
    // Resample capture (RS-01): bounded copy, or stop on overflow.
    if (output->capturing_.load(std::memory_order_acquire)) {
        const auto write = output->captureWrite_.load(std::memory_order_relaxed);
        const auto read = output->captureRead_.load(std::memory_order_acquire);
        const auto floats = frames * 2;
        if (captureCapacity - (write - read) < floats) {
            output->captureOverflow_.store(true, std::memory_order_release);
            output->capturing_.store(false, std::memory_order_release);
        } else {
            for (std::size_t i = 0; i < floats; ++i) {
                output->captureRing_[(write + i) & (captureCapacity - 1)] = samples[i];
            }
            output->captureWrite_.store(write + floats, std::memory_order_release);
        }
    }
    // Skip-back ring (ADR-036): bounded copy unless main asked to read it.
    if (output->skipFrames_ != 0) {
        const auto token = output->skipFreeze_.load(std::memory_order_acquire);
        if (token != 0) {
            output->skipFrozen_.store(token, std::memory_order_release);
        } else {
            auto at = output->skipWrite_;
            for (std::size_t i = 0; i < frames; ++i) {
                output->skipRing_[at * 2] = samples[i * 2];
                output->skipRing_[at * 2 + 1] = samples[i * 2 + 1];
                at = at + 1 == output->skipFrames_ ? 0 : at + 1;
            }
            output->skipWrite_ = at;
            output->skipFilled_ = std::min(output->skipFilled_ + frames, output->skipFrames_);
        }
    }
    output->playing_.store(output->clock_.playing(), std::memory_order_relaxed);
    const auto& current = chaining ? output->chainPatterns_[output->chain_.slots[chainEntry]]
                                   : output->patterns_[patternSlot];
    output->playStep_.store(output->clock_.step(current), std::memory_order_relaxed);
    if (chainPosition != chainIdle) {
        output->chainPosition_.store(chaining ? static_cast<int>(chainEntry) : chainIdle, std::memory_order_release);
    }
    output->callbackFrame_ += frames;
    const auto renderedBytes = frames * frameBytes;
    if (renderedBytes < byteCount) {
        std::memset(stream + renderedBytes, 0, byteCount - renderedBytes);
    }
    if (output->obtained_.freq > 0) {
        const auto deadline = output->counterHz_ * frames / static_cast<std::uint64_t>(output->obtained_.freq);
        const auto interval = output->lastCallbackStart_ != 0 ? callbackStart - output->lastCallbackStart_ : 0;
        output->callbackLoad_.record(SDL_GetPerformanceCounter() - callbackStart, deadline, interval);
    }
    output->lastCallbackStart_ = callbackStart;
}

} // namespace pocket_lofi::audio
