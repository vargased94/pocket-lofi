#pragma once

// Audio callback load (CON-06). The callback records how long each block took
// to render, as a fraction of the block's real-time deadline, and how long it
// has been since the previous block started. Audio is the only writer: each
// record is a handful of relaxed atomic operations on fixed storage, with no
// allocation, lock, I/O or wait. Main reads a snapshot (relaxed loads, so the
// counters of one snapshot may be one block apart) and compares two snapshots
// to describe an interval. Counters only grow while the device is open.

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace pocket_lofi::audio {

struct CallbackLoadSnapshot {
    // Bin i counts blocks that used [i, i+1) percent of their deadline; the last
    // bin counts blocks at or above 200 percent.
    static constexpr std::size_t bins = 201;
    std::array<std::uint64_t, bins> histogram{};
    std::uint64_t blocks = 0;
    std::uint64_t overruns = 0;          // blocks that took longer than their deadline
    std::uint64_t lateStarts = 0;        // blocks that started > 1.5 periods after the previous one
    std::uint32_t maxLoadPermille = 0;   // since open, in tenths of a percent
    std::uint32_t maxIntervalPermille = 0; // longest start-to-start gap since open, per block period
};

class CallbackLoad final {
public:
    static constexpr std::size_t bins = CallbackLoadSnapshot::bins;

    // Audio only. renderTicks: counter ticks spent in the callback; deadlineTicks:
    // ticks of audio the block holds; intervalTicks: ticks since the previous
    // block started (0 for the first block).
    void record(std::uint64_t renderTicks, std::uint64_t deadlineTicks, std::uint64_t intervalTicks) noexcept {
        if (deadlineTicks == 0) {
            return;
        }
        const auto permille = std::min<std::uint64_t>(renderTicks * 1000 / deadlineTicks, 1'000'000);
        const auto bin = std::min<std::uint64_t>(permille / 10, bins - 1);
        histogram_[bin].fetch_add(1, std::memory_order_relaxed);
        blocks_.fetch_add(1, std::memory_order_relaxed);
        if (permille > 1000) {
            overruns_.fetch_add(1, std::memory_order_relaxed);
        }
        if (permille > maxLoad_.load(std::memory_order_relaxed)) {
            maxLoad_.store(static_cast<std::uint32_t>(permille), std::memory_order_relaxed);
        }
        if (intervalTicks != 0) {
            const auto gap = std::min<std::uint64_t>(intervalTicks * 1000 / deadlineTicks, 1'000'000);
            if (gap > 1500) {
                lateStarts_.fetch_add(1, std::memory_order_relaxed);
            }
            if (gap > maxInterval_.load(std::memory_order_relaxed)) {
                maxInterval_.store(static_cast<std::uint32_t>(gap), std::memory_order_relaxed);
            }
        }
    }

    // Main only, while the callback is not running (before the device starts).
    void reset() noexcept {
        for (auto& bin : histogram_) {
            bin.store(0, std::memory_order_relaxed);
        }
        blocks_.store(0, std::memory_order_relaxed);
        overruns_.store(0, std::memory_order_relaxed);
        lateStarts_.store(0, std::memory_order_relaxed);
        maxLoad_.store(0, std::memory_order_relaxed);
        maxInterval_.store(0, std::memory_order_relaxed);
    }

    // Main only.
    [[nodiscard]] CallbackLoadSnapshot snapshot() const noexcept {
        CallbackLoadSnapshot copy;
        for (std::size_t i = 0; i < bins; ++i) {
            copy.histogram[i] = histogram_[i].load(std::memory_order_relaxed);
        }
        copy.blocks = blocks_.load(std::memory_order_relaxed);
        copy.overruns = overruns_.load(std::memory_order_relaxed);
        copy.lateStarts = lateStarts_.load(std::memory_order_relaxed);
        copy.maxLoadPermille = maxLoad_.load(std::memory_order_relaxed);
        copy.maxIntervalPermille = maxInterval_.load(std::memory_order_relaxed);
        return copy;
    }

private:
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free && std::atomic<std::uint32_t>::is_always_lock_free,
                  "The callback load counters must not use a lock in the callback.");
    std::array<std::atomic<std::uint64_t>, bins> histogram_{};
    std::atomic<std::uint64_t> blocks_{0};
    std::atomic<std::uint64_t> overruns_{0};
    std::atomic<std::uint64_t> lateStarts_{0};
    std::atomic<std::uint32_t> maxLoad_{0};
    std::atomic<std::uint32_t> maxInterval_{0};
};

// Blocks recorded between two snapshots of the same device. The maxima are not
// interval values, so they are carried from the later snapshot.
[[nodiscard]] inline CallbackLoadSnapshot difference(const CallbackLoadSnapshot& later,
                                                     const CallbackLoadSnapshot& earlier) noexcept {
    CallbackLoadSnapshot delta = later;
    const auto minus = [](std::uint64_t a, std::uint64_t b) { return a >= b ? a - b : 0; };
    for (std::size_t i = 0; i < CallbackLoadSnapshot::bins; ++i) {
        delta.histogram[i] = minus(later.histogram[i], earlier.histogram[i]);
    }
    delta.blocks = minus(later.blocks, earlier.blocks);
    delta.overruns = minus(later.overruns, earlier.overruns);
    delta.lateStarts = minus(later.lateStarts, earlier.lateStarts);
    return delta;
}

// Lower edge, in percent of the deadline, of the bin that holds the q-quantile
// (0 < q <= 1) of the histogram, or -1 when it holds no blocks.
[[nodiscard]] inline int loadPercentile(const CallbackLoadSnapshot& load, double q) noexcept {
    std::uint64_t total = 0;
    for (const auto count : load.histogram) {
        total += count;
    }
    if (total == 0 || !(q > 0.0) || q > 1.0) {
        return -1;
    }
    // Smallest bin whose cumulative count reaches ceil(q * total).
    auto rank = static_cast<std::uint64_t>(q * static_cast<double>(total));
    if (static_cast<double>(rank) < q * static_cast<double>(total)) {
        ++rank;
    }
    rank = std::max<std::uint64_t>(rank, 1);
    std::uint64_t seen = 0;
    for (std::size_t i = 0; i < load.histogram.size(); ++i) {
        seen += load.histogram[i];
        if (seen >= rank) {
            return static_cast<int>(i);
        }
    }
    return static_cast<int>(load.histogram.size() - 1);
}

// Highest non-empty bin, or -1.
[[nodiscard]] inline int loadMaximumBin(const CallbackLoadSnapshot& load) noexcept {
    for (std::size_t i = load.histogram.size(); i > 0; --i) {
        if (load.histogram[i - 1] != 0) {
            return static_cast<int>(i - 1);
        }
    }
    return -1;
}

} // namespace pocket_lofi::audio
