#pragma once

#include <cstdint>

namespace pocket_lofi {

// Linear ramp that lands exactly on its target after a fixed number of frames,
// so a settled ramp multiplies by exact values (bit-exact bypass).
class LinearRamp final {
public:
    constexpr LinearRamp() noexcept = default;
    constexpr explicit LinearRamp(float value) noexcept : current_{value}, target_{value} {}
    void jump(float value) noexcept {
        current_ = target_ = value;
        step_ = 0.0F;
        remaining_ = 0;
    }
    void setTarget(float target, std::uint32_t frames) noexcept {
        if (target == target_ && (remaining_ == 0 || frames == 0)) {
            return;
        }
        target_ = target;
        if (frames == 0) {
            jump(target);
            return;
        }
        remaining_ = frames;
        step_ = (target_ - current_) / static_cast<float>(frames);
    }
    float next() noexcept {
        if (remaining_ != 0) {
            current_ += step_;
            if (--remaining_ == 0) {
                current_ = target_;
            }
        }
        return current_;
    }
    [[nodiscard]] float current() const noexcept { return current_; }
    [[nodiscard]] float target() const noexcept { return target_; }
    [[nodiscard]] bool settled() const noexcept { return remaining_ == 0; }

private:
    float current_ = 0.0F;
    float target_ = 0.0F;
    float step_ = 0.0F;
    std::uint32_t remaining_ = 0;
};

} // namespace pocket_lofi
