#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace pocket_lofi {
enum class AudioCommandType : std::uint8_t { Trigger, Release };

// One pad event for audio. The trigger identifier lets a release stop only the
// voice started by its own press, even after the bank changed (ADR-022).
struct AudioCommand {
    AudioCommandType type = AudioCommandType::Trigger;
    std::uint8_t pad = 0;
    std::uint32_t trigger = 0;
    std::uint64_t inputCounter = 0; // optional main-thread diagnostic, 0 disables tracing
};

// Bounded single-producer single-consumer ring. The producer (main) and the
// consumer (audio callback) each own one index; neither allocates, locks or waits.
// Indices grow monotonically, so size is tail - head even after wrapping.
template <typename T, std::size_t Capacity>
class SpscQueue final {
    static_assert(Capacity >= 2 && (Capacity & (Capacity - 1)) == 0, "Capacity must be a power of two");
    static_assert(std::atomic<std::size_t>::is_always_lock_free, "The audio queue must not use a lock");

public:
    static constexpr std::size_t capacity = Capacity;

    // Producer only. Fails when fewer than reserve + 1 slots are free, so callers
    // can keep room for commands that must not be lost.
    [[nodiscard]] bool push(const T& value, std::size_t reserve = 0) noexcept {
        const auto tail = tail_.load(std::memory_order_relaxed);
        const auto head = head_.load(std::memory_order_acquire);
        if (reserve >= Capacity || tail - head >= Capacity - reserve) {
            return false;
        }
        slots_[tail & (Capacity - 1)] = value;
        tail_.store(tail + 1, std::memory_order_release);
        return true;
    }

    // Consumer only.
    [[nodiscard]] bool pop(T& value) noexcept {
        const auto head = head_.load(std::memory_order_relaxed);
        const auto tail = tail_.load(std::memory_order_acquire);
        if (head == tail) {
            return false;
        }
        value = slots_[head & (Capacity - 1)];
        head_.store(head + 1, std::memory_order_release);
        return true;
    }

    // Approximate from either side; exact when the other side is idle.
    [[nodiscard]] std::size_t size() const noexcept {
        return tail_.load(std::memory_order_acquire) - head_.load(std::memory_order_acquire);
    }

    // Only while no thread uses the queue (the audio device is closed).
    void reset() noexcept {
        head_.store(0, std::memory_order_relaxed);
        tail_.store(0, std::memory_order_relaxed);
    }

private:
    std::array<T, Capacity> slots_{};
    alignas(64) std::atomic<std::size_t> head_{0};
    alignas(64) std::atomic<std::size_t> tail_{0};
};

// Start held this long triggers the panic (ADR-022). A short press stays free
// for the transport.
inline constexpr std::uint32_t panicHoldMilliseconds = 500;

// Detects a hold that fires once while the button is still down. A release
// before the hold fired is a short press (Start: transport play/stop).
class HoldGesture final {
public:
    void press(std::uint32_t now) noexcept {
        if (!down_) {
            down_ = true;
            fired_ = false;
            pressedAt_ = now;
        }
    }
    // True when the press was short, so the hold did not fire.
    bool release() noexcept {
        const bool shortPress = down_ && !fired_;
        down_ = false;
        return shortPress;
    }
    // Focus loss: forget the press without reporting a short press.
    void cancel() noexcept { down_ = false; }
    [[nodiscard]] bool down() const noexcept { return down_; }
    // True exactly once per press, when the hold reaches the threshold.
    [[nodiscard]] bool poll(std::uint32_t now, std::uint32_t threshold = panicHoldMilliseconds) noexcept {
        if (!down_ || fired_ || now - pressedAt_ < threshold) {
            return false;
        }
        fired_ = true;
        return true;
    }

private:
    std::uint32_t pressedAt_ = 0;
    bool down_ = false;
    bool fired_ = false;
};
}
