#pragma once

#include <cstdint>
#include <optional>

namespace pocket_lofi {
// Upper bound for region arithmetic. Products of two bounded values fit in 64 bits.
inline constexpr std::uint64_t maxRegionFrames = std::uint64_t{1} << 24;

// Half-open region [start, end) measured in frames of an immutable source asset.
struct SampleRegion {
    std::uint32_t start = 0;
    std::uint32_t end = 0;
    friend constexpr bool operator==(SampleRegion, SampleRegion) = default;
};

[[nodiscard]] constexpr SampleRegion fullRegion(std::uint32_t frames) noexcept { return {0, frames}; }

[[nodiscard]] constexpr bool validRegion(SampleRegion region, std::uint64_t frames) noexcept {
    return frames <= maxRegionFrames && region.start < region.end && region.end <= frames;
}

[[nodiscard]] constexpr bool isFullRegion(SampleRegion region, std::uint64_t frames) noexcept {
    return frames > 0 && region.start == 0 && region.end == frames;
}

// Maps a source region onto a buffer converted to another rate. The start is
// rounded down and the end up, so the result never becomes empty and never
// exceeds the target buffer.
[[nodiscard]] constexpr std::optional<SampleRegion> mapRegion(
    SampleRegion region, std::uint64_t sourceFrames, std::uint64_t targetFrames) noexcept {
    if (!validRegion(region, sourceFrames) || targetFrames == 0 || targetFrames > maxRegionFrames) {
        return std::nullopt;
    }
    const auto start = region.start * targetFrames / sourceFrames;
    auto end = (region.end * targetFrames + sourceFrames - 1) / sourceFrames;
    if (end <= start) {
        end = start + 1;
    }
    if (end > targetFrames) {
        end = targetFrames;
    }
    return SampleRegion{static_cast<std::uint32_t>(start), static_cast<std::uint32_t>(end)};
}

static_assert(mapRegion({0, 4}, 4, 8) == SampleRegion{0, 8});
static_assert(mapRegion({1, 2}, 3, 1) == SampleRegion{0, 1});
static_assert(!mapRegion({2, 2}, 4, 8) && !mapRegion({0, 5}, 4, 8) && !mapRegion({0, 1}, 1, 0));
}
