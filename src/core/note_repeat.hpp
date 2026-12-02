#pragma once

#include "core/perform_bank.hpp"
#include "core/sequencer.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

// Note repeat / roll (ADR-037). While ROLL is on, a held pad repeats at the chosen
// division. With the transport running the repeats land on the sequencer grid
// (pattern swing included); stopped, they follow a free grid from the press at the
// pattern tempo. The press itself plays at once, as any pad; the first repeat
// skips a grid line closer than half a division, so a press just before a line
// does not flam. Audio thread; no allocation, lock or I/O.
namespace pocket_lofi {

enum class RollDivision : std::uint8_t { Off, Eighth, Sixteenth, ThirtySecond, Count };
inline constexpr std::array<std::string_view, 4> rollNames{"OFF", "1/8", "1/16", "1/32"};

[[nodiscard]] constexpr std::uint32_t rollTicks(RollDivision division) noexcept {
    switch (division) {
        case RollDivision::Eighth: return sequencePpq / 2;
        case RollDivision::Sixteenth: return sequencePpq / 4;
        case RollDivision::ThirtySecond: return sequencePpq / 8;
        default: return 0;
    }
}

[[nodiscard]] constexpr RollDivision nextRoll(RollDivision division) noexcept {
    const auto next = (static_cast<int>(division) + 1) % static_cast<int>(RollDivision::Count);
    return static_cast<RollDivision>(next);
}

class NoteRepeat final {
public:
    static constexpr std::uint64_t none = ~std::uint64_t{0};

    // A press at frame (of the current domain: clock frames while playing,
    // device frames while stopped) with the trigger identifier of the pad.
    void press(std::size_t pad, std::uint32_t id, std::uint64_t frame) noexcept {
        if (pad >= performPadCount) {
            return;
        }
        held_ |= std::uint64_t{1} << pad;
        pads_[pad] = {id, frame, frame, 0};
    }

    // Only the release of the press that started the roll stops it.
    void release(std::size_t pad, std::uint32_t id) noexcept {
        if (pad < performPadCount && pads_[pad].id == id) {
            held_ &= ~(std::uint64_t{1} << pad);
        }
    }

    void clear() noexcept { held_ = 0; }
    [[nodiscard]] bool any() const noexcept { return held_ != 0; }
    [[nodiscard]] bool held(std::size_t pad) const noexcept {
        return pad < performPadCount && (held_ >> pad & 1U) != 0;
    }
    [[nodiscard]] std::uint32_t id(std::size_t pad) const noexcept { return pad < performPadCount ? pads_[pad].id : 0; }

    // The domain changed (the transport started or stopped): held pads keep
    // rolling from frame, without an extra hit.
    void rebase(std::uint64_t frame) noexcept {
        for (auto& pad : pads_) {
            pad.anchor = frame;
            pad.last = frame;
            pad.count = 0;
        }
    }

    // Next repeat of a held pad on the transport grid, or none.
    [[nodiscard]] std::uint64_t nextOnClock(std::size_t pad, const SequencerClock& clock, RollDivision division,
                                            int swing) const noexcept {
        const auto ticks = rollTicks(division);
        if (!held(pad) || ticks == 0) {
            return none;
        }
        const auto& state = pads_[pad];
        auto next = clock.gridFrameFrom(state.last + 1, ticks, swing);
        if (state.count == 0) {
            const auto half = clock.frameOfTicks(ticks / 2);
            if (next < state.anchor + half) {
                next = clock.gridFrameFrom(next + 1, ticks, swing);
            }
        }
        return next;
    }

    // Next repeat of a held pad on a free grid from its press: frame k is
    // anchor + k * ticks * rate * 60 / (bpm * ppq), computed from k, so it never drifts.
    [[nodiscard]] std::uint64_t nextFree(std::size_t pad, RollDivision division, int bpm,
                                         std::uint32_t rate) const noexcept {
        const auto ticks = rollTicks(division);
        if (!held(pad) || ticks == 0 || bpm <= 0 || rate == 0) {
            return none;
        }
        const auto& state = pads_[pad];
        const auto numerator = static_cast<std::uint64_t>(ticks) * rate * 60;
        const auto denominator = static_cast<std::uint64_t>(bpm) * sequencePpq;
        // Smallest k >= 1 with anchor + floor(k * n / d) > last.
        const auto elapsed = state.last - state.anchor;
        auto k = (elapsed + 1) * denominator / numerator;
        k = k == 0 ? 1 : k;
        for (std::size_t guard = 0; guard < 4; ++guard, ++k) {
            const auto frame = state.anchor + k * numerator / denominator;
            if (frame > state.last) {
                return frame;
            }
        }
        return state.last + 1;
    }

    // The repeat at frame was played.
    void played(std::size_t pad, std::uint64_t frame) noexcept {
        if (pad < performPadCount) {
            pads_[pad].last = frame;
            ++pads_[pad].count;
        }
    }

    [[nodiscard]] std::uint64_t mask() const noexcept { return held_; }

private:
    struct Pad {
        std::uint32_t id = 0;
        std::uint64_t anchor = 0; // press frame
        std::uint64_t last = 0;   // last frame played (press or repeat)
        std::uint32_t count = 0;  // repeats since the press or the last rebase
    };
    std::array<Pad, performPadCount> pads_{};
    std::uint64_t held_ = 0;
};

} // namespace pocket_lofi
