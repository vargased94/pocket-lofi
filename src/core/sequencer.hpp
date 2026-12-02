#pragma once

#include "core/perform_bank.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace pocket_lofi {
inline constexpr std::uint32_t sequencePpq = 960;          // ADR-007
inline constexpr std::uint32_t stepTicks = sequencePpq / 4; // sixteenth note
inline constexpr std::uint32_t patternSteps = 16;
inline constexpr std::uint32_t barTicks = sequencePpq * 4;  // 4/4
inline constexpr std::uint32_t maxBars = 4;
inline constexpr int minBpm = 30;
inline constexpr int maxBpm = 300;
inline constexpr int defaultBpm = 85;
inline constexpr int minSwing = 50; // percent; 50 is straight
inline constexpr int maxSwing = 75;
inline constexpr std::uint8_t defaultVelocity = 100;
inline constexpr std::uint8_t maxVelocity = 127;
inline constexpr std::size_t maxPatternEvents = performPadCount * patternSteps;
inline constexpr std::size_t maxPatterns = 16; // PTN01..PTN16 (ADR-024)
inline constexpr int maxMicro = static_cast<int>(stepTicks / 2) - 1; // 119 ticks (ADR-024)

// Tick base plus a signed microtiming offset (SEQUENCER, ADR-024).
struct SequenceEvent {
    std::uint32_t tick = 0;
    std::uint8_t pad = 0;
    std::uint8_t velocity = defaultVelocity;
    std::int16_t micro = 0;
    friend constexpr bool operator==(const SequenceEvent&, const SequenceEvent&) = default;
};

// One-bar step pattern (ADR-023). Events stay sorted by tick, then pad, so the
// playback order is stable. Fixed capacity: copying it never allocates.
struct Pattern {
    int bpm = defaultBpm;
    int swing = minSwing;
    std::uint32_t bars = 1;
    std::array<SequenceEvent, maxPatternEvents> events{};
    std::size_t count = 0;

    [[nodiscard]] constexpr std::uint32_t lengthTicks() const noexcept { return bars * barTicks; }

    // 1..maxBars. Shrinking is refused while hits remain in the bars it would drop.
    constexpr bool setBars(std::uint32_t value) noexcept {
        if (value < 1 || value > maxBars) {
            return false;
        }
        for (std::size_t i = 0; i < count; ++i) {
            if (events[i].tick >= value * barTicks) {
                return false;
            }
        }
        bars = value;
        return true;
    }

    // Velocity of the first hit of the pad inside the sixteenth, or 0 if empty.
    [[nodiscard]] constexpr int velocityInStep(std::size_t pad, std::uint32_t step) const noexcept {
        for (std::size_t i = 0; i < count; ++i) {
            if (events[i].pad == pad && events[i].tick / stepTicks == step) {
                return events[i].velocity;
            }
        }
        return 0;
    }

    // Moves every hit of the pad inside the sixteenth by delta, within 1..127.
    constexpr bool adjustVelocity(std::size_t pad, std::uint32_t step, int delta) noexcept {
        bool changed = false;
        for (std::size_t i = 0; i < count; ++i) {
            if (events[i].pad == pad && events[i].tick / stepTicks == step) {
                int value = events[i].velocity + delta;
                value = value < 1 ? 1 : value > maxVelocity ? maxVelocity : value;
                changed = changed || value != events[i].velocity;
                events[i].velocity = static_cast<std::uint8_t>(value);
            }
        }
        return changed;
    }

    [[nodiscard]] constexpr std::size_t find(std::size_t pad, std::uint32_t tick) const noexcept {
        for (std::size_t i = 0; i < count; ++i) {
            if (events[i].tick == tick && events[i].pad == pad) {
                return i;
            }
        }
        return count;
    }

    // Microtiming of the first hit of the pad inside the sixteenth, or 0.
    [[nodiscard]] constexpr int microInStep(std::size_t pad, std::uint32_t step) const noexcept {
        for (std::size_t i = 0; i < count; ++i) {
            if (events[i].pad == pad && events[i].tick / stepTicks == step) {
                return events[i].micro;
            }
        }
        return 0;
    }

    // Moves every hit of the pad inside the sixteenth by delta ticks, within ±maxMicro.
    constexpr bool nudge(std::size_t pad, std::uint32_t step, int delta) noexcept {
        bool changed = false;
        for (std::size_t i = 0; i < count; ++i) {
            if (events[i].pad == pad && events[i].tick / stepTicks == step) {
                int value = events[i].micro + delta;
                value = value < -maxMicro ? -maxMicro : value > maxMicro ? maxMicro : value;
                changed = changed || value != events[i].micro;
                events[i].micro = static_cast<std::int16_t>(value);
            }
        }
        return changed;
    }

    [[nodiscard]] constexpr bool insert(SequenceEvent event) noexcept {
        if (event.pad >= performPadCount || event.tick >= lengthTicks() || event.velocity == 0 ||
            event.velocity > maxVelocity || event.micro < -maxMicro || event.micro > maxMicro ||
            count == events.size() || find(event.pad, event.tick) != count) {
            return false;
        }
        std::size_t position = count;
        while (position > 0 && (events[position - 1].tick > event.tick ||
                                (events[position - 1].tick == event.tick && events[position - 1].pad > event.pad))) {
            events[position] = events[position - 1];
            --position;
        }
        events[position] = event;
        ++count;
        return true;
    }

    constexpr bool erase(std::size_t pad, std::uint32_t tick) noexcept {
        const auto index = find(pad, tick);
        if (index == count) {
            return false;
        }
        for (std::size_t i = index + 1; i < count; ++i) {
            events[i - 1] = events[i];
        }
        --count;
        return true;
    }

    [[nodiscard]] constexpr bool hasStep(std::size_t pad, std::uint32_t step) const noexcept {
        return find(pad, step * stepTicks) != count;
    }

    // Any event of the pad inside the sixteenth, on or off the grid (recorded hits).
    [[nodiscard]] constexpr bool hasInStep(std::size_t pad, std::uint32_t step) const noexcept {
        for (std::size_t i = 0; i < count; ++i) {
            if (events[i].pad == pad && events[i].tick / stepTicks == step) {
                return true;
            }
        }
        return false;
    }

    // Removes every event of the pad inside the sixteenth; returns how many.
    constexpr std::size_t clearStep(std::size_t pad, std::uint32_t step) noexcept {
        std::size_t kept = 0;
        for (std::size_t i = 0; i < count; ++i) {
            if (events[i].pad != pad || events[i].tick / stepTicks != step) {
                events[kept++] = events[i];
            }
        }
        const auto removed = count - kept;
        count = kept;
        return removed;
    }

    constexpr bool setStep(std::size_t pad, std::uint32_t step, bool on) noexcept {
        if (step >= patternSteps * bars) {
            return false;
        }
        return on ? insert({step * stepTicks, static_cast<std::uint8_t>(pad), defaultVelocity})
                  : erase(pad, step * stepTicks);
    }
};

// Musical time in hundredths of a tick keeps swing exact: an event on an odd
// sixteenth moves by (2s - 1) x step, that is (2 * swing - 100) * stepTicks
// hundredths. Off-grid ticks are not swung, so swing is never applied twice.
inline constexpr std::uint64_t timeScale = 100;

[[nodiscard]] constexpr std::uint64_t swungTime(std::uint32_t tick, int swing) noexcept {
    const bool odd = tick % stepTicks == 0 && (tick / stepTicks) % 2 == 1;
    const auto delay = odd ? static_cast<std::uint64_t>(2 * swing - 100) * stepTicks : 0;
    return static_cast<std::uint64_t>(tick) * timeScale + delay;
}

// Playback time inside the pattern: swung base plus microtiming, wrapped into
// [0, length). A hit on step 1 moved earlier plays just before the next bar 1.
[[nodiscard]] constexpr std::uint64_t playTime(const SequenceEvent& event, int swing,
                                               std::uint64_t length) noexcept {
    if (length == 0) {
        return 0;
    }
    const auto time = static_cast<std::int64_t>(swungTime(event.tick, swing)) +
                      static_cast<std::int64_t>(event.micro) * static_cast<std::int64_t>(timeScale);
    const auto span = static_cast<std::int64_t>(length);
    return static_cast<std::uint64_t>(((time % span) + span) % span);
}

inline constexpr int maxQuantize = 100; // percent

struct QuantizedHit {
    std::uint32_t tick = 0;
    std::int16_t micro = 0;
};

// Recording (SEQUENCER, ADR-024): the base is the step whose swung position is
// nearest; the offset keeps (1 - q) of the distance, t' = t + q * (grid - t),
// rounded to a tick within ±maxMicro. Measuring from the swung grid means swing
// is applied once at playback, never twice. time is in hundredths of a tick
// inside the pattern.
[[nodiscard]] constexpr QuantizedHit quantizeHit(std::uint64_t time, int quantize, std::uint32_t lengthTicks,
                                                 int swing) noexcept {
    if (lengthTicks < stepTicks) {
        return {};
    }
    const auto steps = static_cast<std::int64_t>(lengthTicks / stepTicks);
    const auto length = static_cast<std::int64_t>(lengthTicks) * static_cast<std::int64_t>(timeScale);
    const auto raw = static_cast<std::int64_t>(time % static_cast<std::uint64_t>(length));
    const auto stepTime = static_cast<std::int64_t>(stepTicks * timeScale);
    // Swung position of step k, where k may be one step outside the pattern.
    const auto position = [&](std::int64_t k) {
        const auto wrapped = ((k % steps) + steps) % steps;
        const auto loop = (k - wrapped) / steps;
        return loop * length +
               static_cast<std::int64_t>(swungTime(static_cast<std::uint32_t>(wrapped) * stepTicks, swing));
    };
    const auto near = raw / stepTime;
    auto best = near - 1;
    for (auto k = near; k <= near + 2; ++k) {
        const auto distance = raw - position(k);
        const auto current = raw - position(best);
        if ((distance < 0 ? -distance : distance) < (current < 0 ? -current : current)) {
            best = k;
        }
    }
    const auto q = static_cast<std::int64_t>(quantize < 0 ? 0 : quantize > maxQuantize ? maxQuantize : quantize);
    const auto kept = (raw - position(best)) * (maxQuantize - q) / maxQuantize;
    const auto half = static_cast<std::int64_t>(timeScale) / 2;
    auto micro = (kept >= 0 ? kept + half : kept - half) / static_cast<std::int64_t>(timeScale);
    micro = micro < -maxMicro ? -maxMicro : micro > maxMicro ? maxMicro : micro;
    const auto wrapped = ((best % steps) + steps) % steps;
    return {static_cast<std::uint32_t>(wrapped) * stepTicks, static_cast<std::int16_t>(micro)};
}

// Session-only song: one full turn per entry, including repeated slots.
struct PatternChain {
    std::array<std::uint8_t, maxPatterns> slots{};
    std::size_t count = 0;
};

// Audio-thread transport. Frame positions come from an anchor with integer
// math, frames = time * rate * 60 / (bpm * ppq * 100) rounded down, so they are
// recomputed rather than accumulated and never drift (SEQUENCER). A tempo change
// moves the anchor to the current position. No allocation, lock or I/O.
class SequencerClock final {
public:
    void configure(std::uint32_t rate) noexcept {
        rate_ = rate;
        stop();
    }

    void start(const Pattern& pattern) noexcept {
        playing_ = rate_ != 0;
        frame_ = 0;
        anchorFrame_ = 0;
        anchorTime_ = 0;
        anchorFraction_ = 0;
        bpm_ = static_cast<std::uint64_t>(pattern.bpm);
        sortPlayback(pattern);
        locate(pattern);
    }

    void stop() noexcept { playing_ = false; }
    [[nodiscard]] bool playing() const noexcept { return playing_; }
    [[nodiscard]] std::uint64_t frame() const noexcept { return frame_; }

    // A new pattern snapshot (events, swing or tempo) takes effect at the current frame.
    void update(const Pattern& pattern) noexcept {
        const auto bpm = static_cast<std::uint64_t>(pattern.bpm);
        if (playing_ && bpm != bpm_) {
            anchorTime_ = timeAt(frame_);
            anchorFrame_ = frame_;
            anchorFraction_ = 0;
        }
        bpm_ = bpm;
        sortPlayback(pattern);
        if (playing_) {
            locate(pattern);
        }
    }

    // Emits each event whose frame falls in [frame, frame + frames) with its offset
    // in the block, in playback order. The loop is bounded by the event capacity.
    template <typename Emit>
    void advance(std::uint32_t frames, const Pattern& pattern, Emit&& emit) noexcept {
        const auto end = frame_ + frames;
        if (ordered_ != pattern.count) {
            // Defensive: the snapshot changed without update(); re-sort and re-locate.
            sortPlayback(pattern);
            locate(pattern);
        }
        if (playing_ && pattern.count != 0) {
            const auto length = static_cast<std::uint64_t>(pattern.lengthTicks()) * timeScale;
            for (std::size_t guard = 0; guard <= maxPatternEvents; ++guard) {
                const auto& event = pattern.events[order_[index_]];
                const auto at = frameOf(loop_ * length + playTime(event, pattern.swing, length));
                if (at >= end) {
                    break;
                }
                emit(static_cast<std::uint32_t>(at > frame_ ? at - frame_ : 0), event);
                if (++index_ == pattern.count) {
                    index_ = 0;
                    ++loop_;
                }
            }
        }
        frame_ = end;
    }

    // Frame of the next bar line of the playing pattern after the current frame
    // (SEQUENCER: a pattern change takes effect at the next bar). It can fall
    // exactly on the end of the block being rendered; the caller must accept that
    // case, or a bar line on a block start is skipped forever.
    [[nodiscard]] std::uint64_t nextBarFrame() const noexcept {
        const auto bar = static_cast<std::uint64_t>(barTicks) * timeScale;
        return frameOf((timeAt(frame_) / bar + 1) * bar);
    }

    // Starts another pattern from its beginning at the current frame, keeping the
    // transport running; its own tempo applies from here.
    void switchTo(const Pattern& pattern) noexcept {
        anchorFrame_ = frame_;
        anchorTime_ = 0;
        anchorFraction_ = 0;
        bpm_ = static_cast<std::uint64_t>(pattern.bpm);
        sortPlayback(pattern);
        locate(pattern);
    }

    // Called at the end of one full chain entry. Keep the sub-frame
    // remainder across entries even when their tempos differ (Q32 frames).
    void advanceChain(const Pattern& previous, const Pattern& next) noexcept {
        const auto numerator = static_cast<std::uint64_t>(previous.lengthTicks()) * timeScale * rate_ * 60;
        const auto denominator = bpm_ * sequencePpq * timeScale;
        const auto fraction = anchorFraction_ + fractionalFrames(numerator, denominator);
        switchTo(next);
        anchorFraction_ = fraction & 0xffffffffULL;
    }

    // Straight musical time inside the pattern at the current frame, in hundredths
    // of a tick. Recording can look backward within the current tempo/pattern
    // segment. A normal loop wraps; starting or re-anchoring clamps the lookback.
    [[nodiscard]] std::uint64_t position(const Pattern& pattern, std::uint32_t lookbackFrames = 0) const noexcept {
        const auto length = static_cast<std::uint64_t>(pattern.lengthTicks()) * timeScale;
        const auto frame = frame_ - std::min<std::uint64_t>(lookbackFrames, frame_ - anchorFrame_);
        return length == 0 ? 0 : timeAt(frame) % length;
    }

    // Sixteenth under the playhead, for display; patternSteps * bars when stopped.
    [[nodiscard]] std::uint32_t step(const Pattern& pattern) const noexcept {
        if (!playing_) {
            return patternSteps * pattern.bars;
        }
        const auto length = static_cast<std::uint64_t>(pattern.lengthTicks()) * timeScale;
        return static_cast<std::uint32_t>(timeAt(frame_) % length / (stepTicks * timeScale));
    }

    // Duration of a number of ticks at the current tempo, in frames.
    [[nodiscard]] std::uint64_t frameOfTicks(std::uint32_t ticks) const noexcept {
        return rate_ == 0 ? 0 : static_cast<std::uint64_t>(ticks) * timeScale * rate_ * 60 / (bpm_ * sequencePpq * timeScale);
    }

    // Note repeat (ADR-037): first frame at or after `from` on a grid of
    // divisionTicks, with the pattern swing on odd sixteenths as in playTime.
    // Grid lines before the current tempo anchor are skipped. Returns from when
    // the clock has no rate.
    [[nodiscard]] std::uint64_t gridFrameFrom(std::uint64_t from, std::uint32_t divisionTicks,
                                              int swing) const noexcept {
        if (rate_ == 0 || divisionTicks == 0) {
            return from;
        }
        const auto unit = static_cast<std::uint64_t>(divisionTicks) * timeScale;
        const auto now = timeAt(std::max(from, anchorFrame_));
        // Swing delays an odd sixteenth by at most half a sixteenth, so a line
        // two units back can still land after from.
        auto k = now / unit;
        k = k > 2 ? k - 2 : 0;
        for (std::size_t guard = 0; guard < 8; ++guard, ++k) {
            const auto tick = k * divisionTicks;
            const bool odd = tick % stepTicks == 0 && (tick / stepTicks) % 2 == 1;
            const auto time = tick * timeScale + (odd ? static_cast<std::uint64_t>(2 * swing - 100) * stepTicks : 0);
            if (time >= anchorTime_ && frameOf(time) >= from) {
                return frameOf(time);
            }
        }
        return from;
    }

    // Frames since the latest straight grid line of divisionTicks at the current
    // frame (DJFX beat repeat, ADR-038). Zero while stopped.
    [[nodiscard]] std::uint64_t framesSinceGrid(std::uint32_t divisionTicks) const noexcept {
        if (!playing_ || rate_ == 0 || divisionTicks == 0) {
            return 0;
        }
        const auto unit = static_cast<std::uint64_t>(divisionTicks) * timeScale;
        const auto line = timeAt(frame_) / unit * unit;
        const auto at = frameOf(line);
        return at < frame_ ? frame_ - at : 0;
    }

    [[nodiscard]] std::uint64_t frameOf(std::uint64_t time) const noexcept {
        if (time <= anchorTime_ || rate_ == 0) {
            return anchorFrame_;
        }
        const auto numerator = (time - anchorTime_) * rate_ * 60;
        const auto denominator = bpm_ * sequencePpq * timeScale;
        const auto carry = anchorFraction_ == 0 ? 0 :
            (anchorFraction_ + fractionalFrames(numerator, denominator)) >> 32;
        return anchorFrame_ + numerator / denominator + carry;
    }

private:
    [[nodiscard]] static std::uint64_t fractionalFrames(std::uint64_t numerator,
                                                       std::uint64_t denominator) noexcept {
        // Round upward below one Q32 unit, so an exact whole-frame sum
        // does not land a frame early after accumulating remainders.
        return (((numerator % denominator) << 32) + denominator - 1) / denominator;
    }

    [[nodiscard]] std::uint64_t timeAt(std::uint64_t frame) const noexcept {
        if (rate_ == 0) {
            return anchorTime_;
        }
        return anchorTime_ + (frame - anchorFrame_) * bpm_ * sequencePpq * timeScale / (rate_ * 60);
    }

    // Next event at or after the current frame. Events before the anchor have
    // already been played; one exactly at the current frame has not.
    void locate(const Pattern& pattern) noexcept {
        index_ = 0;
        loop_ = 0;
        if (pattern.count == 0) {
            return;
        }
        const auto length = static_cast<std::uint64_t>(pattern.lengthTicks()) * timeScale;
        loop_ = timeAt(frame_) / length;
        while (index_ < pattern.count) {
            const auto time = loop_ * length + playTime(pattern.events[order_[index_]], pattern.swing, length);
            if (time >= anchorTime_ && frameOf(time) >= frame_) {
                break;
            }
            ++index_;
        }
        if (index_ == pattern.count) {
            index_ = 0;
            ++loop_;
        }
    }

    std::uint64_t rate_ = 0;
    std::uint64_t bpm_ = static_cast<std::uint64_t>(defaultBpm);
    std::uint64_t frame_ = 0;
    std::uint64_t anchorFrame_ = 0;
    std::uint64_t anchorTime_ = 0;
    std::uint64_t anchorFraction_ = 0;
    std::uint64_t loop_ = 0;
    // Playback order: indices sorted by playback time, then pad. Sorting is
    // bounded (n <= maxPatternEvents) and allocation-free; it runs when a
    // snapshot arrives, not per block.
    void sortPlayback(const Pattern& pattern) noexcept {
        const auto length = static_cast<std::uint64_t>(pattern.lengthTicks()) * timeScale;
        for (std::size_t i = 0; i < pattern.count; ++i) {
            order_[i] = static_cast<std::uint16_t>(i);
        }
        std::sort(order_.begin(), order_.begin() + static_cast<std::ptrdiff_t>(pattern.count),
                  [&](std::uint16_t a, std::uint16_t b) {
                      const auto& left = pattern.events[a];
                      const auto& right = pattern.events[b];
                      const auto leftTime = playTime(left, pattern.swing, length);
                      const auto rightTime = playTime(right, pattern.swing, length);
                      return leftTime != rightTime ? leftTime < rightTime : left.pad < right.pad;
                  });
        ordered_ = pattern.count;
    }

    std::array<std::uint16_t, maxPatternEvents> order_{};
    std::size_t ordered_ = 0;
    std::size_t index_ = 0;
    bool playing_ = false;
};
}
