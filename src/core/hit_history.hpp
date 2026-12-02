#pragma once

#include "core/perform_bank.hpp"
#include "core/sequencer.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

// Retroactive recording (ADR-036, "recall"): main keeps the latest pad hits that
// audio reported while the transport ran, armed or not, in a bounded ring. RECALL
// quantizes the hits of the last pass of a pattern into it, as if REC had been on.
// Main thread only; fixed capacity, no allocation.
namespace pocket_lofi {

struct HistoryHit {
    std::uint8_t pad = 0;
    std::uint8_t velocity = defaultVelocity;
    std::uint64_t time = 0;            // hundredths of a tick inside the pattern
    std::uint64_t patternIdentity = 0; // project generation * maxPatterns + slot
    std::uint64_t frame = 0;           // device frame of the hit (monotonic since open)
};

class HitHistory final {
public:
    static constexpr std::size_t capacity = 512;

    void add(const HistoryHit& hit) noexcept {
        hits_[next_] = hit;
        next_ = (next_ + 1) % capacity;
        count_ = count_ < capacity ? count_ + 1 : capacity;
    }
    void clear() noexcept { count_ = 0; }
    [[nodiscard]] std::size_t size() const noexcept { return count_; }

    // Inserts into pattern the hits played against identity during the last pass:
    // the newest such hit and the ones less than passFrames before it, so no two
    // land on the same position from different passes. Returns how many were
    // added; hits already in the pattern, or that do not fit, are skipped.
    std::size_t recall(std::uint64_t identity, std::uint64_t passFrames, Pattern& pattern, int quantize,
                       bool* full = nullptr) const noexcept {
        if (full != nullptr) {
            *full = false;
        }
        std::uint64_t newest = 0;
        bool found = false;
        for (std::size_t i = 0; i < count_; ++i) {
            const auto& hit = at(i);
            if (hit.patternIdentity == identity && (!found || hit.frame > newest)) {
                newest = hit.frame;
                found = true;
            }
        }
        if (!found || passFrames == 0) {
            return 0;
        }
        std::size_t added = 0;
        for (std::size_t i = 0; i < count_; ++i) {
            const auto& hit = at(i);
            if (hit.patternIdentity != identity || hit.pad >= performPadCount || newest - hit.frame >= passFrames ||
                hit.frame > newest) {
                continue;
            }
            const auto placed = quantizeHit(hit.time, quantize, pattern.lengthTicks(), pattern.swing);
            if (pattern.insert({placed.tick, hit.pad, hit.velocity, placed.micro})) {
                ++added;
            } else if (pattern.count == maxPatternEvents && full != nullptr) {
                *full = true;
            }
        }
        return added;
    }

private:
    // Oldest first.
    [[nodiscard]] const HistoryHit& at(std::size_t index) const noexcept {
        const auto first = count_ < capacity ? 0 : next_;
        return hits_[(first + index) % capacity];
    }
    std::array<HistoryHit, capacity> hits_{};
    std::size_t next_ = 0;
    std::size_t count_ = 0;
};

// Frames of one pass of the pattern at its tempo.
[[nodiscard]] constexpr std::uint64_t patternPassFrames(const Pattern& pattern, std::uint32_t rate) noexcept {
    return pattern.bpm <= 0 ? 0
                            : static_cast<std::uint64_t>(pattern.lengthTicks()) * rate * 60 /
                                  (static_cast<std::uint64_t>(pattern.bpm) * sequencePpq);
}

} // namespace pocket_lofi
