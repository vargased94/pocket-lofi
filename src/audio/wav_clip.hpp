#pragma once

#include "core/perform_bank.hpp"

#include <SDL.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace pocket_lofi::audio {

struct WaveformColumn {
    float minimum = 0;
    float maximum = 0;
};

class WavClip final {
public:
    [[nodiscard]] bool loadPcm16(std::span<const Uint8> wavBytes, int outputRate) noexcept;
    [[nodiscard]] bool loadPcm16File(const char* path, int outputRate) noexcept;
    void render(float* interleaved, std::size_t frames, std::size_t& cursor) const noexcept;

    // Called on the main thread using a prepared immutable clip.
    void summarize(std::span<WaveformColumn> columns) const noexcept;

    [[nodiscard]] std::size_t frames() const noexcept { return samples_.size() / 2; }
    [[nodiscard]] std::size_t bytes() const noexcept { return samples_.capacity() * sizeof(float); }
    [[nodiscard]] bool ready() const noexcept { return !samples_.empty(); }

private:
    friend class PadVoices;
    // Immutable after preparation while published to audio.
    std::vector<float> samples_;
};

class PadVoices final {
public:
    static constexpr std::size_t count = performPadCount;
    using Clips = std::array<const WavClip*, count>;
    void retireChanged(const Clips& oldClips, const Clips& newClips) noexcept;

    void render(float* output, std::size_t frames, std::uint64_t triggers,
                const Clips& clips, const WavClip& fallback) noexcept;

private:
    struct Voice {
        std::size_t cursor = 0;
        bool active = false;
    };
    std::array<Voice, count> voices_{};
};

inline constexpr int performWaveformColumns = 148;
using PerformWaveform = std::array<WaveformColumn, performWaveformColumns>;

struct PerformAsset {
    std::string name;
    std::vector<Uint8> wav;
    WavClip clip;
    PerformWaveform waveform{};
};

using KitAssets = std::array<std::shared_ptr<const PerformAsset>, performPadCount>;
inline constexpr std::size_t maxPerformKitBytes = 120U * 1024U * 1024U;
[[nodiscard]] std::size_t kitBytes(const KitAssets& kit) noexcept;
[[nodiscard]] std::shared_ptr<const PerformAsset> preparePerformAsset(
    const char* path, int outputRate, std::string_view name = {});

[[nodiscard]] std::vector<Uint8> readWavFile(const char* path) noexcept;
[[nodiscard]] std::vector<Uint8> makeSyntheticPcm16Wav();

} // namespace pocket_lofi::audio
