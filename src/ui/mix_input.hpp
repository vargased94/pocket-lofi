#pragma once

#include "core/mixer.hpp"

#include <SDL.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace pocket_lofi::ui {

// MIX page (MX-01, ADR-031): the 16 pads of one bank, eight visible rows, and the
// field the arrows and L2/R2 edit.
inline constexpr std::size_t mixVisibleRows = 8;
inline constexpr int mixPanStep = 5;         // fine
inline constexpr int mixPanCoarse = 25;
inline constexpr int mixVolumeCoarse = 6;    // dB
inline constexpr int mixCutCoarse = 3;       // steps of padLowCuts

enum class MixField : std::uint8_t { Volume, Pan, Cut, Bus };
inline constexpr std::size_t mixFieldCount = 4;
// The fifth view (after banks A..D) edits buses A..C (ADR-033).
inline constexpr std::size_t mixBusView = performBankCount;
enum class MixBusField : std::uint8_t { Volume, Filter, Drive, Duck };
inline constexpr std::size_t mixBusFieldCount = 4;
inline constexpr int mixBusCoarse = 10; // filter and drive steps for L2/R2
inline constexpr int mixDuckStep = 10;  // ducking depth, percent (ADR-039)
// The buses view has one more row after A..C: the sidechain key pad and release.
inline constexpr std::size_t mixSidechainRow = mixerBusCount;
inline constexpr std::size_t mixBusRows = mixerBusCount + 1;

struct MixCursor {
    std::size_t bank = 0;     // A..D, or mixBusView
    std::size_t row = 0;      // pad inside the bank, or bus 0..2
    std::size_t firstRow = 0; // first visible row
    MixField field = MixField::Volume;
    MixBusField busField = MixBusField::Volume;

    [[nodiscard]] bool buses() const noexcept { return bank == mixBusView; }
    [[nodiscard]] std::size_t pad() const noexcept { return bank * performBankSize + row; }
    void scroll() noexcept {
        if (row < firstRow) {
            firstRow = row;
        } else if (row >= firstRow + mixVisibleRows) {
            firstRow = row - mixVisibleRows + 1;
        }
    }
};

enum class MixCommand : std::uint8_t { None, Redraw, Changed };

// MIX controls (INPUT_UI roles; desktop keys in brackets). Shift chords stay global.
//   D-pad up/down      select a pad            left/right  field fine -/+
//   L2/R2 [2/4]        field coarse -/+        Y [J]       next field: VOL, PAN, CUT, BUS
// In the buses view (fifth L1/R1 view) the fields are VOL, FILTER and DRIVE.
//   A [L] mute         X [I] solo              L1/R1 [1/3] previous / next bank      B back
// Buses also have DUCK (depth in steps of 10%); the SIDECHAIN row sets the key pad
// (left/right one pad, L2/R2 one bank; OFF before A01) and, after Y, the release.
// Fine/coarse: volume 1/6 dB, pan 5/25, low cut 1/3 steps.
[[nodiscard]] inline MixCommand handleMixEvent(MixCursor& cursor, MixerSettings& settings,
                                               const SDL_Event& event) noexcept {
    if (event.type != SDL_KEYDOWN || (event.key.keysym.mod & KMOD_SHIFT) != 0 || cursor.bank > mixBusView ||
        cursor.row >= (cursor.buses() ? mixBusRows : performBankSize)) {
        return MixCommand::None;
    }
    const auto code = event.key.keysym.scancode;
    const bool repeat = event.key.repeat != 0;
    if (code == SDL_SCANCODE_1 || code == SDL_SCANCODE_3) {
        if (repeat) {
            return MixCommand::None;
        }
        cursor.bank = (cursor.bank + (code == SDL_SCANCODE_1 ? mixBusView : 1)) % (mixBusView + 1);
        cursor.row = std::min(cursor.row, (cursor.buses() ? mixBusRows : performBankSize) - 1);
        cursor.scroll();
        return MixCommand::Redraw;
    }
    if (cursor.buses() && cursor.row == mixSidechainRow) {
        const int direction = code == SDL_SCANCODE_LEFT || code == SDL_SCANCODE_2 ? -1 : 1;
        const bool coarse = code == SDL_SCANCODE_2 || code == SDL_SCANCODE_4;
        const auto key = settings.duckKey;
        const auto release = settings.duckRelease;
        switch (code) {
        case SDL_SCANCODE_UP:
        case SDL_SCANCODE_DOWN:
            cursor.row = code == SDL_SCANCODE_UP ? cursor.row - 1 : 0;
            return MixCommand::Redraw;
        case SDL_SCANCODE_J:
            if (repeat) {
                return MixCommand::None;
            }
            cursor.busField = cursor.busField == MixBusField::Filter ? MixBusField::Volume : MixBusField::Filter;
            return MixCommand::Redraw;
        case SDL_SCANCODE_LEFT:
        case SDL_SCANCODE_RIGHT:
        case SDL_SCANCODE_2:
        case SDL_SCANCODE_4:
            if (cursor.busField == MixBusField::Filter) {
                const int index = std::clamp(duckReleaseIndex(settings.duckRelease) + direction, 0,
                                             static_cast<int>(duckReleases.size()) - 1);
                settings.duckRelease = duckReleases[static_cast<std::size_t>(index)];
            } else {
                settings.duckKey = std::clamp(settings.duckKey + direction * (coarse ? static_cast<int>(performBankSize) : 1),
                                              noDuckKey, static_cast<int>(performPadCount) - 1);
            }
            break;
        default: return MixCommand::None;
        }
        return key == settings.duckKey && release == settings.duckRelease ? MixCommand::Redraw : MixCommand::Changed;
    }
    if (cursor.buses()) {
        auto& bus = settings.buses[cursor.row];
        const auto busBefore = bus;
        const bool coarse = code == SDL_SCANCODE_2 || code == SDL_SCANCODE_4;
        const int direction = code == SDL_SCANCODE_LEFT || code == SDL_SCANCODE_2 ? -1 : 1;
        switch (code) {
        case SDL_SCANCODE_UP:
        case SDL_SCANCODE_DOWN:
            cursor.row = (cursor.row + (code == SDL_SCANCODE_UP ? mixBusRows - 1 : 1)) % mixBusRows;
            return MixCommand::Redraw;
        case SDL_SCANCODE_J:
            if (repeat) {
                return MixCommand::None;
            }
            cursor.busField = static_cast<MixBusField>((static_cast<std::size_t>(cursor.busField) + 1) %
                                                       mixBusFieldCount);
            return MixCommand::Redraw;
        case SDL_SCANCODE_L:
            if (repeat) {
                return MixCommand::None;
            }
            bus.mute = !bus.mute;
            break;
        case SDL_SCANCODE_LEFT:
        case SDL_SCANCODE_RIGHT:
        case SDL_SCANCODE_2:
        case SDL_SCANCODE_4:
            if (cursor.busField == MixBusField::Volume) {
                bus.volumeDb = std::clamp(bus.volumeDb + direction * (coarse ? mixVolumeCoarse : 1), minPadVolumeDb,
                                          maxPadVolumeDb);
            } else if (cursor.busField == MixBusField::Filter) {
                bus.filter = std::clamp(bus.filter + direction * (coarse ? mixBusCoarse : 1), 0, maxBusFilter);
            } else if (cursor.busField == MixBusField::Duck) {
                bus.duck = std::clamp(bus.duck + direction * mixDuckStep, 0, maxBusDuck);
            } else {
                bus.drive = std::clamp(bus.drive + direction * (coarse ? mixBusCoarse : 1), 0, maxBusDrive);
            }
            break;
        default: return MixCommand::None;
        }
        return bus == busBefore ? MixCommand::Redraw : MixCommand::Changed;
    }
    auto& channel = settings.pads[cursor.pad()];
    const auto before = channel;
    switch (code) {
    case SDL_SCANCODE_UP:
        cursor.row = cursor.row == 0 ? performBankSize - 1 : cursor.row - 1;
        cursor.scroll();
        return MixCommand::Redraw;
    case SDL_SCANCODE_DOWN:
        cursor.row = cursor.row + 1 == performBankSize ? 0 : cursor.row + 1;
        cursor.scroll();
        return MixCommand::Redraw;
    case SDL_SCANCODE_J:
        if (repeat) {
            return MixCommand::None;
        }
        cursor.field = static_cast<MixField>((static_cast<std::size_t>(cursor.field) + 1) % mixFieldCount);
        return MixCommand::Redraw;
    case SDL_SCANCODE_LEFT:
    case SDL_SCANCODE_RIGHT:
    case SDL_SCANCODE_2:
    case SDL_SCANCODE_4: {
        const bool coarse = code == SDL_SCANCODE_2 || code == SDL_SCANCODE_4;
        const int direction = code == SDL_SCANCODE_LEFT || code == SDL_SCANCODE_2 ? -1 : 1;
        if (cursor.field == MixField::Volume) {
            channel.volumeDb = std::clamp(channel.volumeDb + direction * (coarse ? mixVolumeCoarse : 1),
                                          minPadVolumeDb, maxPadVolumeDb);
        } else if (cursor.field == MixField::Pan) {
            channel.pan = std::clamp(channel.pan + direction * (coarse ? mixPanCoarse : mixPanStep), minPadPan,
                                     maxPadPan);
        } else if (cursor.field == MixField::Bus) {
            channel.bus = std::clamp(channel.bus + direction, 0, static_cast<int>(mixerBusCount));
        } else {
            const int index = std::clamp(lowCutIndex(channel.lowCut) + direction * (coarse ? mixCutCoarse : 1), 0,
                                         static_cast<int>(padLowCuts.size()) - 1);
            channel.lowCut = padLowCuts[static_cast<std::size_t>(index)];
        }
        break;
    }
    case SDL_SCANCODE_L:
    case SDL_SCANCODE_I:
        if (repeat) {
            return MixCommand::None;
        }
        (code == SDL_SCANCODE_L ? channel.mute : channel.solo) ^= true;
        break;
    default: return MixCommand::None;
    }
    return channel == before ? MixCommand::Redraw : MixCommand::Changed;
}

[[nodiscard]] inline std::array<char, 8> mixVolumeText(int volumeDb) noexcept {
    std::array<char, 8> text{};
    SDL_snprintf(text.data(), text.size(), volumeDb > 0 ? "+%dDB" : "%dDB", volumeDb);
    return text;
}

[[nodiscard]] inline std::string_view mixBusText(int bus) noexcept {
    constexpr std::array<std::string_view, 4> names{"-", "A", "B", "C"};
    return bus >= 0 && bus <= 3 ? names[static_cast<std::size_t>(bus)] : "?";
}

[[nodiscard]] inline std::array<char, 8> mixCutText(int hz) noexcept {
    std::array<char, 8> text{};
    if (hz == 0) {
        SDL_snprintf(text.data(), text.size(), "OFF");
    } else {
        SDL_snprintf(text.data(), text.size(), "%dHZ", hz);
    }
    return text;
}

[[nodiscard]] inline std::array<char, 8> mixPanText(int pan) noexcept {
    std::array<char, 8> text{};
    if (pan == 0) {
        SDL_snprintf(text.data(), text.size(), "C");
    } else {
        SDL_snprintf(text.data(), text.size(), "%c%d", pan < 0 ? 'L' : 'R', pan < 0 ? -pan : pan);
    }
    return text;
}

} // namespace pocket_lofi::ui
