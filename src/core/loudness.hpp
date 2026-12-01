#pragma once

#include "core/glibc_compat.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numbers>
#include <span>

// Level metering (ME-01, MIXER.md: "medidores peak/RMS fuera de ruta crítica").
// K-weighting and gating follow ITU-R BS.1770-4. Original implementation of the
// published filter definitions; no third-party code.
namespace pocket_lofi {

inline constexpr double silentLufs = -std::numeric_limits<double>::infinity();

// Loudness of a mean square (sum over channels, K-weighted).
[[nodiscard]] inline double lufsOf(double meanSquare) noexcept {
    return meanSquare > 0.0 ? -0.691 + 10.0 * std::log10(meanSquare) : silentLufs;
}

struct Biquad {
    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
};

// BS.1770 K-weighting at any rate: a high shelf (+4 dB above ~1.7 kHz) and the
// revised low-frequency B-curve high-pass (~38 Hz). At 48 kHz these give the
// coefficients printed in the recommendation.
struct KWeightingFilters {
    Biquad shelf;
    Biquad highPass;
};
[[nodiscard]] inline KWeightingFilters kWeightingFilters(double rate) noexcept {
    KWeightingFilters f;
    {
        constexpr double gainDb = 3.999843853973347;
        constexpr double f0 = 1681.974450955533;
        constexpr double q = 0.7071752369554196;
        const double k = std::tan(std::numbers::pi * f0 / rate);
        const double vh = std::pow(10.0, gainDb / 20.0);
        const double vb = std::pow(vh, 0.4996667741545416);
        const double a0 = 1.0 + k / q + k * k;
        f.shelf = {(vh + vb * k / q + k * k) / a0, 2.0 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0,
                   2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0};
    }
    {
        constexpr double f0 = 38.13547087602444;
        constexpr double q = 0.5003270373238773;
        const double k = std::tan(std::numbers::pi * f0 / rate);
        const double a0 = 1.0 + k / q + k * k;
        f.highPass = {1.0, -2.0, 1.0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0};
    }
    return f;
}

// Stereo K-weighting state. sumSquares() returns the K-weighted L^2 + R^2 of the
// frames given. No allocation; safe in the audio callback.
class KWeighting final {
public:
    void prepare(int rate) noexcept {
        filters_ = kWeightingFilters(static_cast<double>(rate));
        reset();
    }
    void reset() noexcept { state_ = {}; }
    [[nodiscard]] double sumSquares(const float* left, const float* right, std::size_t frames,
                                    std::size_t stride) noexcept {
        double sum = 0.0;
        for (std::size_t i = 0; i < frames; ++i) {
            const double l = run(1, run(0, left[i * stride]));
            const double r = run(3, run(2, right[i * stride]));
            sum += l * l + r * r;
        }
        // Keep the filter state finite and free of denormals.
        for (auto& s : state_) {
            if (!std::isfinite(s[0]) || !std::isfinite(s[1]) || std::fabs(s[0]) < 1e-30) {
                s = {};
            }
        }
        return std::isfinite(sum) ? sum : 0.0;
    }

private:
    // Transposed direct form II; stages 0/1 are left shelf/high-pass, 2/3 right.
    double run(std::size_t stage, double x) noexcept {
        const auto& c = stage % 2 == 0 ? filters_.shelf : filters_.highPass;
        auto& s = state_[stage];
        const double y = c.b0 * x + s[0];
        s[0] = c.b1 * x - c.a1 * y + s[1];
        s[1] = c.b2 * x - c.a2 * y;
        return y;
    }
    KWeightingFilters filters_ = kWeightingFilters(48'000.0);
    std::array<std::array<double, 2>, 4> state_{};
};

// One audio block as measured after the master chain.
struct MeterBlock {
    float peakLeft = 0.0F;
    float peakRight = 0.0F;
    double kSumSquares = 0.0;  // K-weighted L^2 + R^2 over the block
    std::uint32_t frames = 0;
    float limiterEnvelope = 1.0F; // lowest limiter gain in the block (1 = not limiting)
    std::array<float, 64> padPeaks{}; // per-pad peak before the buses and master (MT-02)
};

// Main-thread meter fed with audio blocks. Time comes from frame counts, so it
// is deterministic. Windows use 100 ms buckets: momentary = 4, short-term = 30.
class LevelMeter final {
public:
    static constexpr std::size_t buckets = 30;
    static constexpr double peakFallDbPerSecond = 20.0;
    static constexpr double holdSeconds = 2.0;
    static constexpr double limiterSeconds = 1.0;

    void configure(int rate) noexcept {
        rate_ = std::max(rate, 1);
        bucketFrames_ = static_cast<std::uint32_t>(std::max(rate_ / 10, 1));
        reset();
    }
    void reset() noexcept {
        sums_ = {};
        frames_ = {};
        peaks_ = {};
        current_ = 0;
        filled_ = 0;
        peak_ = {};
        padPeaks_ = {};
        sinceLimit_ = std::numeric_limits<std::uint64_t>::max();
    }
    void add(const MeterBlock& block) noexcept {
        if (block.frames == 0) {
            return;
        }
        const double seconds = static_cast<double>(block.frames) / rate_;
        const double fall = std::pow(10.0, -peakFallDbPerSecond * seconds / 20.0);
        const std::array<float, 2> incoming{std::isfinite(block.peakLeft) ? block.peakLeft : 0.0F,
                                            std::isfinite(block.peakRight) ? block.peakRight : 0.0F};
        for (std::size_t c = 0; c < 2; ++c) {
            peak_[c] = std::max(incoming[c], static_cast<float>(peak_[c] * fall));
        }
        for (std::size_t pad = 0; pad < padPeaks_.size(); ++pad) {
            const float value = std::isfinite(block.padPeaks[pad]) ? block.padPeaks[pad] : 0.0F;
            padPeaks_[pad] = std::max(value, static_cast<float>(padPeaks_[pad] * fall));
        }
        sums_[current_] += std::isfinite(block.kSumSquares) ? block.kSumSquares : 0.0;
        frames_[current_] += block.frames;
        peaks_[current_] = std::max({peaks_[current_], incoming[0], incoming[1]});
        sinceLimit_ = block.limiterEnvelope < 0.9999F ? 0
                      : sinceLimit_ == std::numeric_limits<std::uint64_t>::max() ? sinceLimit_
                                                                                   : sinceLimit_ + block.frames;
        if (frames_[current_] >= bucketFrames_) {
            current_ = (current_ + 1) % buckets;
            sums_[current_] = 0.0;
            frames_[current_] = 0;
            peaks_[current_] = 0.0F;
            filled_ = std::min(filled_ + 1, buckets);
        }
    }
    [[nodiscard]] double momentaryLufs() const noexcept { return window(4); }
    [[nodiscard]] double shortTermLufs() const noexcept { return window(buckets); }
    [[nodiscard]] float peak(std::size_t channel) const noexcept { return channel < 2 ? peak_[channel] : 0.0F; }
    [[nodiscard]] float padPeak(std::size_t pad) const noexcept { return pad < padPeaks_.size() ? padPeaks_[pad] : 0.0F; }
    [[nodiscard]] float peakHold() const noexcept {
        const auto count = static_cast<std::size_t>(holdSeconds * 10.0);
        float hold = 0.0F;
        for (std::size_t i = 0; i <= std::min(count, buckets - 1); ++i) {
            hold = std::max(hold, peaks_[(current_ + buckets - i) % buckets]);
        }
        return hold;
    }
    [[nodiscard]] bool limiting() const noexcept {
        return sinceLimit_ != std::numeric_limits<std::uint64_t>::max() &&
               static_cast<double>(sinceLimit_) < limiterSeconds * rate_;
    }

private:
    // Mean square over the last `count` complete buckets.
    [[nodiscard]] double window(std::size_t count) const noexcept {
        if (filled_ < count) {
            count = filled_;
        }
        double sum = 0.0;
        std::uint64_t frames = 0;
        for (std::size_t i = 1; i <= count; ++i) {
            const auto index = (current_ + buckets - i) % buckets;
            sum += sums_[index];
            frames += frames_[index];
        }
        return frames == 0 ? silentLufs : lufsOf(sum / static_cast<double>(frames));
    }

    int rate_ = 48'000;
    std::uint32_t bucketFrames_ = 4'800;
    std::array<double, buckets> sums_{};
    std::array<std::uint32_t, buckets> frames_{};
    std::array<float, buckets> peaks_{};
    std::size_t current_ = 0;
    std::size_t filled_ = 0;
    std::array<float, 2> peak_{};
    std::array<float, 64> padPeaks_{};
    std::uint64_t sinceLimit_ = std::numeric_limits<std::uint64_t>::max();
};

// Integrated loudness (BS.1770-4) from consecutive 100 ms buckets of K-weighted
// mean square: 400 ms blocks with 75 % overlap, absolute gate -70 LUFS and
// relative gate -10 LU.
[[nodiscard]] inline double integratedLufs(std::span<const double> bucketMeanSquares) noexcept {
    if (bucketMeanSquares.size() < 4) {
        return silentLufs;
    }
    const auto blocks = bucketMeanSquares.size() - 3;
    const auto block = [&](std::size_t i) {
        return (bucketMeanSquares[i] + bucketMeanSquares[i + 1] + bucketMeanSquares[i + 2] +
                bucketMeanSquares[i + 3]) / 4.0;
    };
    double sum = 0.0;
    std::size_t count = 0;
    for (std::size_t i = 0; i < blocks; ++i) {
        if (lufsOf(block(i)) > -70.0) {
            sum += block(i);
            ++count;
        }
    }
    if (count == 0) {
        return silentLufs;
    }
    const double relative = lufsOf(sum / static_cast<double>(count)) - 10.0;
    sum = 0.0;
    count = 0;
    for (std::size_t i = 0; i < blocks; ++i) {
        if (const double z = block(i); lufsOf(z) > -70.0 && lufsOf(z) > relative) {
            sum += z;
            ++count;
        }
    }
    return count == 0 ? silentLufs : lufsOf(sum / static_cast<double>(count));
}

} // namespace pocket_lofi
