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
// the input. Modes (FX-05, ADR-038), original implementations:
//  1..4 STUT: freezes the ring and repeats the last 1/4..1/32 note, each repeat
//       with 32-frame edges.
//  5    REVERSE: freezes the ring and plays the past backwards.
//  6    TAPE STOP: keeps recording and plays it back slowing linearly from normal
//       speed to a stop over one beat, then silence.
//  7    HALF TIME: keeps recording and plays each beat at half speed (an octave
//       down), restarting from the newest audio on every beat line.
//  8..10 REPEAT 1/4, 1/8, 1/16: beat repeat quantized to the grid. The loop starts
//       on the latest grid line of its division (frames since it come from the
//       transport); the rest of the division is captured live, then looped.
// Engaging and releasing cross-fade over 5 ms.
class DjfxStage final {
public:
    static constexpr double ringSeconds = 2.0;
    static constexpr std::uint32_t edgeFrames = 32;
    static constexpr int tapeStopMode = 6;
    static constexpr int halfTimeMode = 7;
    static constexpr int firstRepeatMode = 8;
    static constexpr int lastRepeatMode = 10;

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

    // mode: see above. bpm sets the lengths; sinceBeat is the number of frames
    // since the latest beat line of the transport (0 when stopped).
    void engage(bool on, int mode, int bpm, std::uint64_t sinceBeat = 0) noexcept {
        if (on == engaged_) {
            return;
        }
        engaged_ = on;
        mix_.setTarget(on ? 1.0F : 0.0F, fadeFrames_);
        if (!on) {
            return;
        }
        mode_ = mode;
        const double beat = 60.0 / std::clamp(bpm, 30, 300) * rate_;
        position_ = 0;
        if (mode == tapeStopMode) {
            tapeFrames_ = std::clamp<double>(beat, edgeFrames * 2.0, static_cast<double>(mask_ + 1) / 2.0);
            read_ = static_cast<double>((write_ + mask_) & mask_); // newest frame
            speed_ = 1.0;
            return;
        }
        if (mode == halfTimeMode) {
            beatFrames_ = std::clamp<std::size_t>(static_cast<std::size_t>(beat), edgeFrames * 4, mask_ / 2);
            const auto phase = static_cast<std::size_t>(sinceBeat % beatFrames_);
            cycle_ = beatFrames_ - phase;
            if (cycle_ < edgeFrames * 4) {
                cycle_ += beatFrames_;
            }
            anchor_ = (write_ + mask_) & mask_;
            return;
        }
        if (mode >= firstRepeatMode && mode <= lastRepeatMode) {
            const double division = mode == firstRepeatMode ? 1.0 : mode == firstRepeatMode + 1 ? 0.5 : 0.25;
            length_ = std::clamp<std::size_t>(static_cast<std::size_t>(beat * division), edgeFrames * 2, (mask_ + 1) / 2);
            const auto since = std::min<std::size_t>({static_cast<std::size_t>(sinceBeat % length_), recorded_, length_ - 1});
            anchor_ = (write_ + (mask_ + 1) - since) & mask_;
            position_ = since;
            return;
        }
        const double beats = mode == 1 ? 1.0 : mode == 2 ? 0.5 : mode == 3 ? 0.25 : 0.125;
        const auto frames = static_cast<std::size_t>(beats * beat);
        length_ = std::clamp<std::size_t>(frames, edgeFrames * 2, std::max<std::size_t>(recorded_, edgeFrames * 2));
        length_ = std::min(length_, mask_ + 1);
        anchor_ = write_; // the ring is frozen from here
    }

    [[nodiscard]] StereoFrame process(const StereoFrame& x) noexcept {
        const float mix = mix_.next();
        if (!engaged_ && mix == 0.0F) {
            record(x); // idle: keep recording
            return x;
        }
        StereoFrame wet{};
        if (mode_ == 5) {
            // Reverse: from the newest recorded frame backwards, looping over what was recorded.
            const std::size_t span = std::max<std::size_t>(recorded_, 1);
            const auto index = (anchor_ + mask_ - (position_ % span)) & mask_;
            wet = {ring_[index * 2], ring_[index * 2 + 1]};
            ++position_;
        } else if (mode_ == tapeStopMode) {
            record(x);
            if (static_cast<double>(position_) < tapeFrames_) {
                wet = readAt(read_);
                speed_ = 1.0 - static_cast<double>(position_) / tapeFrames_;
                read_ += speed_;
                if (read_ >= static_cast<double>(mask_ + 1)) {
                    read_ -= static_cast<double>(mask_ + 1);
                }
                ++position_;
            }
        } else if (mode_ == halfTimeMode) {
            record(x);
            if (position_ == cycle_) {
                // Next beat: restart from the newest audio.
                anchor_ = (write_ + mask_) & mask_;
                position_ = 0;
                cycle_ = beatFrames_;
            }
            // From the beat line on, at half speed: never ahead of what was recorded.
            double at = static_cast<double>(anchor_) + static_cast<double>(position_) * 0.5;
            const auto size = static_cast<double>(mask_ + 1);
            if (at >= size) {
                at -= size;
            }
            const float edge = std::min({1.0F, static_cast<float>(position_) / edgeFrames,
                                         static_cast<float>(cycle_ - position_) / edgeFrames});
            const auto frame = readAt(at);
            wet = {frame[0] * edge, frame[1] * edge};
            ++position_;
        } else if (mode_ >= firstRepeatMode && mode_ <= lastRepeatMode) {
            if (position_ < length_) {
                // Capture the rest of the division live, fading into the first repeat.
                record(x);
                const float edge = std::min(1.0F, static_cast<float>(length_ - position_) / edgeFrames);
                wet = {x[0] * edge, x[1] * edge};
            } else {
                wet = loopFrame(position_ % length_, (anchor_ + position_ % length_) & mask_);
            }
            ++position_;
        } else {
            const auto offset = position_ % length_;
            wet = loopFrame(offset, (anchor_ + (mask_ + 1) - length_ + offset) & mask_);
            ++position_;
        }
        return {x[0] + (wet[0] - x[0]) * mix, x[1] + (wet[1] - x[1]) * mix};
    }

private:
    void record(const StereoFrame& x) noexcept {
        ring_[write_ * 2] = x[0];
        ring_[write_ * 2 + 1] = x[1];
        write_ = (write_ + 1) & mask_;
        recorded_ = std::min(recorded_ + 1, mask_ + 1);
    }
    // One frame of a loop of length_ with 32-frame edges.
    [[nodiscard]] StereoFrame loopFrame(std::size_t offset, std::size_t index) const noexcept {
        const float edge = std::min({1.0F, static_cast<float>(offset) / edgeFrames,
                                     static_cast<float>(length_ - offset) / edgeFrames});
        return {ring_[index * 2] * edge, ring_[index * 2 + 1] * edge};
    }
    // Linear interpolation at a fractional ring position in [0, size).
    [[nodiscard]] StereoFrame readAt(double at) const noexcept {
        const auto first = static_cast<std::size_t>(at) & mask_;
        const auto second = (first + 1) & mask_;
        const auto t = static_cast<float>(at - std::floor(at));
        return {ring_[first * 2] + (ring_[second * 2] - ring_[first * 2]) * t,
                ring_[first * 2 + 1] + (ring_[second * 2 + 1] - ring_[first * 2 + 1]) * t};
    }

    int rate_ = 48'000;
    std::vector<float> ring_;
    std::size_t mask_ = 0;
    std::size_t write_ = 0;
    std::size_t recorded_ = 0;
    std::size_t anchor_ = 0;
    std::size_t length_ = edgeFrames * 2;
    std::size_t position_ = 0;
    std::size_t beatFrames_ = edgeFrames * 4;
    std::size_t cycle_ = edgeFrames * 4;
    double tapeFrames_ = 1.0;
    double read_ = 0.0;
    double speed_ = 1.0;
    std::uint32_t fadeFrames_ = 240;
    int mode_ = 1;
    bool engaged_ = false;
    LinearRamp mix_{0.0F};
};

} // namespace pocket_lofi
