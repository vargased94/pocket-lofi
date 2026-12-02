#pragma once

#include "core/sequencer.hpp"

#include <SDL.h>

#include <cstdint>
#include <span>
#include <string_view>

namespace pocket_lofi::ui {
// Step grid geometry from the SEQ mockup: 8 visible rows, 16 cells per row.
inline constexpr int seqLeft = 47;
inline constexpr int seqTop = 50;
inline constexpr int seqRowPitch = 18;
inline constexpr int seqCell = 13;
inline constexpr std::size_t seqVisibleRows = 8;

[[nodiscard]] constexpr int seqCellX(std::uint32_t step) noexcept {
    return seqLeft + static_cast<int>(step) * 33 / 2;
}

enum class SeqField : std::uint8_t { None, Bpm, Swing, Quantize, Bars, Nudge, Pattern, Copy, Clear, Recall };
enum class SeqDialog : std::uint8_t { None, CopyTarget, Replace, Clear };
enum class SeqCommand : std::uint8_t { None, Redraw, PatternChanged, Preview, PatternSelected, Recall };

struct SeqOutcome {
    SeqCommand command = SeqCommand::None;
    std::size_t pad = 0;
    std::string_view status;
};

// Cursor over the 16 pads of the current bank (rows) and the 16 steps (columns)
// of the visible bar.
struct SeqCursor {
    std::size_t row = 0;
    std::uint32_t step = 0;
    std::uint32_t bar = 0;
    std::size_t pattern = 0; // PTN01..PTN16 being edited (ADR-024)
    std::size_t firstRow = 0;
    SeqField field = SeqField::None;
    SeqDialog dialog = SeqDialog::None;
    std::size_t copyTarget = 0;
    int quantize = maxQuantize; // recording setting for this session, percent

    [[nodiscard]] std::uint32_t absoluteStep() const noexcept { return bar * patternSteps + step; }

    void scroll() noexcept {
        if (row < firstRow) {
            firstRow = row;
        } else if (row >= firstRow + seqVisibleRows) {
            firstRow = row - seqVisibleRows + 1;
        }
    }
};

// SEQ controls (INPUT_UI). Desktop keys follow the console roles: arrows are the
// D-pad and J/I/K/L are Y/X/B/A. Shift chords stay global.
//   D-pad          move the cursor, or change BPM/swing while editing
//   A (L)          insert a step          B (K)  delete a step, or leave editing
//   X (I)          edit BPM, swing, quantize, bars, the cursor cell's nudge and
//                  the pattern number, copy, clear and recall, then back to the grid
//                  (RECALL, ADR-036: A puts the hits of the last pass into the pattern)
//   Y (J)          preview the row's pad
//   L1/R1 (1/3)    previous / next bar       L2/R2 (2/4)  velocity -5 / +5
[[nodiscard]] inline SeqOutcome handleSeqEvent(SeqCursor& cursor, Pattern& pattern, std::size_t bank,
                                               const SDL_Event& event) noexcept {
    if (event.type != SDL_KEYDOWN || (event.key.keysym.mod & KMOD_SHIFT) != 0) {
        return {};
    }
    const auto code = event.key.keysym.scancode;
    const bool arrow = code == SDL_SCANCODE_LEFT || code == SDL_SCANCODE_RIGHT ||
                       code == SDL_SCANCODE_UP || code == SDL_SCANCODE_DOWN;
    if (event.key.repeat != 0 && !arrow) {
        return {};
    }
    const auto pad = bank * performBankSize + cursor.row;
    if (cursor.field != SeqField::None) {
        const int delta = code == SDL_SCANCODE_RIGHT || code == SDL_SCANCODE_UP ? 1
                        : code == SDL_SCANCODE_LEFT || code == SDL_SCANCODE_DOWN ? -1 : 0;
        if (delta != 0 && cursor.field == SeqField::Pattern) {
            const auto next = static_cast<int>(cursor.pattern) + delta;
            if (next < 0 || next >= static_cast<int>(maxPatterns)) {
                return {SeqCommand::Redraw, pad, "PATTERNS 1-16"};
            }
            cursor.pattern = static_cast<std::size_t>(next);
            return {SeqCommand::PatternSelected, pad, {}};
        }
        if (delta != 0 && cursor.field == SeqField::Nudge) {
            // Left/right move 5 ticks, up/down 1 tick.
            const bool fine = code == SDL_SCANCODE_UP || code == SDL_SCANCODE_DOWN;
            if (pattern.velocityInStep(pad, cursor.absoluteStep()) == 0) {
                return {SeqCommand::Redraw, pad, "NO HIT TO NUDGE"};
            }
            return pattern.nudge(pad, cursor.absoluteStep(), fine ? delta : delta * 5)
                       ? SeqOutcome{SeqCommand::PatternChanged, pad, {}}
                       : SeqOutcome{SeqCommand::Redraw, pad, "NUDGE -119 TO +119 TICKS"};
        }
        if (delta != 0 && cursor.field == SeqField::Bars) {
            const int target = static_cast<int>(pattern.bars) + delta;
            if (target < 1 || target > static_cast<int>(maxBars)) {
                return {SeqCommand::Redraw, pad, "BARS 1-4"};
            }
            if (!pattern.setBars(static_cast<std::uint32_t>(target))) {
                return {SeqCommand::Redraw, pad, "CLEAR HITS IN LAST BAR FIRST"};
            }
            if (cursor.bar >= pattern.bars) {
                cursor.bar = pattern.bars - 1;
            }
            return {SeqCommand::PatternChanged, pad, {}};
        }
        if (delta != 0 && cursor.field == SeqField::Quantize) {
            // Quantize moves in 5% steps; it shapes recording, not the pattern.
            const int next = cursor.quantize + delta * 5;
            if (next < 0 || next > maxQuantize) {
                return {SeqCommand::Redraw, pad, "QUANTIZE 0-100%"};
            }
            cursor.quantize = next;
            return {SeqCommand::Redraw, pad, {}};
        }
        if (delta != 0 && (cursor.field == SeqField::Bpm || cursor.field == SeqField::Swing)) {
            int& value = cursor.field == SeqField::Bpm ? pattern.bpm : pattern.swing;
            const int low = cursor.field == SeqField::Bpm ? minBpm : minSwing;
            const int high = cursor.field == SeqField::Bpm ? maxBpm : maxSwing;
            if (value + delta < low || value + delta > high) {
                return {SeqCommand::Redraw, pad, cursor.field == SeqField::Bpm ? "BPM 30-300" : "SWING 50-75%"};
            }
            value += delta;
            return {SeqCommand::PatternChanged, pad, {}};
        }
        if (code == SDL_SCANCODE_L && cursor.field == SeqField::Recall) {
            return {SeqCommand::Recall, pad, {}};
        }
        if (code == SDL_SCANCODE_I) {
            cursor.field = cursor.field == SeqField::Bpm      ? SeqField::Swing
                         : cursor.field == SeqField::Swing    ? SeqField::Quantize
                         : cursor.field == SeqField::Quantize ? SeqField::Bars
                         : cursor.field == SeqField::Bars     ? SeqField::Nudge
                         : cursor.field == SeqField::Nudge    ? SeqField::Pattern
                         : cursor.field == SeqField::Pattern  ? SeqField::Copy
                         : cursor.field == SeqField::Copy     ? SeqField::Clear
                         : cursor.field == SeqField::Clear    ? SeqField::Recall
                                                              : SeqField::None;
            return {SeqCommand::Redraw, pad, {}};
        }
        if (code == SDL_SCANCODE_K) {
            cursor.field = SeqField::None;
            return {SeqCommand::Redraw, pad, {}};
        }
        return {};
    }
    switch (code) {
        case SDL_SCANCODE_LEFT:
            cursor.step = (cursor.step + patternSteps - 1) % patternSteps;
            return {SeqCommand::Redraw, pad, {}};
        case SDL_SCANCODE_RIGHT:
            cursor.step = (cursor.step + 1) % patternSteps;
            return {SeqCommand::Redraw, pad, {}};
        case SDL_SCANCODE_UP:
            if (cursor.row == 0) return {};
            --cursor.row;
            cursor.scroll();
            return {SeqCommand::Redraw, pad - 1, {}};
        case SDL_SCANCODE_DOWN:
            if (cursor.row + 1 == performBankSize) return {};
            ++cursor.row;
            cursor.scroll();
            return {SeqCommand::Redraw, pad + 1, {}};
        case SDL_SCANCODE_L:
            if (pattern.hasInStep(pad, cursor.absoluteStep())) return {};
            return pattern.setStep(pad, cursor.absoluteStep(), true) ? SeqOutcome{SeqCommand::PatternChanged, pad, {}}
                                                                     : SeqOutcome{SeqCommand::Redraw, pad, "PATTERN FULL"};
        case SDL_SCANCODE_K:
            // Removes the step and any recorded hit inside the same sixteenth.
            return pattern.clearStep(pad, cursor.absoluteStep()) != 0
                       ? SeqOutcome{SeqCommand::PatternChanged, pad, {}}
                       : SeqOutcome{};
        case SDL_SCANCODE_1:
        case SDL_SCANCODE_3: {
            const bool next = code == SDL_SCANCODE_3;
            if ((next && cursor.bar + 1 >= pattern.bars) || (!next && cursor.bar == 0)) {
                return {SeqCommand::Redraw, pad, pattern.bars == 1 ? "ONE BAR / SET BARS WITH X" : "NO MORE BARS"};
            }
            cursor.bar = next ? cursor.bar + 1 : cursor.bar - 1;
            return {SeqCommand::Redraw, pad, {}};
        }
        case SDL_SCANCODE_2:
        case SDL_SCANCODE_4:
            if (pattern.velocityInStep(pad, cursor.absoluteStep()) == 0) {
                return {SeqCommand::Redraw, pad, "NO HIT TO SET VELOCITY"};
            }
            return pattern.adjustVelocity(pad, cursor.absoluteStep(), code == SDL_SCANCODE_2 ? -5 : 5)
                       ? SeqOutcome{SeqCommand::PatternChanged, pad, {}}
                       : SeqOutcome{SeqCommand::Redraw, pad, "VELOCITY 1-127"};
        case SDL_SCANCODE_I:
            cursor.field = SeqField::Bpm;
            return {SeqCommand::Redraw, pad, {}};
        case SDL_SCANCODE_J: return {SeqCommand::Preview, pad, {}};
        default: return {};
    }
}

[[nodiscard]] inline SeqOutcome handlePatternOperation(SeqCursor& cursor, std::span<Pattern> patterns,
                                                       const SDL_Event& event, std::size_t active,
                                                       std::size_t pending) noexcept {
    if (event.type != SDL_KEYDOWN || (event.key.keysym.mod & KMOD_SHIFT) != 0) {
        return {};
    }
    const auto code = event.key.keysym.scancode;
    const SeqOutcome redraw{SeqCommand::Redraw, 0, {}};
    if (cursor.dialog == SeqDialog::CopyTarget) {
        const int delta = code == SDL_SCANCODE_RIGHT || code == SDL_SCANCODE_UP ? 1
                        : code == SDL_SCANCODE_LEFT || code == SDL_SCANCODE_DOWN ? -1 : 0;
        if (delta != 0) {
            cursor.copyTarget = static_cast<std::size_t>((static_cast<int>(cursor.copyTarget + maxPatterns) + delta) %
                                                         static_cast<int>(maxPatterns));
            return redraw;
        }
    }
    if (event.key.repeat != 0) {
        return {};
    }
    if (code == SDL_SCANCODE_K && cursor.dialog != SeqDialog::None) {
        cursor.dialog = SeqDialog::None;
        return redraw;
    }
    if (code != SDL_SCANCODE_L) {
        return {};
    }

    const bool copying = cursor.field == SeqField::Copy;
    if (copying && cursor.dialog == SeqDialog::None) {
        cursor.copyTarget = (cursor.pattern + 1) % maxPatterns;
        cursor.dialog = SeqDialog::CopyTarget;
        return redraw;
    }
    const auto target = copying ? cursor.copyTarget : cursor.pattern;
    if (copying && target == cursor.pattern) {
        cursor.dialog = SeqDialog::None;
        return {SeqCommand::Redraw, 0, "CHOOSE A DIFFERENT PATTERN"};
    }
    if (target == active || target == pending) {
        cursor.dialog = SeqDialog::None;
        return {SeqCommand::Redraw, 0, "STOP TRANSPORT FIRST"};
    }
    if (!copying && cursor.dialog == SeqDialog::None) {
        cursor.dialog = SeqDialog::Clear;
        return redraw;
    }
    if (cursor.dialog == SeqDialog::CopyTarget && patterns[target].count != 0) {
        cursor.dialog = SeqDialog::Replace;
        return redraw;
    }

    cursor.dialog = SeqDialog::None;
    if (copying) {
        patterns[target] = patterns[cursor.pattern];
        return {SeqCommand::Redraw, 0, "PATTERN COPIED"};
    }
    patterns[target].count = 0;
    return {SeqCommand::PatternChanged, 0, "PATTERN CLEARED"};
}

}
