#pragma once

#include "core/glibc_compat.hpp"
#include "core/linear_ramp.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

// Dusty stages of the master chain (FX-01b, Hybrid FX in docs/engines/DSP.md):
// vinyl colour, cassette colour, shared wow/flutter, crackle and hiss.
// Original implementations built from textbook parts (TPT one-pole filters, a
// rational soft clipper, a feed-forward compressor, a Hermite-read delay line
// and xorshift noise). Prepare allocates; processing never does.
namespace pocket_lofi {

// Deterministic xorshift32 noise, uniform in [-1, 1).
class NoiseSource final {
public:
    static constexpr std::uint32_t defaultSeed = 0x2545F491U;
    void seed(std::uint32_t value) noexcept { state_ = value == 0 ? defaultSeed : value; }
    float next() noexcept {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return static_cast<float>(state_ >> 8) * (2.0F / 16777216.0F) - 1.0F;
    }
    // Uniform in [0, 1).
    float unit() noexcept { return 0.5F * (next() + 1.0F); }

private:
    std::uint32_t state_ = defaultSeed;
};

// Topology-preserving one-pole: low-pass output; high-pass is input - low-pass.
struct OnePole {
    float state = 0.0F;
    float lowpass(float x, float coefficient) noexcept {
        const float v = (x - state) * coefficient;
        const float low = v + state;
        state = low + v;
        if (!std::isfinite(state)) {
            state = 0.0F;
        }
        return low;
    }
    float highpass(float x, float coefficient) noexcept { return x - lowpass(x, coefficient); }
};

// G / (1 + G) with G = tan(pi * fc / fs); fc is kept below 0.45 fs.
[[nodiscard]] inline float onePoleCoefficient(double hz, int sampleRate) noexcept {
    const double limited = std::clamp(hz, 1.0, 0.45 * static_cast<double>(sampleRate));
    const double g = std::tan(std::numbers::pi * limited / static_cast<double>(sampleRate));
    return static_cast<float>(g / (1.0 + g));
}

// Rational soft clipper close to tanh, exactly +-1 beyond +-3. softClip(0) == 0.
[[nodiscard]] inline float softClip(float x) noexcept {
    const float c = std::clamp(x, -3.0F, 3.0F);
    return c * (27.0F + c * c) / (27.0F + 9.0F * c * c);
}

// Cubic Hermite through y1..y2 at fraction t, as used by the sampler.
[[nodiscard]] inline float hermite4(float y0, float y1, float y2, float y3, float t) noexcept {
    const float c1 = 0.5F * (y2 - y0);
    const float c2 = y0 - 2.5F * y1 + 2.0F * y2 - 0.5F * y3;
    const float c3 = 0.5F * (y3 - y0) + 1.5F * (y1 - y2);
    return ((c3 * t + c2) * t + c1) * t + y1;
}

// On/off fade plus a smoothed amount (0..1) for one stage. The amount keeps its
// last value while the stage fades out, so the sound does not change under the fade.
// Coefficients are refreshed every controlFrames frames counted across blocks,
// so any block partition gives the same output.
class StageControl final {
public:
    static constexpr int controlFrames = 16;
    void reset(int value) noexcept {
        mix_.jump(value > 0 ? 1.0F : 0.0F);
        amount_.jump(static_cast<float>(std::max(value, 1)) / 100.0F);
        countdown_ = 0;
    }
    void set(int value, std::uint32_t rampFrames) noexcept {
        if (value > 0) {
            // Turning on from silence starts at the new amount at once.
            amount_.setTarget(static_cast<float>(value) / 100.0F, mix_.current() == 0.0F ? 0 : rampFrames);
        }
        mix_.setTarget(value > 0 ? 1.0F : 0.0F, rampFrames);
    }
    // Advances one frame; true when the caller should refresh its coefficients.
    // An idle stage refreshes nothing and refreshes at once when it wakes up.
    bool tick() noexcept {
        mix_.next();
        amount_.next();
        if (idle()) {
            countdown_ = 0;
            return false;
        }
        if (countdown_ == 0) {
            countdown_ = controlFrames - 1;
            return true;
        }
        --countdown_;
        return false;
    }
    [[nodiscard]] float mix() const noexcept { return mix_.current(); }
    [[nodiscard]] float amount() const noexcept { return amount_.current(); }
    [[nodiscard]] bool idle() const noexcept { return mix_.current() == 0.0F && mix_.settled(); }

private:
    LinearRamp mix_{};
    LinearRamp amount_{};
    int countdown_ = 0;
};

using StereoFrame = std::array<float, 2>;

inline void crossfade(StereoFrame& dry, const StereoFrame& wet, float mix) noexcept {
    for (std::size_t c = 0; c < 2; ++c) {
        dry[c] = mix == 1.0F ? wet[c] : dry[c] + (wet[c] - dry[c]) * mix;
    }
}

// Vinyl colour: band limit (high-pass 20..150 Hz, low-pass 18..5.4 kHz), soft
// saturation and a stereo-linked compressor (attack 5 ms, release 120 ms).
class VinylStage final {
public:
    void prepare(int sampleRate) noexcept {
        rate_ = sampleRate;
        attack_ = static_cast<float>(1.0 - std::exp(-1.0 / (0.005 * sampleRate)));
        release_ = static_cast<float>(1.0 - std::exp(-1.0 / (0.120 * sampleRate)));
    }
    void clear() noexcept {
        high_ = {};
        low_ = {};
        envelope_ = 0.0F;
    }
    void refresh(float amount) noexcept {
        highCoefficient_ = onePoleCoefficient(20.0 + 130.0 * amount, rate_);
        lowCoefficient_ = onePoleCoefficient(18'000.0 * (1.0 - 0.7 * amount), rate_);
        drive_ = 1.0F + 3.0F * amount;
        threshold_ = static_cast<float>(std::pow(10.0, (-6.0 - 14.0 * amount) / 20.0));
        exponent_ = 1.0F / (1.0F + 3.0F * amount) - 1.0F; // gain = (env / threshold)^exponent
        // Half of the reduction a full-scale signal gets is made up.
        makeup_ = static_cast<float>(std::pow(1.0 / threshold_, -0.5 * exponent_));
    }
    [[nodiscard]] StereoFrame process(StereoFrame x) noexcept {
        for (std::size_t c = 0; c < 2; ++c) {
            x[c] = low_[c].lowpass(high_[c].highpass(x[c], highCoefficient_), lowCoefficient_);
            x[c] = softClip(drive_ * x[c]) / drive_;
        }
        const float peak = std::max(std::fabs(x[0]), std::fabs(x[1]));
        envelope_ += (peak - envelope_) * (peak > envelope_ ? attack_ : release_);
        float gain = makeup_;
        if (envelope_ > threshold_) {
            gain *= std::pow(envelope_ / threshold_, exponent_);
        }
        return {x[0] * gain, x[1] * gain};
    }

private:
    int rate_ = 48'000;
    float attack_ = 0.0F;
    float release_ = 0.0F;
    float highCoefficient_ = 0.0F;
    float lowCoefficient_ = 0.0F;
    float drive_ = 1.0F;
    float threshold_ = 1.0F;
    float exponent_ = 0.0F;
    float makeup_ = 1.0F;
    float envelope_ = 0.0F;
    std::array<OnePole, 2> high_{};
    std::array<OnePole, 2> low_{};
};

// Cassette colour: biased (asymmetric) saturation for even harmonics, with the
// bias offset removed so silence stays silent, then high loss 16..4 kHz.
class TapeStage final {
public:
    void prepare(int sampleRate) noexcept { rate_ = sampleRate; }
    void clear() noexcept { low_ = {}; }
    void refresh(float amount) noexcept {
        drive_ = 1.0F + 5.0F * amount;
        bias_ = 0.08F * amount;
        offset_ = softClip(drive_ * bias_);
        lowCoefficient_ = onePoleCoefficient(16'000.0 * (1.0 - 0.75 * amount), rate_);
    }
    [[nodiscard]] StereoFrame process(StereoFrame x) noexcept {
        for (std::size_t c = 0; c < 2; ++c) {
            const float saturated = (softClip(drive_ * (x[c] + bias_)) - offset_) / drive_;
            x[c] = low_[c].lowpass(saturated, lowCoefficient_);
        }
        return x;
    }

private:
    int rate_ = 48'000;
    float drive_ = 1.0F;
    float bias_ = 0.0F;
    float offset_ = 0.0F;
    float lowCoefficient_ = 0.0F;
    std::array<OnePole, 2> low_{};
};

// Wow (0.55 Hz, up to 1.5 ms) and flutter (6.3 Hz, up to 0.12 ms) through a
// fractional delay centred on centreFrames; that centre is its latency.
class WowStage final {
public:
    static constexpr double wowHz = 0.55;
    static constexpr double flutterHz = 6.3;
    static constexpr double wowSeconds = 0.0015;
    static constexpr double flutterSeconds = 0.00012;

    // Main thread: allocates the delay line.
    void prepare(int sampleRate) {
        rate_ = sampleRate;
        centre_ = static_cast<float>((wowSeconds + flutterSeconds) * sampleRate) + 3.0F;
        std::size_t size = 4;
        while (size < static_cast<std::size_t>(2.0F * centre_) + 8) {
            size <<= 1;
        }
        line_.assign(size * 2, 0.0F);
        mask_ = size - 1;
        wowStep_ = 2.0 * std::numbers::pi * wowHz / sampleRate;
        flutterStep_ = 2.0 * std::numbers::pi * flutterHz / sampleRate;
        clear();
    }
    void clear() noexcept {
        std::fill(line_.begin(), line_.end(), 0.0F);
        write_ = 0;
        wowPhase_ = 0.0;
        flutterPhase_ = 0.0;
    }
    void refresh(float amount) noexcept {
        wowDepth_ = static_cast<float>(wowSeconds * rate_) * amount;
        flutterDepth_ = static_cast<float>(flutterSeconds * rate_) * amount;
    }
    [[nodiscard]] std::uint32_t latencyFrames() const noexcept {
        return static_cast<std::uint32_t>(std::lround(centre_));
    }
    [[nodiscard]] StereoFrame process(const StereoFrame& x) noexcept {
        line_[write_ * 2] = x[0];
        line_[write_ * 2 + 1] = x[1];
        const float delay = centre_ + wowDepth_ * static_cast<float>(std::sin(wowPhase_)) +
                            flutterDepth_ * static_cast<float>(std::sin(flutterPhase_));
        wowPhase_ += wowStep_;
        flutterPhase_ += flutterStep_;
        constexpr double twoPi = 2.0 * std::numbers::pi;
        if (wowPhase_ >= twoPi) wowPhase_ -= twoPi;
        if (flutterPhase_ >= twoPi) flutterPhase_ -= twoPi;
        const auto whole = static_cast<std::size_t>(delay);
        const float fraction = delay - static_cast<float>(whole);
        // Reading backwards: y1 is whole frames ago, y2 one frame older.
        const auto at = [this](std::size_t back, std::size_t c) {
            return line_[((write_ - back) & mask_) * 2 + c];
        };
        StereoFrame out{};
        for (std::size_t c = 0; c < 2; ++c) {
            out[c] = hermite4(at(whole - 1, c), at(whole, c), at(whole + 1, c), at(whole + 2, c), fraction);
        }
        write_ = (write_ + 1) & mask_;
        return out;
    }

private:
    int rate_ = 48'000;
    float centre_ = 0.0F;
    float wowDepth_ = 0.0F;
    float flutterDepth_ = 0.0F;
    double wowPhase_ = 0.0;
    double flutterPhase_ = 0.0;
    double wowStep_ = 0.0;
    double flutterStep_ = 0.0;
    std::vector<float> line_;
    std::size_t mask_ = 0;
    std::size_t write_ = 0;
};

// Surface noise (band-passed 300 Hz..5 kHz) and pops: decaying noise bursts,
// up to ~10 per second, the same in both channels.
class CrackleStage final {
public:
    void prepare(int sampleRate) noexcept {
        rate_ = sampleRate;
        high_ = onePoleCoefficient(300.0, sampleRate);
        low_ = onePoleCoefficient(5'000.0, sampleRate);
        popDecay_ = static_cast<float>(std::exp(-1.0 / (0.0008 * sampleRate)));
    }
    void clear() noexcept {
        highState_ = {};
        lowState_ = {};
        popLevel_ = 0.0F;
    }
    void refresh(float amount) noexcept {
        level_ = 0.03F * amount;
        popChance_ = 10.0F * amount / static_cast<float>(rate_);
        popScale_ = amount;
    }
    [[nodiscard]] StereoFrame process(NoiseSource& noise) noexcept {
        if (noise.unit() < popChance_) {
            popLevel_ = (0.08F + 0.25F * noise.unit()) * popScale_;
        }
        const float pop = popLevel_ * noise.next();
        popLevel_ *= popDecay_;
        StereoFrame out{};
        for (std::size_t c = 0; c < 2; ++c) {
            const float surface = level_ * noise.next() + pop;
            out[c] = lowState_[c].lowpass(highState_[c].highpass(surface, high_), low_);
        }
        return out;
    }

private:
    int rate_ = 48'000;
    float high_ = 0.0F;
    float low_ = 0.0F;
    float level_ = 0.0F;
    float popChance_ = 0.0F;
    float popScale_ = 0.0F;
    float popDecay_ = 0.0F;
    float popLevel_ = 0.0F;
    std::array<OnePole, 2> highState_{};
    std::array<OnePole, 2> lowState_{};
};

// Tape hiss: high-passed (1.5 kHz) white noise, independent per channel.
class HissStage final {
public:
    void prepare(int sampleRate) noexcept { high_ = onePoleCoefficient(1'500.0, sampleRate); }
    void clear() noexcept { state_ = {}; }
    void refresh(float amount) noexcept { level_ = 0.02F * amount; }
    [[nodiscard]] StereoFrame process(NoiseSource& noise) noexcept {
        StereoFrame out{};
        for (std::size_t c = 0; c < 2; ++c) {
            out[c] = state_[c].highpass(level_ * noise.next(), high_);
        }
        return out;
    }

private:
    float high_ = 0.0F;
    float level_ = 0.0F;
    std::array<OnePole, 2> state_{};
};

} // namespace pocket_lofi
