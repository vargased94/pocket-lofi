#pragma once

#include "core/chop_editor.hpp"

#include <SDL.h>

#include <cstdint>
#include <string_view>

namespace pocket_lofi::ui {
// Waveform geometry shared by drawing and pointer input. Columns span x 12–306
// and markers can reach the clip end at x 308, as in the Chop mockup.
inline constexpr int chopWaveformTop = 44;
inline constexpr int chopWaveformHeight = 116;
inline constexpr int chopWaveformLeft = 12;
inline constexpr int chopWaveformSpan = 296;

enum class ChopCommand : std::uint8_t { None, Redraw, Preview, StopPreview, Assign, Exit };

struct ChopOutcome {
    ChopCommand command = ChopCommand::None;
    std::string_view status;
};

[[nodiscard]] constexpr int chopMarkerX(std::uint64_t frame, std::uint64_t frames) noexcept {
    if (frames == 0) {
        return chopWaveformLeft;
    }
    const auto clamped = frame > frames ? frames : frame;
    return chopWaveformLeft + static_cast<int>((clamped * chopWaveformSpan + frames / 2) / frames);
}

// x of a frame inside the zoomed view [viewStart, viewStart + viewLength], or -1 outside it.
[[nodiscard]] constexpr int chopMarkerX(std::uint64_t frame, std::uint64_t viewStart,
                                        std::uint64_t viewLength) noexcept {
    if (frame < viewStart || frame > viewStart + viewLength) {
        return -1;
    }
    return chopMarkerX(frame - viewStart, viewLength);
}

[[nodiscard]] constexpr std::uint64_t chopFrameAt(int x, std::uint64_t frames) noexcept {
    const int offset = x - chopWaveformLeft;
    if (offset <= 0) {
        return 0;
    }
    if (offset >= chopWaveformSpan) {
        return frames;
    }
    return (static_cast<std::uint64_t>(offset) * frames + chopWaveformSpan / 2) / chopWaveformSpan;
}

[[nodiscard]] constexpr std::string_view chopMarkStatus(ChopMark mark) noexcept {
    switch (mark) {
        case ChopMark::Start: return "START SET";
        case ChopMark::End: return "END SET";
        case ChopMark::StartAtClipEnd: return "START MUST BE BEFORE CLIP END";
        case ChopMark::EndBeforeStart: return "END MUST FOLLOW START";
        case ChopMark::Unavailable: break;
    }
    return "NO WAV ON PAD";
}

// Chop controls. Desktop keys follow the console roles: arrows are the D-pad,
// J/I/K/L are Y/X/B/A and 1/3 are L1/R1. Shift chords stay global.
//   D-pad left/right  move cursor, or target pad while assigning
//   D-pad up/down     choose step, pitch, reverse, loop, gate or choke, or target bank while assigning
//   A (L)             preview region, or confirm target
//   B (K)             stop preview, or cancel target
//   X (I)             mark next marker (start, then end)
//   Y (J)             choose target pad, or confirm target
//   L1 (1) / R1 (3)   mark start / end at the cursor
//   L2 (2) / R2 (4)   change the chosen parameter (pitch by one semitone); after
//                     ZOOM come MODE (EQUAL, 1/4, 1/8, 1/16, HITS), KEYS and TAG (ADR-038/039)
//   Select+Up/Down    undo / redo region and sound edits (Shift+arrows on desktop)
[[nodiscard]] inline ChopOutcome handleChopEvent(ChopEditor& editor, const SDL_Event& event) noexcept {
    if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
        const bool inside = event.button.x >= 7 && event.button.x < 313 &&
                            event.button.y >= chopWaveformTop &&
                            event.button.y < chopWaveformTop + chopWaveformHeight;
        if (!inside || !editor.ready() || editor.assigning()) {
            return {};
        }
        const auto frame = editor.viewStart() + chopFrameAt(event.button.x, editor.viewLength());
        return {editor.setCursor(frame) ? ChopCommand::Redraw : ChopCommand::None, {}};
    }
    if (event.type != SDL_KEYDOWN) {
        return {};
    }
    const auto code = event.key.keysym.scancode;
    if ((event.key.keysym.mod & KMOD_SHIFT) != 0) {
        // Select+Up/Down are the global undo/redo chords; other Select chords stay global.
        if (!editor.ready() || editor.assigning() || event.key.repeat != 0 ||
            (code != SDL_SCANCODE_UP && code != SDL_SCANCODE_DOWN)) {
            return {};
        }
        const bool undo = code == SDL_SCANCODE_UP;
        const bool done = undo ? editor.undo() : editor.redo();
        return {ChopCommand::Redraw, done ? (undo ? "UNDO" : "REDO") : (undo ? "NOTHING TO UNDO" : "NOTHING TO REDO")};
    }
    const bool repeat = event.key.repeat != 0;
    const bool arrow = code == SDL_SCANCODE_LEFT || code == SDL_SCANCODE_RIGHT ||
                       code == SDL_SCANCODE_UP || code == SDL_SCANCODE_DOWN;
    const bool pitchKey = code == SDL_SCANCODE_2 || code == SDL_SCANCODE_4;
    if (repeat && !arrow) {
        return {};
    }
    const auto redraw = [](bool changed, std::string_view status = {}) {
        return ChopOutcome{changed || !status.empty() ? ChopCommand::Redraw : ChopCommand::None, status};
    };
    if (!editor.ready()) {
        if (code == SDL_SCANCODE_K) {
            return {ChopCommand::Exit, {}};
        }
        const bool action = code == SDL_SCANCODE_L || code == SDL_SCANCODE_I || code == SDL_SCANCODE_J ||
                            code == SDL_SCANCODE_1 || code == SDL_SCANCODE_3 || pitchKey;
        return action ? ChopOutcome{ChopCommand::Redraw, "NO WAV ON PAD"} : ChopOutcome{};
    }
    if (editor.assigning()) {
        switch (code) {
            case SDL_SCANCODE_LEFT: return redraw(editor.moveTarget(-1));
            case SDL_SCANCODE_RIGHT: return redraw(editor.moveTarget(1));
            case SDL_SCANCODE_UP: return redraw(editor.moveTarget(-static_cast<int>(performBankSize)));
            case SDL_SCANCODE_DOWN: return redraw(editor.moveTarget(static_cast<int>(performBankSize)));
            case SDL_SCANCODE_L:
            case SDL_SCANCODE_J: return {ChopCommand::Assign, {}};
            case SDL_SCANCODE_K:
                editor.cancelAssign();
                return redraw(true, "ASSIGN CANCELLED");
            default: return {};
        }
    }
    switch (code) {
        case SDL_SCANCODE_LEFT: return redraw(editor.moveCursor(-1));
        case SDL_SCANCODE_RIGHT: return redraw(editor.moveCursor(1));
        case SDL_SCANCODE_UP: return redraw(editor.selectParameter(-1));
        case SDL_SCANCODE_DOWN: return redraw(editor.selectParameter(1));
        case SDL_SCANCODE_I: return redraw(true, chopMarkStatus(editor.mark()));
        case SDL_SCANCODE_1: return redraw(true, chopMarkStatus(editor.markStart()));
        case SDL_SCANCODE_3: return redraw(true, chopMarkStatus(editor.markEnd()));
        case SDL_SCANCODE_2:
        case SDL_SCANCODE_4: {
            const bool changed = editor.adjust(code == SDL_SCANCODE_2 ? -1 : 1);
            if (changed) {
                return redraw(true);
            }
            switch (editor.parameter()) {
                case ChopParam::Pitch: return redraw(true, "PITCH LIMIT 24 SEMITONES");
                case ChopParam::Choke: return redraw(true, "CHOKE GROUPS OFF AND 1-16");
                case ChopParam::Slices: return redraw(true, "SLICES 1-16");
                case ChopParam::Zoom: return redraw(true, "ZOOM 1X-16X");
                case ChopParam::Color: return redraw(true, "TAG OFF AND 1-6");
                default: return redraw(true, "STEP LIMIT");
            }
        }
        case SDL_SCANCODE_L: return {ChopCommand::Preview, {}};
        case SDL_SCANCODE_K: return {ChopCommand::StopPreview, {}};
        case SDL_SCANCODE_J: return redraw(editor.beginAssign());
        default: return {};
    }
}
}
