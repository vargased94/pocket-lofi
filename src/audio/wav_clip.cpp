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
        samples_.swap(converted);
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
    std::fill(columns.begin(), columns.end(), WaveformColumn{});
    const auto frameCount = frames();
    if (frameCount == 0) {
        return;
    }
    for (std::size_t i = 0; i < columns.size(); ++i) {
        const auto start = i * frameCount / columns.size();
        const auto end = std::max(start + 1, (i + 1) * frameCount / columns.size());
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

std::size_t kitBytes(const KitAssets& kit) noexcept {
    std::size_t bytes = 0;
    for (const auto& asset : kit) {
        if (asset) {
            bytes += asset->wav.size() + asset->clip.bytes();
        }
    }
    return bytes;
}

void PadVoices::retireChanged(const Clips& oldClips, const Clips& newClips) noexcept {
    for (std::size_t pad = 0; pad < count; ++pad) {
        if (oldClips[pad] != newClips[pad]) {
            voices_[pad] = {};
        }
    }
}

void PadVoices::render(float* output, std::size_t frames, std::uint64_t triggers,
                       const Clips& clips, const WavClip& fallback) noexcept {
    std::fill_n(output, frames * 2, 0.0F);
    for (std::size_t pad = 0; pad < count; ++pad) {
        auto& voice = voices_[pad];
        if ((triggers & (std::uint64_t{1} << pad)) != 0) {
            voice = {0, true};
        }
        if (!voice.active) {
            continue;
        }
        const auto& clip = clips[pad] != nullptr ? *clips[pad] : fallback;
        const auto available = std::min(frames, clip.frames() - voice.cursor);
        for (std::size_t frame = 0; frame < available; ++frame) {
            output[frame * 2] += clip.samples_[voice.cursor * 2] * 0.5F;
            output[frame * 2 + 1] += clip.samples_[voice.cursor * 2 + 1] * 0.5F;
            ++voice.cursor;
        }
        voice.active = voice.cursor < clip.frames();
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
