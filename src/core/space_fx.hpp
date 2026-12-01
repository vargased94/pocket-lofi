#pragma once

#include "core/dusty_fx.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

// Space stages of the master chain (FX-03, Hybrid FX in docs/engines/DSP.md):
// a filtered feedback delay and a light reverb. Both return only their wet
// signal; the chain adds it to the dry one. Original implementations built from
// textbook parts: a Hermite-read delay line with a filtered, soft-clipped
// feedback path, and a four-line feedback delay network (Hadamard mixing,
// damping, two Schroeder allpass diffusers). Prepare allocates; processing never does.
namespace pocket_lofi {

// Below this, loop values are flushed to zero so tails never become denormals.
inline constexpr float denormalFloor = 1e-15F;
[[nodiscard]] inline float flushDenormal(float x) noexcept { return std::fabs(x) < denormalFloor ? 0.0F : x; }

// Stereo delay. The written sample is input + feedback * filtered echo, soft
// clipped to [-1, 1], so the loop stays bounded and decays for any feedback < 1.
// Time changes glide (about 50 ms, read speed kept within 0.5x..1.5x) instead
// of jumping, like a tape delay.
class DelayStage final {
public:
    static constexpr double maxSeconds = 1.0;
    static constexpr float maxGlide = 0.5F; // frames of delay change per frame

    // Main thread: allocates one second (plus interpolation margin) per channel.
    void prepare(int sampleRate) {
        rate_ = sampleRate;
        std::size_t size = 4;
        while (size < static_cast<std::size_t>(maxSeconds * sampleRate) + 8) {
            size <<= 1;
        }
        line_.assign(size * 2, 0.0F);
        mask_ = size - 1;
        glide_ = static_cast<float>(1.0 - std::exp(-1.0 / (0.050 * sampleRate)));
        highCoefficient_ = onePoleCoefficient(100.0, sampleRate);
        lowCoefficient_ = onePoleCoefficient(4'500.0, sampleRate);
        clear();
    }
    void clear() noexcept {
        std::fill(line_.begin(), line_.end(), 0.0F);
        write_ = 0;
        high_ = {};
        low_ = {};
        delay_ = target_;
    }
    // Delay in milliseconds, 10..1000. Jumps when the stage is idle, glides otherwise.
    void setTime(int milliseconds, bool glide) noexcept {
        target_ = std::clamp(static_cast<float>(milliseconds) * 0.001F * static_cast<float>(rate_), 2.0F,
                             static_cast<float>(maxSeconds * rate_));
        if (!glide) {
            delay_ = target_;
        }
    }
    void setFeedback(float gain, std::uint32_t rampFrames) noexcept { feedback_.setTarget(gain, rampFrames); }
    void jumpFeedback(float gain) noexcept { feedback_.jump(gain); }
    [[nodiscard]] float delayFrames() const noexcept { return delay_; }

    [[nodiscard]] StereoFrame process(const StereoFrame& x) noexcept {
        if (delay_ != target_) {
            delay_ += std::clamp((target_ - delay_) * glide_, -maxGlide, maxGlide);
            if (std::fabs(target_ - delay_) < 1e-3F) {
                delay_ = target_;
            }
        }
        const float feedback = feedback_.next();
        const auto whole = static_cast<std::size_t>(delay_);
        const float fraction = delay_ - static_cast<float>(whole);
        StereoFrame echo{};
        for (std::size_t c = 0; c < 2; ++c) {
            const auto at = [this, c](std::size_t back) { return line_[((write_ - back) & mask_) * 2 + c]; };
            // y1 is `whole` frames ago (back 0 is the frame written now, so whole >= 1).
            echo[c] = fraction == 0.0F ? at(whole)
                                       : hermite4(at(whole - 1), at(whole), at(whole + 1), at(whole + 2), fraction);
            const float filtered = low_[c].lowpass(high_[c].highpass(echo[c], highCoefficient_), lowCoefficient_);
            line_[write_ * 2 + c] = flushDenormal(softClip(x[c] + feedback * filtered));
        }
        write_ = (write_ + 1) & mask_;
        return echo;
    }

private:
    int rate_ = 48'000;
    std::vector<float> line_;
    std::size_t mask_ = 0;
    std::size_t write_ = 0;
    float delay_ = 2.0F;
    float target_ = 2.0F;
    float glide_ = 0.0F;
    float highCoefficient_ = 0.0F;
    float lowCoefficient_ = 0.0F;
    LinearRamp feedback_{};
    std::array<OnePole, 2> high_{};
    std::array<OnePole, 2> low_{};
};

// Light reverb: mono in, two allpass diffusers, four damped delay lines mixed by
// an orthogonal (Hadamard / 2) matrix, decorrelated stereo out. Each line's gain
// sets the decay time: g = 10^(-3 * length / (T60 * rate)).
class ReverbStage final {
public:
    static constexpr std::array<int, 4> lineFrames48k{1031, 1327, 1523, 1801};
    static constexpr std::array<int, 2> diffuserFrames48k{142, 379};
    static constexpr float diffusion = 0.6F;

    // Main thread: allocates the lines, scaled to the sample rate.
    void prepare(int sampleRate) {
        rate_ = sampleRate;
        const auto scaled = [sampleRate](int frames) {
            return std::max<std::size_t>(4, static_cast<std::size_t>(std::lround(
                                                static_cast<double>(frames) * sampleRate / 48'000.0)));
        };
        for (std::size_t i = 0; i < lines_.size(); ++i) {
            lines_[i].assign(scaled(lineFrames48k[i]), 0.0F);
        }
        for (std::size_t i = 0; i < diffusers_.size(); ++i) {
            diffusers_[i].assign(scaled(diffuserFrames48k[i]), 0.0F);
        }
        damping_ = onePoleCoefficient(5'000.0, sampleRate);
        clear();
    }
    void clear() noexcept {
        for (auto& line : lines_) std::fill(line.begin(), line.end(), 0.0F);
        for (auto& diffuser : diffusers_) std::fill(diffuser.begin(), diffuser.end(), 0.0F);
        lineIndex_ = {};
        diffuserIndex_ = {};
        damp_ = {};
    }
    // Decay time in seconds.
    void refresh(float t60) noexcept {
        for (std::size_t i = 0; i < lines_.size(); ++i) {
            gains_[i] = static_cast<float>(
                std::pow(10.0, -3.0 * static_cast<double>(lines_[i].size()) / (static_cast<double>(t60) * rate_)));
        }
    }
    [[nodiscard]] StereoFrame process(const StereoFrame& x) noexcept {
        float input = 0.5F * (x[0] + x[1]);
        for (std::size_t i = 0; i < diffusers_.size(); ++i) {
            auto& buffer = diffusers_[i];
            auto& index = diffuserIndex_[i];
            const float delayed = buffer[index];
            const float output = delayed - diffusion * input;
            buffer[index] = flushDenormal(input + diffusion * output);
            index = index + 1 == buffer.size() ? 0 : index + 1;
            input = output;
        }
        std::array<float, 4> tap{};
        std::array<float, 4> v{};
        for (std::size_t i = 0; i < lines_.size(); ++i) {
            tap[i] = lines_[i][lineIndex_[i]];
            v[i] = damp_[i].lowpass(tap[i], damping_) * gains_[i];
        }
        const std::array<float, 4> mixed{0.5F * (v[0] + v[1] + v[2] + v[3]), 0.5F * (v[0] - v[1] + v[2] - v[3]),
                                         0.5F * (v[0] + v[1] - v[2] - v[3]), 0.5F * (v[0] - v[1] - v[2] + v[3])};
        for (std::size_t i = 0; i < lines_.size(); ++i) {
            lines_[i][lineIndex_[i]] = flushDenormal(input + mixed[i]);
            lineIndex_[i] = lineIndex_[i] + 1 == lines_[i].size() ? 0 : lineIndex_[i] + 1;
            if (std::fabs(damp_[i].state) < denormalFloor) {
                damp_[i].state = 0.0F;
            }
        }
        return {0.5F * (tap[0] + tap[2]), 0.5F * (tap[1] + tap[3])};
    }

private:
    int rate_ = 48'000;
    std::array<std::vector<float>, 4> lines_{};
    std::array<std::vector<float>, 2> diffusers_{};
    std::array<std::size_t, 4> lineIndex_{};
    std::array<std::size_t, 2> diffuserIndex_{};
    std::array<float, 4> gains_{};
    std::array<OnePole, 4> damp_{};
    float damping_ = 0.0F;
};

} // namespace pocket_lofi
