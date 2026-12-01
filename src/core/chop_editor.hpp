#pragma once

#include "core/sound_profile.hpp"

#include "core/perform_bank.hpp"
#include "core/pitch.hpp"
#include "core/sample_region.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace pocket_lofi {
enum class ChopMarker : std::uint8_t { Start, End };
enum class ChopMark : std::uint8_t { Start, End, StartAtClipEnd, EndBeforeStart, Unavailable };
// Parameters chosen with up/down and changed with L2/R2.
enum class ChopParam : std::uint8_t { Step, Pitch, Reverse, Loop, Gate, Choke, Profile, Slices, Zoom, Count };
inline constexpr int maxChopChoke = 16;   // choke groups 1..16, 0 = off
inline constexpr int maxChopSlices = 16;  // equal slices assigned to consecutive pads
inline constexpr std::array<std::uint32_t, 5> chopZoomLevels{1, 2, 4, 8, 16};
inline constexpr std::size_t chopHistory = 32; // undo and redo depth

// Editing state for one source pad. Positions are source frames; the cursor may
// sit on the clip end so the last frame can be included in a region.
class ChopEditor final {
public:
    static constexpr std::array<std::uint32_t, 3> stepMilliseconds{100, 10, 1};
    static constexpr std::size_t frameStep = stepMilliseconds.size();
    static constexpr std::size_t defaultStep = 1;

    [[nodiscard]] bool begin(std::size_t sourcePad, std::uint64_t frames, std::uint32_t rate,
                             SampleRegion region, int pitch = 0, bool reverse = false,
                             bool loop = false, bool gate = false, int choke = 0,
                             SoundProfile profile = SoundProfile::Clean) noexcept {
        clear();
        if (sourcePad >= performPadCount || frames == 0 || rate == 0 ||
            !validRegion(region, frames) || !validPadPitch(pitch) || choke < 0 || choke > maxChopChoke ||
            profile >= SoundProfile::Count) {
            return false;
        }
        pitch_ = pitch;
        reverse_ = reverse;
        loop_ = loop;
        gate_ = gate;
        choke_ = choke;
        profile_ = profile;
        sourcePad_ = sourcePad;
        frames_ = static_cast<std::uint32_t>(frames);
        rate_ = rate;
        region_ = region;
        cursor_ = region.start;
        ready_ = true;
        return true;
    }

    // Region, sound and slice settings that undo/redo restore. The cursor, step,
    // zoom and selected parameter are navigation and are not recorded.
    struct Snapshot {
        SampleRegion region{};
        ChopMarker nextMarker = ChopMarker::Start;
        int pitch = 0;
        bool reverse = false;
        bool loop = false;
        bool gate = false;
        int choke = 0;
        int slices = 1;
        SoundProfile profile = SoundProfile::Clean;
        friend constexpr bool operator==(const Snapshot&, const Snapshot&) = default;
    };

    [[nodiscard]] Snapshot snapshot() const noexcept {
        return {region_, nextMarker_, pitch_, reverse_, loop_, gate_, choke_, slices_, profile_};
    }

    // Select+Up / Select+Down. A new edit clears the redo list; the oldest step
    // is dropped beyond chopHistory.
    bool undo() noexcept {
        if (!ready_ || pastCount_ == 0) {
            return false;
        }
        pushBounded(future_, futureCount_, snapshot());
        restore(past_[--pastCount_]);
        return true;
    }

    bool redo() noexcept {
        if (!ready_ || futureCount_ == 0) {
            return false;
        }
        pushBounded(past_, pastCount_, snapshot());
        restore(future_[--futureCount_]);
        return true;
    }

    [[nodiscard]] std::size_t undoDepth() const noexcept { return pastCount_; }
    [[nodiscard]] std::size_t redoDepth() const noexcept { return futureCount_; }

    // Equal slices of the region; never more slices than frames.
    [[nodiscard]] int slices() const noexcept { return slices_; }
    [[nodiscard]] std::uint32_t sliceCount() const noexcept {
        const auto length = region_.end - region_.start;
        return length < static_cast<std::uint32_t>(slices_) ? length : static_cast<std::uint32_t>(slices_);
    }
    [[nodiscard]] SampleRegion slice(std::uint32_t index) const noexcept {
        const auto count = static_cast<std::uint64_t>(sliceCount());
        const auto length = static_cast<std::uint64_t>(region_.end - region_.start);
        if (count == 0 || index >= count) {
            return {};
        }
        return {region_.start + static_cast<std::uint32_t>(length * index / count),
                region_.start + static_cast<std::uint32_t>(length * (index + 1) / count)};
    }
    // Slice under the cursor; a cursor outside the region picks the nearest slice.
    [[nodiscard]] std::uint32_t sliceAt(std::uint32_t frame) const noexcept {
        const auto count = sliceCount();
        for (std::uint32_t index = 0; index + 1 < count; ++index) {
            if (frame < slice(index).end) {
                return index;
            }
        }
        return count == 0 ? 0 : count - 1;
    }

    // Zoom shows frames / factor around the cursor, kept inside the clip.
    [[nodiscard]] std::uint32_t zoom() const noexcept { return chopZoomLevels[zoom_]; }
    [[nodiscard]] std::uint32_t viewLength() const noexcept {
        const auto length = frames_ / zoom();
        return length == 0 ? 1 : length;
    }
    [[nodiscard]] std::uint32_t viewStart() const noexcept {
        const auto length = viewLength();
        const auto half = length / 2;
        const auto start = cursor_ > half ? cursor_ - half : 0;
        return start + length > frames_ ? frames_ - length : start;
    }

    void clear() noexcept { *this = ChopEditor{}; }

    [[nodiscard]] bool ready() const noexcept { return ready_; }
    [[nodiscard]] std::size_t sourcePad() const noexcept { return sourcePad_; }
    [[nodiscard]] std::uint32_t frames() const noexcept { return frames_; }
    [[nodiscard]] std::uint32_t rate() const noexcept { return rate_; }
    [[nodiscard]] std::uint32_t cursor() const noexcept { return cursor_; }
    [[nodiscard]] SampleRegion region() const noexcept { return region_; }
    [[nodiscard]] ChopMarker nextMarker() const noexcept { return nextMarker_; }
    [[nodiscard]] std::size_t step() const noexcept { return step_; }
    [[nodiscard]] int pitch() const noexcept { return pitch_; }
    [[nodiscard]] bool reverse() const noexcept { return reverse_; }
    [[nodiscard]] bool loop() const noexcept { return loop_; }
    [[nodiscard]] bool gate() const noexcept { return gate_; }
    [[nodiscard]] int choke() const noexcept { return choke_; }
    [[nodiscard]] SoundProfile profile() const noexcept { return profile_; }
    [[nodiscard]] ChopParam parameter() const noexcept { return parameter_; }

    // Up/down cycle through the parameters.
    bool selectParameter(int delta) noexcept {
        if (!ready_ || delta == 0) {
            return false;
        }
        constexpr int count = static_cast<int>(ChopParam::Count);
        const int next = ((static_cast<int>(parameter_) + delta) % count + count) % count;
        parameter_ = static_cast<ChopParam>(next);
        return true;
    }

    // L2 (negative) / R2 (positive) change the selected parameter. The step gets
    // finer with L2; reverse and loop toggle with either button.
    bool adjust(int delta) noexcept {
        if (!ready_ || delta == 0) {
            return false;
        }
        const auto before = snapshot();
        bool changed = false;
        switch (parameter_) {
            case ChopParam::Step: return delta < 0 ? finer() : coarser();
            case ChopParam::Zoom:
                if ((delta < 0 && zoom_ == 0) || (delta > 0 && zoom_ + 1 == chopZoomLevels.size())) {
                    return false;
                }
                zoom_ = delta < 0 ? zoom_ - 1 : zoom_ + 1;
                return true;
            case ChopParam::Pitch: changed = changePitch(delta); break;
            case ChopParam::Reverse: reverse_ = !reverse_; changed = true; break;
            case ChopParam::Loop: loop_ = !loop_; changed = true; break;
            case ChopParam::Gate: gate_ = !gate_; changed = true; break;
            case ChopParam::Choke:
                changed = choke_ + delta >= 0 && choke_ + delta <= maxChopChoke;
                choke_ += changed ? delta : 0;
                break;
            case ChopParam::Profile: {
                // L2/R2 step through CLEAN, VINTAGE, DIGITAL, ANALOG and wrap.
                constexpr int profiles = static_cast<int>(soundProfileCount);
                const int next = ((static_cast<int>(profile_) + (delta < 0 ? -1 : 1)) % profiles + profiles) % profiles;
                profile_ = static_cast<SoundProfile>(next);
                changed = true;
                break;
            }
            case ChopParam::Slices:
                changed = slices_ + delta >= 1 && slices_ + delta <= maxChopSlices;
                slices_ += changed ? delta : 0;
                break;
            case ChopParam::Count: break;
        }
        record(before);
        return changed;
    }

    // Semitone steps for the region; preview and assignment use this pitch.
    bool changePitch(int delta) noexcept {
        if (!ready_ || delta == 0 || !validPadPitch(pitch_ + delta)) {
            return false;
        }
        pitch_ += delta;
        return true;
    }

    [[nodiscard]] std::uint32_t stepFrames() const noexcept {
        if (step_ >= frameStep) {
            return 1;
        }
        const auto frames = static_cast<std::uint64_t>(rate_) * stepMilliseconds[step_] / 1000;
        return frames == 0 ? 1 : static_cast<std::uint32_t>(frames);
    }

    bool coarser() noexcept {
        if (!ready_ || step_ == 0) return false;
        --step_;
        return true;
    }

    bool finer() noexcept {
        if (!ready_ || step_ == frameStep) return false;
        ++step_;
        return true;
    }

    bool moveCursor(int direction) noexcept {
        if (!ready_ || direction == 0) {
            return false;
        }
        const auto step = stepFrames();
        const auto previous = cursor_;
        if (direction < 0) {
            cursor_ = cursor_ > step ? cursor_ - step : 0;
        } else {
            cursor_ = frames_ - cursor_ > step ? cursor_ + step : frames_;
        }
        return cursor_ != previous;
    }

    bool setCursor(std::uint64_t frame) noexcept {
        if (!ready_) {
            return false;
        }
        const auto previous = cursor_;
        cursor_ = frame > frames_ ? frames_ : static_cast<std::uint32_t>(frame);
        return cursor_ != previous;
    }

    // X alternates markers. A start placed after the current end opens a new
    // region up to the clip end; an end must follow the start.
    ChopMark mark() noexcept { return nextMarker_ == ChopMarker::Start ? markStart() : markEnd(); }

    ChopMark markStart() noexcept {
        if (!ready_) return ChopMark::Unavailable;
        if (cursor_ >= frames_) return ChopMark::StartAtClipEnd;
        const auto before = snapshot();
        if (cursor_ >= region_.end) {
            region_.end = frames_;
        }
        region_.start = cursor_;
        nextMarker_ = ChopMarker::End;
        record(before);
        return ChopMark::Start;
    }

    ChopMark markEnd() noexcept {
        if (!ready_) return ChopMark::Unavailable;
        if (cursor_ <= region_.start) return ChopMark::EndBeforeStart;
        const auto before = snapshot();
        region_.end = cursor_;
        nextMarker_ = ChopMarker::Start;
        record(before);
        return ChopMark::End;
    }

    // The target starts on the next pad. Choosing the source pad updates it in place.
    bool beginAssign() noexcept {
        if (!ready_) return false;
        assigning_ = true;
        target_ = (sourcePad_ + 1) % performPadCount;
        return true;
    }

    void cancelAssign() noexcept { assigning_ = false; }
    [[nodiscard]] bool assigning() const noexcept { return assigning_; }
    [[nodiscard]] std::size_t target() const noexcept { return target_; }

    // Slices fill target, target + 1, ... and must end inside D16.
    [[nodiscard]] bool targetsFit() const noexcept { return target_ + sliceCount() <= performPadCount; }

    bool moveTarget(int delta) noexcept {
        if (!assigning_ || delta == 0) {
            return false;
        }
        constexpr auto count = static_cast<long long>(performPadCount);
        const auto wrap = [](long long value) {
            return static_cast<std::size_t>(((value % count) + count) % count);
        };
        target_ = wrap(static_cast<long long>(target_) + delta);
        return true;
    }

private:
    using History = std::array<Snapshot, chopHistory>;

    static void pushBounded(History& stack, std::size_t& count, const Snapshot& value) noexcept {
        if (count == stack.size()) {
            for (std::size_t i = 1; i < stack.size(); ++i) {
                stack[i - 1] = stack[i];
            }
            --count;
        }
        stack[count++] = value;
    }

    void record(const Snapshot& before) noexcept {
        if (before != snapshot()) {
            pushBounded(past_, pastCount_, before);
            futureCount_ = 0;
        }
    }

    void restore(const Snapshot& value) noexcept {
        region_ = value.region;
        nextMarker_ = value.nextMarker;
        pitch_ = value.pitch;
        reverse_ = value.reverse;
        loop_ = value.loop;
        gate_ = value.gate;
        choke_ = value.choke;
        slices_ = value.slices;
        profile_ = value.profile;
    }

    History past_{};
    History future_{};
    std::size_t pastCount_ = 0;
    std::size_t futureCount_ = 0;
    int slices_ = 1;
    std::size_t zoom_ = 0;
    std::size_t sourcePad_ = 0;
    std::size_t target_ = 0;
    std::size_t step_ = defaultStep;
    std::uint32_t frames_ = 0;
    std::uint32_t rate_ = 0;
    std::uint32_t cursor_ = 0;
    int pitch_ = 0;
    bool reverse_ = false;
    bool loop_ = false;
    bool gate_ = false;
    int choke_ = 0;
    SoundProfile profile_ = SoundProfile::Clean;
    ChopParam parameter_ = ChopParam::Pitch;
    SampleRegion region_{};
    ChopMarker nextMarker_ = ChopMarker::Start;
    bool assigning_ = false;
    bool ready_ = false;
};
}
