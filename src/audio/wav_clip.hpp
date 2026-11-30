#pragma once

#include <SDL.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace pocket_lofi::audio {

class WavClip final {
public:
    [[nodiscard]] bool loadPcm16(std::span<const Uint8> wavBytes, int outputRate) noexcept;
    void render(float* interleaved, std::size_t frames, std::size_t& cursor) const noexcept;

    [[nodiscard]] std::size_t frames() const noexcept { return samples_.size() / 2; }
    [[nodiscard]] bool ready() const noexcept { return !samples_.empty(); }

private:
    // Immutable after preparation and for the whole lifetime of the audio device.
    std::vector<float> samples_;
};

[[nodiscard]] std::vector<Uint8> makeSyntheticPcm16Wav();

} // namespace pocket_lofi::audio
