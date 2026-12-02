#include "wav_clip.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <filesystem>
#include <fstream>
#include <memory>
#include <numbers>

namespace pocket_lofi::audio {
namespace {
constexpr std::size_t maxWavBytes = maxWavFileBytes;
constexpr std::size_t maxConvertedBytes = maxConvertedClipBytes;
// Transient in-place work buffer of SDL_ConvertAudio (see loadPcm16).
constexpr std::size_t maxConversionBytes = 48U * 1024U * 1024U;
constexpr int minSampleRate = 8'000;
constexpr int maxSampleRate = 192'000;
constexpr std::uint64_t maxDurationSeconds = maxWavSeconds;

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

std::uint16_t readU16(const Uint8* bytes) noexcept {
    return static_cast<std::uint16_t>(bytes[0]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(bytes[1]) << 8);
}

std::uint32_t readU32(const Uint8* bytes) noexcept {
    return static_cast<std::uint32_t>(bytes[0]) |
           (static_cast<std::uint32_t>(bytes[1]) << 8) |
           (static_cast<std::uint32_t>(bytes[2]) << 16) |
           (static_cast<std::uint32_t>(bytes[3]) << 24);
}

// Bits per sample of a complete RIFF/WAVE with integer PCM (format 1, or
// WAVE_FORMAT_EXTENSIBLE with the PCM subformat) of 16 or 24 bits, or 0.
int completePcmRiffBits(std::span<const Uint8> bytes) noexcept {
    if (bytes.size() < 12 || std::memcmp(bytes.data(), "RIFF", 4) != 0 ||
        std::memcmp(bytes.data() + 8, "WAVE", 4) != 0 ||
        readU32(bytes.data() + 4) != bytes.size() - 8) {
        return 0;
    }

    int bits = 0;
    bool hasData = false;
    std::size_t offset = 12;
    while (offset < bytes.size()) {
        if (bytes.size() - offset < 8) {
            return 0;
        }
        const auto* chunk = bytes.data() + offset;
        const auto chunkBytes = static_cast<std::size_t>(readU32(chunk + 4));
        offset += 8;
        if (chunkBytes > bytes.size() - offset) {
            return 0;
        }
        if (std::memcmp(chunk, "fmt ", 4) == 0) {
            if (chunkBytes < 16 || bits != 0) {
                return 0;
            }
            const auto tag = readU16(bytes.data() + offset);
            const auto sampleBits = readU16(bytes.data() + offset + 14);
            // Extensible: cbSize 22, then valid bits, channel mask and the subformat
            // GUID, whose first two bytes are the PCM tag.
            const bool extensiblePcm = tag == 0xFFFEU && chunkBytes >= 40 &&
                                       readU16(bytes.data() + offset + 24) == 1 &&
                                       readU16(bytes.data() + offset + 18) == sampleBits;
            if ((tag != 1 && !extensiblePcm) || (sampleBits != 16 && sampleBits != 24)) {
                return 0;
            }
            bits = sampleBits;
        } else if (std::memcmp(chunk, "data", 4) == 0) {
            hasData = true;
        }
        const auto paddedBytes = chunkBytes + (chunkBytes & 1U);
        if (paddedBytes > bytes.size() - offset) {
            return 0;
        }
        offset += paddedBytes;
    }
    return offset == bytes.size() && hasData ? bits : 0;
}
}

bool WavClip::loadPcm16(std::span<const Uint8> wavBytes, int outputRate) noexcept {
    if (wavBytes.size() < 44 || wavBytes.size() > maxWavBytes ||
        wavBytes.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()) ||
        outputRate < minSampleRate || outputRate > maxSampleRate) {
        return false;
    }
    // PCM16 or PCM24 (ADR-036). SDL widens 24-bit samples to signed 32-bit.
    const int fileBits = completePcmRiffBits(wavBytes);
    if (fileBits == 0) {
        return false;
    }

    SDL_RWops* source = SDL_RWFromConstMem(wavBytes.data(), static_cast<int>(wavBytes.size()));
    if (source == nullptr) {
        return false;
    }

    SDL_AudioSpec input{};
    Uint8* loadedData = nullptr;
    Uint32 loadedBytes = 0;
    if (SDL_LoadWAV_RW(source, 1, &input, &loadedData, &loadedBytes) == nullptr) {
        return false;
    }
    const std::unique_ptr<Uint8, decltype(&SDL_FreeWAV)> loaded{loadedData, &SDL_FreeWAV};

    const auto expectedFormat = fileBits == 16 ? AUDIO_S16LSB : AUDIO_S32LSB;
    const auto loadedSampleBytes = fileBits == 16 ? sizeof(std::int16_t) : sizeof(std::int32_t);
    if (loadedData == nullptr || loadedBytes == 0 || input.format != expectedFormat ||
        input.freq < minSampleRate || input.freq > maxSampleRate ||
        (input.channels != 1 && input.channels != 2)) {
        return false;
    }
    const auto bytesPerFrame = static_cast<std::uint32_t>(input.channels * loadedSampleBytes);
    if (loadedBytes % bytesPerFrame != 0) {
        return false;
    }
    const auto sourceFrames = loadedBytes / bytesPerFrame;
    // The file limit applies to the samples as stored (2 or 3 bytes each).
    const auto fileSampleBytes = static_cast<std::uint64_t>(fileBits / 8);
    if (sourceFrames == 0 || sourceFrames > static_cast<std::uint64_t>(input.freq) * maxDurationSeconds ||
        static_cast<std::uint64_t>(sourceFrames) * input.channels * fileSampleBytes > maxWavBytes) {
        return false;
    }

    // The clip is float32 stereo at the output rate: reject early what cannot fit
    // (a few frames of slack for the resampler; the exact size is checked below).
    const auto expectedFrames = static_cast<std::uint64_t>(sourceFrames) * static_cast<std::uint64_t>(outputRate) /
                                static_cast<std::uint64_t>(input.freq);
    if (expectedFrames > maxConvertedBytes / (sizeof(float) * 2) + 64) {
        return false;
    }

    // SDL converts in place, so the work buffer is len_mult times the input: up
    // to 8x the file when resampling, about 40 MiB for 30 s of 44.1 kHz stereo.
    // It lives on this (worker) thread only; above 96 kHz it binds (about 16 s).
    SDL_AudioCVT converter{};
    if (SDL_BuildAudioCVT(&converter, input.format, input.channels, input.freq,
                          AUDIO_F32SYS, 2, outputRate) < 0 || converter.len_mult <= 0) {
        return false;
    }
    const auto inputBytes = static_cast<std::size_t>(loadedBytes);
    const auto multiplier = static_cast<std::size_t>(converter.len_mult);
    if (inputBytes > maxConversionBytes / multiplier) {
        return false;
    }
    const auto capacityBytes = inputBytes * multiplier;
    const auto capacityFloats = (capacityBytes + sizeof(float) - 1) / sizeof(float);

    try {
        std::vector<float> work(capacityFloats);
        std::memcpy(work.data(), loadedData, inputBytes);
        converter.buf = reinterpret_cast<Uint8*>(work.data());
        converter.len = static_cast<int>(loadedBytes);
        if (SDL_ConvertAudio(&converter) != 0 || converter.len_cvt <= 0 ||
            static_cast<std::size_t>(converter.len_cvt) > capacityBytes ||
            static_cast<std::size_t>(converter.len_cvt) > maxConvertedBytes ||
            converter.len_cvt % static_cast<int>(sizeof(float) * 2) != 0) {
            return false;
        }
        const auto floats = static_cast<std::size_t>(converter.len_cvt) / sizeof(float);
        if (floats / 2 > maxRegionFrames) {
            return false;
        }
        for (std::size_t index = 0; index < floats; ++index) {
            if (!std::isfinite(work[index]) || std::abs(work[index]) > 1.0001F) {
                return false;
            }
        }
        // Copy the clip out: the kit keeps (and counts) only the clip, never the
        // conversion slack, which is freed when work goes out of scope.
        std::vector<float> converted(work.begin(), work.begin() + static_cast<std::ptrdiff_t>(floats));
        samples_.swap(converted);
        sourceFrames_ = sourceFrames;
        sourceRate_ = static_cast<std::uint32_t>(input.freq);
        return !samples_.empty();
    } catch (...) {
        return false;
    }
}

std::vector<Uint8> readWavFile(const char* path) noexcept {
    if (path == nullptr || *path == '\0') {
        return {};
    }
    try {
        const std::filesystem::path file{path};
        if (!std::filesystem::is_regular_file(file)) {
            return {};
        }
        const auto size = std::filesystem::file_size(file);
        if (size < 44 || size > maxWavBytes) {
            return {};
        }
        std::ifstream input{file, std::ios::binary};
        std::vector<Uint8> bytes(static_cast<std::size_t>(size));
        if (!input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size)) ||
            input.peek() != std::char_traits<char>::eof() || input.bad()) {
            return {};
        }
        return bytes;
    } catch (...) {
        return {};
    }
}


bool WavClip::loadPcm16File(const char* path, int outputRate) noexcept {
    return loadPcm16(readWavFile(path), outputRate);
}

void WavClip::render(float* interleaved, std::size_t frameCount,
                     std::size_t& cursor) const noexcept {
    if (interleaved == nullptr) {
        return;
    }
    const auto availableFrames = frames();
    for (std::size_t frame = 0; frame < frameCount; ++frame) {
        float left = 0.0F;
        float right = 0.0F;
        if (cursor < availableFrames) {
            left = samples_[cursor * 2];
            right = samples_[cursor * 2 + 1];
            ++cursor;
        }
        interleaved[frame * 2] = left;
        interleaved[frame * 2 + 1] = right;
    }
}

void WavClip::summarize(std::span<WaveformColumn> columns) const noexcept {
    summarize(columns, fullRegion(static_cast<std::uint32_t>(frames())));
}

void WavClip::summarize(std::span<WaveformColumn> columns, SampleRegion region) const noexcept {
    std::fill(columns.begin(), columns.end(), WaveformColumn{});
    if (!validRegion(region, frames())) {
        return;
    }
    const std::size_t first = region.start;
    const std::size_t frameCount = region.end - region.start;
    for (std::size_t i = 0; i < columns.size(); ++i) {
        const auto start = first + i * frameCount / columns.size();
        const auto end = std::max(start + 1, first + (i + 1) * frameCount / columns.size());
        for (auto frame = start; frame < end; ++frame) {
            auto& column = columns[i];
            column.minimum = std::min({column.minimum, samples_[frame * 2], samples_[frame * 2 + 1]});
            column.maximum = std::max({column.maximum, samples_[frame * 2], samples_[frame * 2 + 1]});
        }
    }
}

std::shared_ptr<const PerformAsset> preparePerformAsset(const char* path, int outputRate, std::string_view name) {
    auto asset = std::make_shared<PerformAsset>();
    asset->wav = readWavFile(path);
    if (!asset->clip.loadPcm16(asset->wav, outputRate)) {
        return {};
    }
    asset->clip.summarize(asset->waveform);
    asset->name = name.empty() ? std::filesystem::path{path}.filename().string() : std::string{name};
    if (asset->name.size() > 96) {
        asset->name.resize(96);
    }
    return asset;
}

bool KitPad::wholeClip() const noexcept {
    return asset && !regionWaveform && isFullRegion(region, asset->clip.sourceFrames());
}

std::size_t kitBytes(const KitAssets& kit) noexcept {
    std::size_t bytes = 0;
    for (std::size_t pad = 0; pad < kit.size(); ++pad) {
        const auto* asset = kit[pad].asset.get();
        if (asset == nullptr) {
            continue;
        }
        bool counted = false;
        for (std::size_t previous = 0; previous < pad && !counted; ++previous) {
            counted = kit[previous].asset.get() == asset;
        }
        if (!counted) {
            bytes += asset->wav.size() + asset->clip.bytes();
        }
    }
    return bytes;
}

KitPad wholePad(std::shared_ptr<const PerformAsset> asset) noexcept {
    KitPad pad;
    if (asset) {
        pad.region = fullRegion(asset->clip.sourceFrames());
        pad.asset = std::move(asset);
    }
    return pad;
}

std::optional<KitPad> regionPad(std::shared_ptr<const PerformAsset> asset, SampleRegion region) {
    if (!asset || !validRegion(region, asset->clip.sourceFrames())) {
        return std::nullopt;
    }
    if (isFullRegion(region, asset->clip.sourceFrames())) {
        return wholePad(std::move(asset));
    }
    const auto output = mapRegion(region, asset->clip.sourceFrames(), asset->clip.frames());
    if (!output) {
        return std::nullopt;
    }
    auto waveform = std::make_shared<PerformWaveform>();
    asset->clip.summarize(*waveform, *output);
    KitPad pad;
    pad.asset = std::move(asset);
    pad.region = region;
    pad.regionWaveform = std::move(waveform);
    return pad;
}

bool buildViews(const KitAssets& kit, PadVoices::Views& views) noexcept {
    PadVoices::Views built{};
    for (std::size_t pad = 0; pad < kit.size(); ++pad) {
        if (!kit[pad]) {
            continue;
        }
        const auto& clip = kit[pad].asset->clip;
        const auto output = mapRegion(kit[pad].region, clip.sourceFrames(), clip.frames());
        if (!output) {
            return false;
        }
        if (!validPadPitch(kit[pad].pitch) || kit[pad].choke > maxChokeGroup) {
            return false;
        }
        if (kit[pad].profile >= SoundProfile::Count) {
            return false;
        }
        built[pad] = {&clip, output->start, output->end, pitchStep(kit[pad].pitch), kit[pad].reverse,
                      kit[pad].loop, kit[pad].gate, kit[pad].choke, kit[pad].profile};
    }
    views = built;
    return true;
}

void PadVoices::retireChanged(const Views& oldViews, const Views& newViews) noexcept {
    for (std::size_t pad = 0; pad < count; ++pad) {
        if (oldViews[pad] != newViews[pad]) {
            voices_[pad] = {};
        }
    }
    if (preview_.active && oldViews[preview_.pad].clip != newViews[preview_.pad].clip) {
        preview_ = {};
    }
}

void PadVoices::startPreview(std::size_t pad, std::size_t start, std::size_t end,
                             const Views& views, std::uint64_t step, bool reverse, bool loop,
                             SoundProfile profile) noexcept {
    preview_ = {};
    if (pad < count && views[pad].clip != nullptr && start < end && end <= views[pad].clip->frames() &&
        step >= pitchStep(minPadPitch) && step <= pitchStep(maxPadPitch) && profile < SoundProfile::Count) {
        preview_ = {pad, 0, start, end, step, reverse, loop, 0, true, profile, {}};
    }
}

void PadVoices::trigger(std::size_t pad, std::uint32_t id, const Views& views, bool toggleLoop,
                        std::uint8_t velocity) noexcept {
    if (pad >= count) {
        return;
    }
    const auto& view = views[pad];
    // Choke first: the other voices of the group fade before the new one starts.
    if (view.clip != nullptr && view.choke != 0) {
        for (std::size_t other = 0; other < count; ++other) {
            auto& voice = voices_[other];
            if (other != pad && voice.active && voice.fade == 0 && views[other].clip != nullptr &&
                views[other].choke == view.choke) {
                voice.fade = releaseFadeFrames;
            }
        }
    }
    // The key pad of the ducking starts its envelope on every hit that sounds.
    // Without pads on a bus nothing ducks, so no attack is left pending for later.
    if (static_cast<int>(pad) == duckKey_ && busesInUse_ && view.clip != nullptr && view.start < view.end) {
        duckAttackLeft_ = duckAttackFrames_;
    }
    auto& voice = voices_[pad];
    if (toggleLoop && view.clip != nullptr && view.loop && !view.gate && voice.active && voice.fade == 0) {
        voice = {};
        return;
    }
    const auto end = view.clip != nullptr ? view.end : 0;
    const auto start = view.clip != nullptr ? view.start : 0;
    // A pad that was silent starts at its channel's current target, never mid-glide,
    // with a clean low-cut filter.
    if (!voice.active) {
        auto& channel = gains_[pad];
        channel.left.jump(channel.left.target());
        channel.right.jump(channel.right.target());
        channel.cutMix.jump(channel.cutMix.target());
        channel.cutG.jump(channel.cutG.target());
        channel.band = {};
        channel.low = {};
    }
    voice = {0, id, 0, view.clip == nullptr || start < end, static_cast<float>(velocity) / 100.0F};
}

void PadVoices::setMixer(const MixerSettings& settings, std::uint32_t rampFrames, int sampleRate) noexcept {
    profileCoefficients_ = soundProfileCoefficients(sampleRate);
    for (std::size_t pad = 0; pad < count; ++pad) {
        const auto target = channelGains(settings, pad);
        const auto frames = voices_[pad].active ? rampFrames : 0;
        auto& channel = gains_[pad];
        channel.left.setTarget(target.left, frames);
        channel.right.setTarget(target.right, frames);
        const int cut = settings.pads[pad].lowCut;
        if (cut > 0 && sampleRate > 0) {
            const double hz = std::min(static_cast<double>(cut), 0.45 * sampleRate);
            const auto g = static_cast<float>(std::tan(std::numbers::pi * hz / sampleRate));
            // From off the frequency starts where it should; while cutting it glides.
            channel.cutG.setTarget(g, channel.cutMix.current() == 0.0F ? 0 : frames);
        }
        channel.cutMix.setTarget(cut > 0 ? 1.0F : 0.0F, frames);
    }
    // Routing and buses (ADR-033). A bus that had no pads jumps to its settings; one
    // that was already sounding glides.
    std::array<bool, mixerBusCount> wasRouted{};
    for (std::size_t pad = 0; pad < count; ++pad) {
        if (padBus_[pad] != 0) {
            wasRouted[padBus_[pad] - 1U] = true;
        }
    }
    busesInUse_ = false;
    for (std::size_t pad = 0; pad < count; ++pad) {
        padBus_[pad] = static_cast<std::uint8_t>(std::clamp(settings.pads[pad].bus, 0, 3));
        busesInUse_ = busesInUse_ || padBus_[pad] != 0;
    }
    for (std::size_t b = 0; b < busStates_.size(); ++b) {
        const auto& channel = settings.buses[b];
        auto& bus = busStates_[b];
        const auto frames = wasRouted[b] ? rampFrames : 0;
        const float gain = channel.mute ? 0.0F
                         : channel.volumeDb == 0 ? 1.0F
                                                 : static_cast<float>(std::pow(10.0, channel.volumeDb / 20.0));
        bus.gain.setTarget(gain, frames);
        if (channel.filter < maxBusFilter && sampleRate > 0) {
            const double hz = std::min(fxCutoffHz(channel.filter), 0.45 * sampleRate);
            bus.g.setTarget(static_cast<float>(std::tan(std::numbers::pi * hz / sampleRate)),
                            bus.filterMix.current() == 0.0F ? 0 : frames);
        }
        bus.filterMix.setTarget(channel.filter < maxBusFilter ? 1.0F : 0.0F, frames);
        if (channel.drive > 0) {
            bus.driveGain = 1.0F + 4.0F * static_cast<float>(channel.drive) / maxBusDrive;
        }
        bus.driveMix.setTarget(channel.drive > 0 ? 1.0F : 0.0F, frames);
        duckDepth_[b] = static_cast<float>(channel.duck) / static_cast<float>(maxBusDuck);
    }
    duckKey_ = settings.duckKey;
    if (sampleRate > 0) {
        duckAttackFrames_ = std::max<std::uint32_t>(1, static_cast<std::uint32_t>(sampleRate) / 500);
        const auto release = std::max<std::uint64_t>(1, static_cast<std::uint64_t>(sampleRate) *
                                                             static_cast<std::uint64_t>(settings.duckRelease) / 1000);
        duckReleaseStep_ = 1.0F / static_cast<float>(release);
    }
}

void PadVoices::release(std::size_t pad, std::uint32_t id, const Views& views) noexcept {
    if (pad >= count || views[pad].clip == nullptr || !views[pad].gate) {
        return;
    }
    auto& voice = voices_[pad];
    if (voice.active && voice.trigger == id && voice.fade == 0) {
        voice.fade = releaseFadeFrames;
    }
}

bool renderSequenced(PadVoices& voices, SequencerClock& clock, const Pattern& pattern, float* output,
                     std::size_t frames, const PadVoices::Views& views, const WavClip& fallback,
                     const std::array<std::uint64_t, performPadCount>* liveUntil, const Pattern* next) noexcept {
    std::size_t done = 0;
    const auto blockStart = clock.frame();
    const auto emit = [&](std::uint32_t offset, const SequenceEvent& event, std::uint64_t first) {
        const auto at = static_cast<std::size_t>(first - blockStart) + offset;
        if (liveUntil != nullptr && blockStart + at < (*liveUntil)[event.pad]) {
            return;
        }
        if (at > done) {
            voices.render(output + done * 2, at - done, 0, views, fallback);
            done = at;
        }
        voices.trigger(event.pad, 0, views, false, event.velocity);
    };
    bool switched = false;
    std::size_t split = frames;
    if (next != nullptr && clock.playing()) {
        const auto boundary = clock.nextBarFrame();
        // <=: a bar line on the end of this block switches after it, since the next
        // block would already see the following bar line.
        if (boundary <= blockStart + frames) {
            split = static_cast<std::size_t>(boundary - blockStart);
            switched = true;
        }
    }
    clock.advance(static_cast<std::uint32_t>(split), pattern, [&](std::uint32_t offset, const SequenceEvent& event) {
        emit(offset, event, blockStart);
    });
    if (switched) {
        clock.switchTo(*next);
        const auto restart = clock.frame();
        clock.advance(static_cast<std::uint32_t>(frames - split), *next,
                      [&](std::uint32_t offset, const SequenceEvent& event) { emit(offset, event, restart); });
    }
    if (done < frames) {
        voices.render(output + done * 2, frames - done, 0, views, fallback);
    }
    return switched;
}

void renderChain(PadVoices& voices, SequencerClock& clock, const PatternChain& chain,
                 std::span<const Pattern> patterns, std::size_t& entry, float* output,
                 std::size_t frames, const PadVoices::Views& views, const WavClip& fallback) noexcept {
    if (!clock.playing() || chain.count == 0) {
        voices.render(output, frames, 0, views, fallback);
        return;
    }
    // Every entry lasts at least one 4/4 bar. Each iteration consumes frames
    // from this block, and a boundary at its end belongs to the next entry.
    while (frames != 0) {
        const auto& pattern = patterns[chain.slots[entry]];
        const auto boundary = clock.frameOf(static_cast<std::uint64_t>(pattern.lengthTicks()) * timeScale);
        const auto remaining = boundary - clock.frame();
        const auto segment = static_cast<std::size_t>(std::min<std::uint64_t>(frames, remaining));
        renderSequenced(voices, clock, pattern, output, segment, views, fallback);
        output += segment * 2;
        frames -= segment;
        if (segment == remaining) {
            entry = (entry + 1) % chain.count;
            clock.advanceChain(pattern, patterns[chain.slots[entry]]);
        }
    }
}

void PadVoices::panic() noexcept {
    for (auto& voice : voices_) {
        if (voice.active && voice.fade == 0) {
            voice.fade = releaseFadeFrames;
        }
    }
    if (preview_.active && preview_.fade == 0) {
        preview_.fade = releaseFadeFrames;
    }
}

namespace {
// Four-point Catmull-Rom (cubic Hermite) interpolation at t in [0, 1).
float hermite(float p0, float p1, float p2, float p3, float t) noexcept {
    const float c1 = 0.5F * (p2 - p0);
    const float c2 = p0 - 2.5F * p1 + 2.0F * p2 - 0.5F * p3;
    const float c3 = 0.5F * (p3 - p0) + 1.5F * (p1 - p2);
    return ((c3 * t + c2) * t + c1) * t + p1;
}
}

void PadVoices::render(float* output, std::size_t frames, std::uint64_t triggers,
                       const Views& views, const WavClip& fallback) noexcept {
    for (std::size_t pad = 0; pad < count; ++pad) {
        if ((triggers & (std::uint64_t{1} << pad)) != 0) {
            trigger(pad, 0, views);
        }
    }
    // Buses (ADR-033) use fixed scratch buffers, so routed blocks are rendered in
    // chunks of busBlockFrames; without routing the block is rendered at once.
    if (!busesInUse_ && !busesRinging()) {
        renderBlock(output, frames, views, fallback);
        return;
    }
    for (std::size_t done = 0; done < frames;) {
        const auto chunk = std::min(busBlockFrames, frames - done);
        renderBlock(output + done * 2, chunk, views, fallback);
        done += chunk;
    }
}

void PadVoices::renderBlock(float* output, std::size_t frames, const Views& views, const WavClip& fallback) noexcept {
    std::fill_n(output, frames * 2, 0.0F);
    const bool buses = busesInUse_ || busesRinging();
    if (buses) {
        for (auto& buffer : busBuffers_) {
            std::fill_n(buffer.data(), frames * 2, 0.0F);
        }
    }
    // Varispeed over a region in playback order k = 0..length-1. Reverse reads
    // end - 1 - k. Neighbours wrap around a loop and are clamped otherwise, so
    // interpolation never reads outside the region. Whole frames are copied exactly.
    // A non-zero fade scales each frame by fade / releaseFadeFrames, counts down
    // and ends the voice after its last faded frame.
    // channelGain, if given, is the pad's mixer gain pair; it advances one frame per rendered frame.
    // profile colours the voice (PR-01) right after interpolation; Clean leaves it untouched.
    const auto mix = [frames, coefficients = &profileCoefficients_](
                         float* destination, float* peak, const WavClip& clip, std::uint64_t& position, std::uint32_t& fade, std::size_t start,
                         std::size_t end, std::uint64_t step, bool reverse, bool loop, float level, Gain* channelGain,
                         SoundProfile profile, SoundProfileState& profileState) {
        const bool nearest = soundProfileParameters(profile).nearest;
        const auto stop = std::min(end, clip.frames());
        if (start >= stop) {
            return false;
        }
        const auto length = stop - start;
        const auto span = static_cast<std::uint64_t>(length) << pitchFractionBits;
        const float* samples = clip.samples_.data();
        const auto at = [samples, start, stop, reverse](std::size_t k, std::size_t channel) {
            return samples[(reverse ? stop - 1 - k : start + k) * 2 + channel];
        };
        const auto neighbour = [length, loop](std::size_t k, int offset) -> std::size_t {
            if (loop) {
                return (k + length + static_cast<std::size_t>(offset + 1) - 1) % length;
            }
            if (offset < 0) {
                return k > 0 ? k - 1 : 0;
            }
            const auto shifted = k + static_cast<std::size_t>(offset);
            return shifted < length ? shifted : length - 1;
        };
        constexpr float fractionScale = 1.0F / static_cast<float>(unityPitchStep);
        constexpr float fadeScale = 1.0F / static_cast<float>(releaseFadeFrames);
        for (std::size_t frame = 0; frame < frames; ++frame) {
            if (position >= span) {
                if (!loop) {
                    return false;
                }
                position %= span;
            }
            const bool fading = fade != 0;
            float gain = 0.5F * level;
            if (fading) {
                gain *= static_cast<float>(fade) * fadeScale;
                --fade;
            }
            const auto k = static_cast<std::size_t>(position >> pitchFractionBits);
            const auto fraction = static_cast<std::uint32_t>(position);
            // A unity channel gain multiplies by exactly 1, so default channels are bit-exact.
            const float channelGains[2] = {channelGain != nullptr ? channelGain->left.next() : 1.0F,
                                           channelGain != nullptr ? channelGain->right.next() : 1.0F};
            // Low cut (ADR-031): trapezoidal SVF high-pass, Q 0.707, faded in and out.
            const bool cutting = channelGain != nullptr &&
                                 (channelGain->cutMix.current() != 0.0F || !channelGain->cutMix.settled());
            float cutMix = 0.0F;
            float a1 = 0.0F;
            float a2 = 0.0F;
            float a3 = 0.0F;
            constexpr float damping = 1.41421356F; // 1 / Q
            if (cutting) {
                cutMix = channelGain->cutMix.next();
                const float g = channelGain->cutG.next();
                a1 = 1.0F / (1.0F + g * (g + damping));
                a2 = g * a1;
                a3 = g * a2;
            }
            std::array<float, 2> values{};
            for (std::size_t channel = 0; channel < 2; ++channel) {
                float value = at(k, channel);
                if (fraction != 0) {
                    value = nearest ? (fraction >= 0x80000000U ? at(neighbour(k, 1), channel) : value)
                                    : hermite(at(neighbour(k, -1), channel), value, at(neighbour(k, 1), channel),
                                              at(neighbour(k, 2), channel),
                                              static_cast<float>(fraction) * fractionScale);
                }
                values[channel] = value;
            }
            if (profile != SoundProfile::Clean) {
                applySoundProfile(profile, *coefficients, profileState, values[0], values[1]);
            }
            for (std::size_t channel = 0; channel < 2; ++channel) {
                float value = values[channel];
                if (cutting) {
                    auto& band = channelGain->band[channel];
                    auto& low = channelGain->low[channel];
                    const float v3 = value - low;
                    const float v1 = a1 * band + a2 * v3;
                    const float v2 = low + a2 * band + a3 * v3;
                    band = 2.0F * v1 - band;
                    low = 2.0F * v2 - low;
                    if (!std::isfinite(band) || !std::isfinite(low)) {
                        band = low = 0.0F;
                    }
                    const float high = value - damping * v1 - v2;
                    value = cutMix == 1.0F ? high : value + (high - value) * cutMix;
                }
                const float contribution = value * (gain * channelGains[channel]);
                destination[frame * 2 + channel] += contribution;
                if (peak != nullptr) {
                    *peak = std::max(*peak, std::fabs(contribution));
                }
            }
            position += step;
            if (fading && fade == 0) {
                return false;
            }
        }
        if (position >= span) {
            if (!loop) {
                return false;
            }
            position %= span;
        }
        return true;
    };
    for (std::size_t pad = 0; pad < count; ++pad) {
        auto& voice = voices_[pad];
        if (!voice.active) {
            continue;
        }
        const auto& view = views[pad];
        const auto& clip = view.clip != nullptr ? *view.clip : fallback;
        const auto start = view.clip != nullptr ? view.start : 0;
        const auto end = view.clip != nullptr ? view.end : fallback.frames();
        const auto step = view.clip != nullptr ? view.step : unityPitchStep;
        const bool reverse = view.clip != nullptr && view.reverse;
        const bool loop = view.clip != nullptr && view.loop;
        float* destination = buses && padBus_[pad] > 0 ? busBuffers_[padBus_[pad] - 1].data() : output;
        voice.active = mix(destination, &padPeaks_[pad], clip, voice.position, voice.fade, start, end, step, reverse, loop, voice.level,
                           &gains_[pad], view.clip != nullptr ? view.profile : SoundProfile::Clean, voice.profile);
        if (!voice.active) {
            voice = {};
        }
    }
    if (preview_.active) {
        const auto* clip = views[preview_.pad].clip;
        preview_.active = clip != nullptr && mix(output, nullptr, *clip, preview_.position, preview_.fade, preview_.start,
                                                 preview_.end, preview_.step, preview_.reverse, preview_.loop, 1.0F,
                                                 nullptr, preview_.profile, preview_.profileState);
        if (!preview_.active) {
            preview_ = {};
        }
    }
    if (buses) {
        processBuses(output, frames);
    }
    for (std::size_t sample = 0; sample < frames * 2; ++sample) {
        output[sample] = std::clamp(output[sample], -1.0F, 1.0F);
    }
}

bool PadVoices::busesRinging() const noexcept {
    for (const auto& bus : busStates_) {
        if (!bus.filterMix.settled() || !bus.driveMix.settled() || !bus.gain.settled()) {
            return true;
        }
    }
    return false;
}

// Each bus: low-pass (trapezoidal SVF, faded in and out), drive (soft clip, faded),
// gain (muted = 0), then summed into the output.
void PadVoices::processBuses(float* output, std::size_t frames) noexcept {
    constexpr float damping = 1.41421356F;
    // Ducking envelope for this chunk (frames <= busBlockFrames), shared by the buses.
    std::array<float, busBlockFrames> duck{};
    const bool ducking = duckAttackLeft_ != 0 || duckLevel_ != 0.0F;
    for (std::size_t frame = 0; ducking && frame < frames; ++frame) {
        if (duckAttackLeft_ != 0) {
            duckLevel_ += (1.0F - duckLevel_) / static_cast<float>(duckAttackLeft_);
            --duckAttackLeft_;
        } else {
            duckLevel_ = std::max(0.0F, duckLevel_ - duckReleaseStep_);
        }
        duck[frame] = duckLevel_;
    }
    for (std::size_t b = 0; b < busStates_.size(); ++b) {
        auto& bus = busStates_[b];
        const float* input = busBuffers_[b].data();
        const float depth = ducking ? duckDepth_[b] : 0.0F;
        for (std::size_t frame = 0; frame < frames; ++frame) {
            std::array<float, 2> x{input[frame * 2], input[frame * 2 + 1]};
            const float filterMix = bus.filterMix.next();
            const float g = bus.g.next();
            if (filterMix != 0.0F) {
                const float a1 = 1.0F / (1.0F + g * (g + damping));
                const float a2 = g * a1;
                const float a3 = g * a2;
                for (std::size_t c = 0; c < 2; ++c) {
                    const float v3 = x[c] - bus.low[c];
                    const float v1 = a1 * bus.band[c] + a2 * v3;
                    const float v2 = bus.low[c] + a2 * bus.band[c] + a3 * v3;
                    bus.band[c] = 2.0F * v1 - bus.band[c];
                    bus.low[c] = 2.0F * v2 - bus.low[c];
                    if (!std::isfinite(bus.band[c]) || !std::isfinite(bus.low[c])) {
                        bus.band[c] = bus.low[c] = 0.0F;
                    }
                    x[c] += (v2 - x[c]) * filterMix;
                }
            } else if (bus.filterMix.settled()) {
                bus.band = {};
                bus.low = {};
            }
            const float driveMix = bus.driveMix.next();
            if (driveMix != 0.0F) {
                for (auto& v : x) {
                    v += (softClip(bus.driveGain * v) / bus.driveGain - v) * driveMix;
                }
            }
            const float gain = bus.gain.next() * (1.0F - depth * duck[frame]);
            output[frame * 2] += x[0] * gain;
            output[frame * 2 + 1] += x[1] * gain;
        }
    }
}

std::vector<Uint8> makeSyntheticPcm16Wav() {
    constexpr std::uint32_t sampleRate = 22'050;
    constexpr std::uint16_t channels = 1;
    constexpr std::uint16_t bitsPerSample = 16;
    constexpr std::uint32_t frameCount = 5'513;
    constexpr std::uint32_t dataBytes = frameCount * channels * (bitsPerSample / 8);

    std::vector<Uint8> wav(44 + dataBytes, 0);
    std::memcpy(wav.data(), "RIFF", 4);
    writeU32(wav, 4, static_cast<std::uint32_t>(wav.size() - 8));
    std::memcpy(wav.data() + 8, "WAVEfmt ", 8);
    writeU32(wav, 16, 16);
    writeU16(wav, 20, 1);
    writeU16(wav, 22, channels);
    writeU32(wav, 24, sampleRate);
    writeU32(wav, 28, sampleRate * channels * (bitsPerSample / 8));
    writeU16(wav, 32, channels * (bitsPerSample / 8));
    writeU16(wav, 34, bitsPerSample);
    std::memcpy(wav.data() + 36, "data", 4);
    writeU32(wav, 40, dataBytes);

    constexpr double frequency = 330.0;
    constexpr double peak = 0.0625; // Approximately -24 dBFS.
    constexpr double twoPi = 2.0 * std::numbers::pi_v<double>;
    for (std::uint32_t frame = 0; frame < frameCount; ++frame) {
        const double phase = twoPi * frequency * static_cast<double>(frame) / sampleRate;
        const double position = static_cast<double>(frame) / static_cast<double>(frameCount - 1);
        const double envelope = std::sin(std::numbers::pi_v<double> * position);
        const auto pcm = static_cast<std::int16_t>(std::lround(peak * envelope * std::sin(phase) * 32767.0));
        writeU16(wav, 44 + static_cast<std::size_t>(frame) * 2,
                 static_cast<std::uint16_t>(pcm));
    }
    return wav;
}

} // namespace pocket_lofi::audio
