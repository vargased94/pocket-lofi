#include "ui/mix_input.hpp"

#include <cstdio>
#include <string_view>

namespace {
using namespace pocket_lofi;
using namespace pocket_lofi::ui;

#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition); \
            return false;                                                                \
        }                                                                                \
    } while (false)

SDL_Event key(SDL_Scancode code, bool shift = false, Uint8 repeat = 0, Uint32 type = SDL_KEYDOWN) {
    SDL_Event event{};
    event.type = type;
    event.key.keysym.scancode = code;
    event.key.keysym.mod = shift ? KMOD_SHIFT : KMOD_NONE;
    event.key.repeat = repeat;
    return event;
}

bool navigation() {
    MixCursor cursor;
    MixerSettings settings;
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_UP)) == MixCommand::Redraw && cursor.row == 15 &&
          cursor.firstRow == 15 - mixVisibleRows + 1);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_DOWN)) == MixCommand::Redraw && cursor.row == 0 &&
          cursor.firstRow == 0);
    for (std::size_t i = 0; i < performBankSize; ++i) {
        static_cast<void>(handleMixEvent(cursor, settings, key(SDL_SCANCODE_DOWN)));
        CHECK(cursor.row >= cursor.firstRow && cursor.row < cursor.firstRow + mixVisibleRows);
    }
    // Banks wrap; a held bank key does not repeat.
    // L1/R1 walk banks A..D and the BUSES view (ADR-033), and wrap.
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_1)) == MixCommand::Redraw && cursor.bank == mixBusView &&
          cursor.buses() && cursor.row < mixerBusCount);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_3)) == MixCommand::Redraw && cursor.bank == 0);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_3, false, 1)) == MixCommand::None && cursor.bank == 0);
    CHECK(settings == MixerSettings{});
    return true;
}

bool editing() {
    MixCursor cursor;
    MixerSettings settings;
    cursor.bank = 1;
    cursor.row = 2; // B03
    const auto pad = cursor.pad();
    CHECK(pad == 18 && cursor.field == MixField::Volume);
    // Volume: arrows 1 dB (they repeat), L2/R2 6 dB, both clamped.
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_LEFT)) == MixCommand::Changed &&
          settings.pads[pad].volumeDb == -1);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_2)) == MixCommand::Changed &&
          settings.pads[pad].volumeDb == -7);
    for (int i = 0; i < 20; ++i) {
        static_cast<void>(handleMixEvent(cursor, settings, key(SDL_SCANCODE_2, false, 1)));
    }
    CHECK(settings.pads[pad].volumeDb == minPadVolumeDb);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_LEFT)) == MixCommand::Redraw); // clamped
    for (int i = 0; i < 20; ++i) {
        static_cast<void>(handleMixEvent(cursor, settings, key(SDL_SCANCODE_4)));
    }
    CHECK(settings.pads[pad].volumeDb == maxPadVolumeDb);
    // Y [J] cycles VOL -> PAN -> CUT -> VOL; a held key does not cycle.
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_J)) == MixCommand::Redraw && cursor.field == MixField::Pan);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_J, false, 1)) == MixCommand::None &&
          cursor.field == MixField::Pan);
    // Pan: arrows 5, L2/R2 25.
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_LEFT)) == MixCommand::Changed &&
          settings.pads[pad].pan == -mixPanStep);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_2)) == MixCommand::Changed &&
          settings.pads[pad].pan == -mixPanStep - mixPanCoarse);
    for (int i = 0; i < 6; ++i) {
        static_cast<void>(handleMixEvent(cursor, settings, key(SDL_SCANCODE_4)));
    }
    CHECK(settings.pads[pad].pan == maxPadPan && settings.pads[pad].volumeDb == maxPadVolumeDb);
    // Low cut: arrows one step, L2/R2 three steps, within the list.
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_J)) == MixCommand::Redraw && cursor.field == MixField::Cut);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_LEFT)) == MixCommand::Redraw &&
          settings.pads[pad].lowCut == 0);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_RIGHT)) == MixCommand::Changed &&
          settings.pads[pad].lowCut == padLowCuts[1]);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_4)) == MixCommand::Changed &&
          settings.pads[pad].lowCut == padLowCuts[4]);
    for (int i = 0; i < 10; ++i) {
        static_cast<void>(handleMixEvent(cursor, settings, key(SDL_SCANCODE_4)));
    }
    CHECK(settings.pads[pad].lowCut == padLowCuts.back());
    // BUS: one step at a time over DRY, A, B, C, clamped.
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_J)) == MixCommand::Redraw && cursor.field == MixField::Bus);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_LEFT)) == MixCommand::Redraw && settings.pads[pad].bus == 0);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_4)) == MixCommand::Changed && settings.pads[pad].bus == 1);
    for (int i = 0; i < 5; ++i) {
        static_cast<void>(handleMixEvent(cursor, settings, key(SDL_SCANCODE_RIGHT)));
    }
    CHECK(settings.pads[pad].bus == 3 && std::string_view{mixBusText(3)} == "C" && std::string_view{mixBusText(0)} == "-");
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_J)) == MixCommand::Redraw &&
          cursor.field == MixField::Volume);
    // Mute and solo do not depend on the field and do not repeat.
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_L)) == MixCommand::Changed && settings.pads[pad].mute);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_L, false, 1)) == MixCommand::None &&
          settings.pads[pad].mute);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_I)) == MixCommand::Changed && settings.pads[pad].solo);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_L)) == MixCommand::Changed && !settings.pads[pad].mute);
    CHECK(settings.valid());
    // Only that pad changed.
    for (std::size_t other = 0; other < performPadCount; ++other) {
        CHECK(other == pad || settings.pads[other] == PadChannel{});
    }
    // Shift chords, releases, unrelated keys and an invalid cursor do nothing.
    const auto before = settings;
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_LEFT, true)) == MixCommand::None);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_L, false, 0, SDL_KEYUP)) == MixCommand::None);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_K)) == MixCommand::None);
    cursor.row = performBankSize;
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_RIGHT)) == MixCommand::None);
    CHECK(settings == before);
    return true;
}

bool busesView() {
    MixCursor cursor;
    MixerSettings settings;
    cursor.bank = mixBusView;
    CHECK(cursor.buses() && cursor.busField == MixBusField::Volume);
    // ADR-039: the SIDECHAIN row follows buses A-C, so UP from A wraps to it.
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_UP)) == MixCommand::Redraw &&
          cursor.row == mixSidechainRow);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_DOWN)) == MixCommand::Redraw && cursor.row == 0);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_2)) == MixCommand::Changed &&
          settings.buses[0].volumeDb == -mixVolumeCoarse);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_J)) == MixCommand::Redraw &&
          cursor.busField == MixBusField::Filter);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_RIGHT)) == MixCommand::Redraw &&
          settings.buses[0].filter == maxBusFilter); // already off at the top
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_2)) == MixCommand::Changed &&
          settings.buses[0].filter == maxBusFilter - mixBusCoarse);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_J)) == MixCommand::Redraw &&
          cursor.busField == MixBusField::Drive);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_4)) == MixCommand::Changed && settings.buses[0].drive == 10);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_L)) == MixCommand::Changed && settings.buses[0].mute);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_I)) == MixCommand::None); // no solo on buses
    CHECK(settings.valid() && settings.pads == MixerSettings{}.pads);
    // Leaving the view keeps the row within the bank.
    cursor.row = 2;
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_3)) == MixCommand::Redraw && cursor.bank == 0 &&
          cursor.row == 2);
    return true;
}

// ADR-039: the DUCK column of the buses and the SIDECHAIN row (key pad, release).
bool sidechainRow() {
    MixCursor cursor;
    MixerSettings settings;
    cursor.bank = mixBusView;
    // DUCK is the fourth bus field, in steps of 10 within 0..100.
    for (int i = 0; i < 3; ++i) {
        CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_J)) == MixCommand::Redraw);
    }
    CHECK(cursor.busField == MixBusField::Duck);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_RIGHT)) == MixCommand::Changed &&
          settings.buses[0].duck == mixDuckStep);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_LEFT)) == MixCommand::Changed && settings.buses[0].duck == 0);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_LEFT)) == MixCommand::Redraw && settings.buses[0].duck == 0);
    for (int i = 0; i < 12; ++i) {
        static_cast<void>(handleMixEvent(cursor, settings, key(SDL_SCANCODE_4)));
    }
    CHECK(settings.buses[0].duck == maxBusDuck && settings.valid());
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_J)) == MixCommand::Redraw &&
          cursor.busField == MixBusField::Volume);
    // The sidechain row: the key pad from OFF to D16, one pad or one bank at a time.
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_UP)) == MixCommand::Redraw && cursor.row == mixSidechainRow);
    CHECK(settings.duckKey == noDuckKey &&
          handleMixEvent(cursor, settings, key(SDL_SCANCODE_LEFT)) == MixCommand::Redraw);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_RIGHT)) == MixCommand::Changed && settings.duckKey == 0);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_4)) == MixCommand::Changed &&
          settings.duckKey == static_cast<int>(performBankSize));
    for (int i = 0; i < 6; ++i) {
        static_cast<void>(handleMixEvent(cursor, settings, key(SDL_SCANCODE_4)));
    }
    CHECK(settings.duckKey == static_cast<int>(performPadCount) - 1);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_2)) == MixCommand::Changed &&
          settings.duckKey == static_cast<int>(performPadCount - performBankSize) - 1);
    // Y switches to the release: the listed values, clamped at both ends.
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_J)) == MixCommand::Redraw &&
          cursor.busField == MixBusField::Filter);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_RIGHT)) == MixCommand::Changed && settings.duckRelease == 250);
    for (int i = 0; i < 10; ++i) {
        static_cast<void>(handleMixEvent(cursor, settings, key(SDL_SCANCODE_RIGHT)));
    }
    CHECK(settings.duckRelease == duckReleases.back() &&
          handleMixEvent(cursor, settings, key(SDL_SCANCODE_RIGHT)) == MixCommand::Redraw);
    for (int i = 0; i < 10; ++i) {
        static_cast<void>(handleMixEvent(cursor, settings, key(SDL_SCANCODE_2)));
    }
    CHECK(settings.duckRelease == duckReleases.front() && settings.valid() && settings.ducking());
    // L and other keys do nothing here; Shift is not ours; DOWN wraps to bus A, UP goes to C.
    const auto before = settings;
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_L)) == MixCommand::None && settings == before);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_RIGHT, true)) == MixCommand::None && settings == before);
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_DOWN)) == MixCommand::Redraw && cursor.row == 0);
    cursor.row = mixSidechainRow;
    CHECK(handleMixEvent(cursor, settings, key(SDL_SCANCODE_UP)) == MixCommand::Redraw &&
          cursor.row == mixSidechainRow - 1);
    return true;
}

bool labels() {
    CHECK(std::string_view{mixVolumeText(0).data()} == "0DB");
    CHECK(std::string_view{mixVolumeText(6).data()} == "+6DB");
    CHECK(std::string_view{mixVolumeText(-48).data()} == "-48DB");
    CHECK(std::string_view{mixPanText(0).data()} == "C");
    CHECK(std::string_view{mixPanText(-50).data()} == "L50");
    CHECK(std::string_view{mixPanText(15).data()} == "R15");
    CHECK(std::string_view{mixCutText(0).data()} == "OFF");
    CHECK(std::string_view{mixCutText(800).data()} == "800HZ");
    return true;
}
}

int main() {
    return navigation() && editing() && busesView() && sidechainRow() && labels() ? 0 : 1;
}
