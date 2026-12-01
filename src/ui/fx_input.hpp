#pragma once

#include "core/master_fx.hpp"

#include <SDL.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstddef>
#include <string_view>

namespace pocket_lofi::ui {

// Rows of the FX page, in the order of the master chain (FX-01).
struct FxRow {
    MasterFxParam param;
    std::string_view name;
};
inline constexpr std::array<FxRow, masterFxParamCount> fxRows{
    FxRow{MasterFxParam::Djfx, "DJFX"},
    FxRow{MasterFxParam::Delay, "DELAY"}, FxRow{MasterFxParam::DelayTime, "TIME"},
    FxRow{MasterFxParam::DelaySync, "SYNC"}, FxRow{MasterFxParam::Feedback, "FDBK"}, FxRow{MasterFxParam::Reverb, "VERB"},
    FxRow{MasterFxParam::ReverbSize, "SIZE"}, FxRow{MasterFxParam::Vinyl, "VINYL"}, FxRow{MasterFxParam::Crackle, "CRACKLE"},
    FxRow{MasterFxParam::Tape, "TAPE"}, FxRow{MasterFxParam::Hiss, "HISS"}, FxRow{MasterFxParam::Wow, "WOW"},
    FxRow{MasterFxParam::CrushBits, "BITS"}, FxRow{MasterFxParam::CrushRate, "RATE"},
    FxRow{MasterFxParam::Cutoff, "CUTOFF"}, FxRow{MasterFxParam::Resonance, "RESO"},
    FxRow{MasterFxParam::IsoLow, "ISO LO"}, FxRow{MasterFxParam::IsoMid, "ISO MID"},
    FxRow{MasterFxParam::IsoHigh, "ISO HI"}, FxRow{MasterFxParam::GainDb, "GAIN"}};
inline constexpr std::size_t fxVisibleRows = 6;

struct FxCursor {
    std::size_t row = 0;
    std::size_t firstRow = 0; // first visible row

    void scroll() noexcept {
        if (row < firstRow) {
            firstRow = row;
        } else if (row >= firstRow + fxVisibleRows) {
            firstRow = row - fxVisibleRows + 1;
        }
    }
};

enum class FxCommand : std::uint8_t { None, Redraw, Changed };

// FX controls (INPUT_UI roles; desktop keys in brackets). Shift chords stay global.
//   D-pad up/down     select a row            left/right  value -1 / +1
//   L2/R2 [2/4]       value -10 / +10         Y [J]       reset the row (off)
// B stays the workspace back button on this page.
[[nodiscard]] inline FxCommand handleFxEvent(FxCursor& cursor, MasterFxSettings& settings,
                                             const SDL_Event& event) noexcept {
    if (event.type != SDL_KEYDOWN || (event.key.keysym.mod & KMOD_SHIFT) != 0 ||
        cursor.row >= fxRows.size()) {
        return FxCommand::None;
    }
    const auto code = event.key.keysym.scancode;
    const auto param = fxRows[cursor.row].param;
    const int value = settings.get(param);
    int next = value;
    switch (code) {
    case SDL_SCANCODE_UP:
        cursor.row = cursor.row == 0 ? fxRows.size() - 1 : cursor.row - 1;
        cursor.scroll();
        return FxCommand::Redraw;
    case SDL_SCANCODE_DOWN:
        cursor.row = cursor.row + 1 == fxRows.size() ? 0 : cursor.row + 1;
        cursor.scroll();
        return FxCommand::Redraw;
    case SDL_SCANCODE_LEFT: next = value - 1; break;
    case SDL_SCANCODE_RIGHT: next = value + 1; break;
    case SDL_SCANCODE_2: next = value - 10; break;
    case SDL_SCANCODE_4: next = value + 10; break;
    case SDL_SCANCODE_J:
        if (event.key.repeat != 0) {
            return FxCommand::None;
        }
        next = MasterFxSettings::defaultValue(param);
        break;
    default: return FxCommand::None;
    }
    next = std::clamp(next, MasterFxSettings::minimum(param), MasterFxSettings::maximum(param));
    if (next == value) {
        return FxCommand::Redraw;
    }
    return settings.set(param, next) ? FxCommand::Changed : FxCommand::None;
}

// Value text for a row: "OFF" at the bypass value of the filter and crusher.
[[nodiscard]] inline std::array<char, 12> fxValueText(MasterFxParam param, int value) noexcept {
    std::array<char, 12> text{};
    if (param == MasterFxParam::DelaySync && value >= 0 && value <= maxFxSync) {
        SDL_snprintf(text.data(), text.size(), "%s", fxSyncNames[static_cast<std::size_t>(value)].data());
        return text;
    }
    if (param == MasterFxParam::Djfx && value >= 0 && value <= maxFxDjfx) {
        SDL_snprintf(text.data(), text.size(), "%s", djfxNames[static_cast<std::size_t>(value)].data());
        return text;
    }
    if (param == MasterFxParam::IsoLow || param == MasterFxParam::IsoMid || param == MasterFxParam::IsoHigh) {
        if (value <= minFxIsolator) {
            SDL_snprintf(text.data(), text.size(), "KILL");
        } else {
            SDL_snprintf(text.data(), text.size(), value > 0 ? "+%dDB" : "%dDB", value);
        }
        return text;
    }
    const bool amount = param == MasterFxParam::Vinyl || param == MasterFxParam::Crackle ||
                        param == MasterFxParam::Tape || param == MasterFxParam::Hiss || param == MasterFxParam::Wow ||
                        param == MasterFxParam::Delay || param == MasterFxParam::Reverb;
    const bool off = (amount && value == 0) || (param == MasterFxParam::Cutoff && value == maxFxCutoff) ||
                     (param == MasterFxParam::CrushBits && value == maxFxCrushBits) ||
                     (param == MasterFxParam::CrushRate && value == minFxCrushRate);
    if (off) {
        SDL_snprintf(text.data(), text.size(), "OFF");
    } else if (param == MasterFxParam::DelayTime) {
        SDL_snprintf(text.data(), text.size(), "%dMS", value * 10);
    } else if (param == MasterFxParam::Feedback) {
        SDL_snprintf(text.data(), text.size(), "%d%%", value);
    } else if (param == MasterFxParam::ReverbSize) {
        SDL_snprintf(text.data(), text.size(), "%.1fS", static_cast<double>(fxReverbSeconds(value)));
    } else if (param == MasterFxParam::GainDb) {
        SDL_snprintf(text.data(), text.size(), "%+dDB", value);
    } else if (param == MasterFxParam::CrushRate) {
        SDL_snprintf(text.data(), text.size(), "/%d", value);
    } else {
        SDL_snprintf(text.data(), text.size(), "%d", value);
    }
    return text;
}

} // namespace pocket_lofi::ui
