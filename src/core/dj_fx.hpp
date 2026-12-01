#pragma once

#include "core/dusty_fx.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

// Performance stages of the master chain (FX-05, DSP.md: "DJFX: ring buffer
// preasignado, retrigger/reverse. Isolator y limiter"). Original implementations.
namespace pocket_lofi {

// Three-band isolator with 4th-order Linkwitz-Riley crossovers at 250 Hz and
// 2.5 kHz (each LR4 is two cascaded Butterworth trapezoidal SVFs): 24 dB/oct per
// band and a flat magnitude sum. Each band has its own gain; -24 dB is a full
// kill. The sum is phase-shifted, so the chain cross-fades it with the dry signal.
class IsolatorStage final {
public:
    void prepare(int rate) noexcept {
        lowG_ = static_cast<float>(std::tan(std::numbers::pi * 250.0 / rate));
        highG_ = static_cast<float>(std::tan(std::numbers::pi * std::min(2'500.0, 0.45 * rate) / rate));
        clear();
    }
    void clear() noexcept { state_ = {}; }
    [[nodiscard]] StereoFrame process(const StereoFrame& x, float lowGain, float midGain, float highGain) noexcept {
        StereoFrame out{};
        for (std::size_t c = 0; c < 2; ++c) {
            auto& s = state_[c];
            const float low = lowPass(s[1], lowG_, lowPass(s[0], lowG_, x[c]));
            const float rest = highPass(s[3], lowG_, highPass(s[2], lowG_, x[c]));
            const float mid = lowPass(s[5], highG_, lowPass(s[4], highG_, rest));
            const float high = highPass(s[7], highG_, highPass(s[6], highG_, rest));
            out[c] = low * lowGain + mid * midGain + high * highGain;
        }
        return out;
    }

private:
    struct Svf {
        float band = 0.0F;
        float low = 0.0F;
    };
    static constexpr float k_ = 1.41421356F; // 1 / Q, Butterworth
    // One trapezoidal SVF step; returns {band, low}.
    static std::array<float, 2> step(Svf& s, float g, float x) noexcept {
        const float a1 = 1.0F / (1.0F + g * (g + k_));
        const float a2 = g * a1;
        const float a3 = g * a2;
        const float v3 = x - s.low;
        const float v1 = a1 * s.band + a2 * v3;
        const float v2 = s.low + a2 * s.band + a3 * v3;
        s.band = 2.0F * v1 - s.band;
        s.low = 2.0F * v2 - s.low;
        if (!std::isfinite(s.band) || !std::isfinite(s.low)) {
            s = {};
        }
        return {v1, v2};
    }
    static float lowPass(Svf& s, float g, float x) noexcept { return step(s, g, x)[1]; }
    static float highPass(Svf& s, float g, float x) noexcept {
        const auto [band, low] = step(s, g, x);
        return x - k_ * band - low;
    }
    float lowG_ = 0.0F;
    float highG_ = 0.0F;
    std::array<std::array<Svf, 8>, 2> state_{};
};

// Momentary DJ effect over a preallocated two-second ring. While idle it records
// the input; when engaged it freezes the ring and plays either a stutter (the last
// 1/4..1/32 note, repeated, each repeat with 32-frame edges) or the past in reverse.
// Engaging and releasing cross-fade over 5 ms.
class DjfxStage final {
public:
    static constexpr double ringSeconds = 2.0;
    static constexpr std::uint32_t edgeFrames = 32;

    // Main thread: allocates the ring.
    void prepare(int rate) {
        rate_ = rate;
        std::size_t size = 4;
        while (size < static_cast<std::size_t>(ringSeconds * rate)) {
            size <<= 1;
        }
        ring_.assign(size * 2, 0.0F);
        mask_ = size - 1;
        fadeFrames_ = static_cast<std::uint32_t>(std::lround(0.005 * rate));
        clear();
    }
    void clear() noexcept {
        std::fill(ring_.begin(), ring_.end(), 0.0F);
        write_ = 0;
        recorded_ = 0;
        engaged_ = false;
        mix_.jump(0.0F);
    }
    [[nodiscard]] bool idle() const noexcept { return !engaged_ && mix_.current() == 0.0F && mix_.settled(); }

    // mode: 1..4 stutter 1/4, 1/8, 1/16, 1/32; 5 reverse. bpm sets the stutter length.
    void engage(bool on, int mode, int bpm) noexcept {
        if (on == engaged_) {
            return;
        }
        engaged_ = on;
        mix_.setTarget(on ? 1.0F : 0.0F, fadeFrames_);
        if (on) {
            mode_ = mode;
            const double beats = mode == 1 ? 1.0 : mode == 2 ? 0.5 : mode == 3 ? 0.25 : 0.125;
            const auto frames = static_cast<std::size_t>(beats * 60.0 / std::clamp(bpm, 30, 300) * rate_);
            length_ = std::clamp<std::size_t>(frames, edgeFrames * 2, std::max<std::size_t>(recorded_, edgeFrames * 2));
            length_ = std::min(length_, mask_ + 1);
            anchor_ = write_; // the ring is frozen from here
            position_ = 0;
        }
    }

    [[nodiscard]] StereoFrame process(const StereoFrame& x) noexcept {
        const float mix = mix_.next();
        if (!engaged_ && mix == 0.0F) {
            // Idle: keep recording.
            ring_[write_ * 2] = x[0];
            ring_[write_ * 2 + 1] = x[1];
            write_ = (write_ + 1) & mask_;
            recorded_ = std::min(recorded_ + 1, mask_ + 1);
            return x;
        }
        StereoFrame wet{};
        if (mode_ == 5) {
            // Reverse: from the newest recorded frame backwards, looping over what was recorded.
            const std::size_t span = std::max<std::size_t>(recorded_, 1);
            const auto index = (anchor_ + mask_ - (position_ % span)) & mask_;
            wet = {ring_[index * 2], ring_[index * 2 + 1]};
        } else {
            const auto offset = position_ % length_;
            const auto index = (anchor_ + (mask_ + 1) - length_ + offset) & mask_;
            const float edge = std::min({1.0F, static_cast<float>(offset) / edgeFrames,
                                         static_cast<float>(length_ - offset) / edgeFrames});
            wet = {ring_[index * 2] * edge, ring_[index * 2 + 1] * edge};
        }
        ++position_;
        return {x[0] + (wet[0] - x[0]) * mix, x[1] + (wet[1] - x[1]) * mix};
    }

private:
    int rate_ = 48'000;
    std::vector<float> ring_;
    std::size_t mask_ = 0;
    std::size_t write_ = 0;
    std::size_t recorded_ = 0;
    std::size_t anchor_ = 0;
    std::size_t length_ = edgeFrames * 2;
    std::size_t position_ = 0;
    std::uint32_t fadeFrames_ = 240;
    int mode_ = 1;
    bool engaged_ = false;
    LinearRamp mix_{0.0F};
};

} // namespace pocket_lofi
