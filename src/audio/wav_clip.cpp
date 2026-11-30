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
constexpr std::size_t maxWavBytes = 1U * 1024U * 1024U;
constexpr std::size_t maxConvertedBytes = 8U * 1024U * 1024U;
constexpr int minSampleRate = 8'000;
constexpr int maxSampleRate = 192'000;
constexpr std::uint64_t maxDurationSeconds = 10;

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

bool hasCompletePcm16Riff(std::span<const Uint8> bytes) noexcept {
    if (bytes.size() < 12 || std::memcmp(bytes.data(), "RIFF", 4) != 0 ||
        std::memcmp(bytes.data() + 8, "WAVE", 4) != 0 ||
        readU32(bytes.data() + 4) != bytes.size() - 8) {
        return false;
    }

    bool hasFormat = false;
    bool hasData = false;
    std::size_t offset = 12;
    while (offset < bytes.size()) {
        if (bytes.size() - offset < 8) {
            return false;
        }
        const auto* chunk = bytes.data() + offset;
        const auto chunkBytes = static_cast<std::size_t>(readU32(chunk + 4));
        offset += 8;
        if (chunkBytes > bytes.size() - offset) {
            return false;
        }
        if (std::memcmp(chunk, "fmt ", 4) == 0) {
            if (chunkBytes < 16 || readU16(bytes.data() + offset) != 1 ||
                readU16(bytes.data() + offset + 14) != 16) {
                return false;
            }
            hasFormat = true;
        } else if (std::memcmp(chunk, "data", 4) == 0) {
            hasData = true;
        }
        const auto paddedBytes = chunkBytes + (chunkBytes & 1U);
        if (paddedBytes > bytes.size() - offset) {
            return false;
        }
        offset += paddedBytes;
    }
    return offset == bytes.size() && hasFormat && hasData;
}
}

bool WavClip::loadPcm16(std::span<const Uint8> wavBytes, int outputRate) noexcept {
    if (wavBytes.size() < 44 || wavBytes.size() > maxWavBytes ||
        wavBytes.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()) ||
        outputRate < minSampleRate || outputRate > maxSampleRate ||
        !hasCompletePcm16Riff(wavBytes)) {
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

    if (loadedData == nullptr || loadedBytes == 0 || loadedBytes > maxWavBytes ||
        input.format != AUDIO_S16LSB || input.freq < minSampleRate || input.freq > maxSampleRate ||
        (input.channels != 1 && input.channels != 2)) {
        return false;
    }
    const auto bytesPerFrame = static_cast<std::uint32_t>(input.channels) * sizeof(std::int16_t);
    if (loadedBytes % bytesPerFrame != 0) {
        return false;
    }
    const auto sourceFrames = loadedBytes / bytesPerFrame;
    if (sourceFrames == 0 || sourceFrames > static_cast<std::uint64_t>(input.freq) * maxDurationSeconds) {
        return false;
    }

    SDL_AudioCVT converter{};
    if (SDL_BuildAudioCVT(&converter, input.format, input.channels, input.freq,
                          AUDIO_F32SYS, 2, outputRate) < 0 || converter.len_mult <= 0) {
        return false;
    }
    const auto inputBytes = static_cast<std::size_t>(loadedBytes);
    const auto multiplier = static_cast<std::size_t>(converter.len_mult);
    if (inputBytes > maxConvertedBytes / multiplier) {
        return false;
    }
    const auto capacityBytes = inputBytes * multiplier;
    const auto capacityFloats = (capacityBytes + sizeof(float) - 1) / sizeof(float);

    try {
        std::vector<float> converted(capacityFloats);
        std::memcpy(converted.data(), loadedData, inputBytes);
        converter.buf = reinterpret_cast<Uint8*>(converted.data());
        converter.len = static_cast<int>(loadedBytes);
        if (SDL_ConvertAudio(&converter) != 0 || converter.len_cvt <= 0 ||
            static_cast<std::size_t>(converter.len_cvt) > capacityBytes ||
            converter.len_cvt % static_cast<int>(sizeof(float) * 2) != 0) {
            return false;
        }
        converted.resize(static_cast<std::size_t>(converter.len_cvt) / sizeof(float));
        for (float sample : converted) {
            if (!std::isfinite(sample) || std::abs(sample) > 1.0001F) {
                return false;
            }
        }
        if (converted.size() / 2 > maxRegionFrames) {
            return false;
        }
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
        built[pad] = {&clip, output->start, output->end, pitchStep(kit[pad].pitch), kit[pad].reverse,
                      kit[pad].loop, kit[pad].gate, kit[pad].choke};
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
                             const Views& views, std::uint64_t step, bool reverse, bool loop) noexcept {
    preview_ = {};
    if (pad < count && views[pad].clip != nullptr && start < end && end <= views[pad].clip->frames() &&
        step >= pitchStep(minPadPitch) && step <= pitchStep(maxPadPitch)) {
        preview_ = {pad, 0, start, end, step, reverse, loop, 0, true};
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
    auto& voice = voices_[pad];
    if (toggleLoop && view.clip != nullptr && view.loop && !view.gate && voice.active && voice.fade == 0) {
        voice = {};
        return;
    }
    const auto end = view.clip != nullptr ? view.end : 0;
    const auto start = view.clip != nullptr ? view.start : 0;
    voice = {0, id, 0, view.clip == nullptr || start < end, static_cast<float>(velocity) / 100.0F};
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
    std::fill_n(output, frames * 2, 0.0F);
    // Varispeed over a region in playback order k = 0..length-1. Reverse reads
    // end - 1 - k. Neighbours wrap around a loop and are clamped otherwise, so
    // interpolation never reads outside the region. Whole frames are copied exactly.
    // A non-zero fade scales each frame by fade / releaseFadeFrames, counts down
    // and ends the voice after its last faded frame.
    const auto mix = [output, frames](const WavClip& clip, std::uint64_t& position, std::uint32_t& fade,
                                      std::size_t start, std::size_t end, std::uint64_t step, bool reverse,
                                      bool loop, float level) {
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
            for (std::size_t channel = 0; channel < 2; ++channel) {
                float value = at(k, channel);
                if (fraction != 0) {
                    value = hermite(at(neighbour(k, -1), channel), value, at(neighbour(k, 1), channel),
                                    at(neighbour(k, 2), channel), static_cast<float>(fraction) * fractionScale);
                }
                output[frame * 2 + channel] += value * gain;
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
        voice.active = mix(clip, voice.position, voice.fade, start, end, step, reverse, loop, voice.level);
        if (!voice.active) {
            voice = {};
        }
    }
    if (preview_.active) {
        const auto* clip = views[preview_.pad].clip;
        preview_.active = clip != nullptr && mix(*clip, preview_.position, preview_.fade, preview_.start,
                                                 preview_.end, preview_.step, preview_.reverse, preview_.loop, 1.0F);
        if (!preview_.active) {
            preview_ = {};
        }
    }
    for (std::size_t sample = 0; sample < frames * 2; ++sample) {
        output[sample] = std::clamp(output[sample], -1.0F, 1.0F);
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
