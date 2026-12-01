#include "ui/fx_input.hpp"
#include "ui/workspace_controller.hpp"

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

std::size_t rowOf(MasterFxParam param) {
    for (std::size_t row = 0; row < fxRows.size(); ++row) {
        if (fxRows[row].param == param) {
            return row;
        }
    }
    return fxRows.size();
}

bool navigationAndEditing() {
    FxCursor cursor;
    MasterFxSettings settings;
    // Every parameter has exactly one row.
    for (std::size_t i = 0; i < masterFxParamCount; ++i) {
        CHECK(rowOf(static_cast<MasterFxParam>(i)) < fxRows.size());
    }
    CHECK(fxRows.size() == 20 && fxRows[0].param == MasterFxParam::Djfx &&
          fxRows.back().param == MasterFxParam::GainDb);
    CHECK(handleFxEvent(cursor, settings, key(SDL_SCANCODE_UP)) == FxCommand::Redraw &&
          cursor.row == fxRows.size() - 1 && cursor.firstRow == fxRows.size() - fxVisibleRows); // wraps, scrolls
    CHECK(handleFxEvent(cursor, settings, key(SDL_SCANCODE_DOWN)) == FxCommand::Redraw && cursor.row == 0 &&
          cursor.firstRow == 0);
    // Walking down keeps the cursor inside the visible window.
    for (std::size_t i = 0; i < fxRows.size(); ++i) {
        static_cast<void>(handleFxEvent(cursor, settings, key(SDL_SCANCODE_DOWN)));
        CHECK(cursor.row >= cursor.firstRow && cursor.row < cursor.firstRow + fxVisibleRows);
    }
    CHECK(cursor.row == 0 && settings == MasterFxSettings{});

    cursor.row = rowOf(MasterFxParam::Cutoff);
    CHECK(handleFxEvent(cursor, settings, key(SDL_SCANCODE_RIGHT)) == FxCommand::Redraw &&
          settings.cutoff == maxFxCutoff); // already at the top: clamped, unchanged
    CHECK(handleFxEvent(cursor, settings, key(SDL_SCANCODE_LEFT)) == FxCommand::Changed && settings.cutoff == 99);
    CHECK(handleFxEvent(cursor, settings, key(SDL_SCANCODE_2)) == FxCommand::Changed && settings.cutoff == 89);
    CHECK(handleFxEvent(cursor, settings, key(SDL_SCANCODE_LEFT, false, 1)) == FxCommand::Changed &&
          settings.cutoff == 88); // arrows repeat
    CHECK(handleFxEvent(cursor, settings, key(SDL_SCANCODE_J, false, 1)) == FxCommand::None &&
          settings.cutoff == 88); // a repeated reset is ignored
    CHECK(handleFxEvent(cursor, settings, key(SDL_SCANCODE_K)) == FxCommand::None && settings.cutoff == 88);
    CHECK(handleFxEvent(cursor, settings, key(SDL_SCANCODE_J)) == FxCommand::Changed &&
          settings.cutoff == maxFxCutoff);

    cursor.row = rowOf(MasterFxParam::GainDb);
    for (int i = 0; i < 5; ++i) {
        static_cast<void>(handleFxEvent(cursor, settings, key(SDL_SCANCODE_4)));
    }
    CHECK(settings.gainDb == maxFxGainDb);
    for (int i = 0; i < 6; ++i) {
        static_cast<void>(handleFxEvent(cursor, settings, key(SDL_SCANCODE_2)));
    }
    CHECK(settings.gainDb == minFxGainDb && settings.valid());

    // Shift chords, key releases, other keys and an invalid cursor do nothing.
    const auto before = settings;
    CHECK(handleFxEvent(cursor, settings, key(SDL_SCANCODE_RIGHT, true)) == FxCommand::None);
    CHECK(handleFxEvent(cursor, settings, key(SDL_SCANCODE_RIGHT, false, 0, SDL_KEYUP)) == FxCommand::None);
    CHECK(handleFxEvent(cursor, settings, key(SDL_SCANCODE_L)) == FxCommand::None);
    cursor.row = fxRows.size();
    CHECK(handleFxEvent(cursor, settings, key(SDL_SCANCODE_RIGHT)) == FxCommand::None);
    CHECK(settings == before);
    return true;
}

bool valueText() {
    CHECK(std::string_view{fxValueText(MasterFxParam::DelayTime, 25).data()} == "250MS");
    CHECK(std::string_view{fxValueText(MasterFxParam::DelaySync, 0).data()} == "OFF");
    CHECK(std::string_view{fxValueText(MasterFxParam::DelaySync, 10).data()} == "1/4D");
    CHECK(std::string_view{fxValueText(MasterFxParam::IsoLow, -24).data()} == "KILL");
    CHECK(std::string_view{fxValueText(MasterFxParam::IsoHigh, 3).data()} == "+3DB");
    CHECK(std::string_view{fxValueText(MasterFxParam::Djfx, 5).data()} == "REVERSE");
    CHECK(std::string_view{fxValueText(MasterFxParam::DelayTime, 100).data()} == "1000MS");
    CHECK(std::string_view{fxValueText(MasterFxParam::Feedback, 90).data()} == "90%");
    CHECK(std::string_view{fxValueText(MasterFxParam::ReverbSize, 0).data()} == "0.3S");
    CHECK(std::string_view{fxValueText(MasterFxParam::ReverbSize, 100).data()} == "4.0S");
    for (const auto param : {MasterFxParam::Vinyl, MasterFxParam::Crackle, MasterFxParam::Tape,
                             MasterFxParam::Hiss, MasterFxParam::Wow, MasterFxParam::Delay, MasterFxParam::Reverb}) {
        CHECK(std::string_view{fxValueText(param, 0).data()} == "OFF");
        CHECK(std::string_view{fxValueText(param, 100).data()} == "100");
    }
    CHECK(std::string_view{fxValueText(MasterFxParam::Cutoff, 100).data()} == "OFF");
    CHECK(std::string_view{fxValueText(MasterFxParam::Cutoff, 42).data()} == "42");
    CHECK(std::string_view{fxValueText(MasterFxParam::CrushBits, 16).data()} == "OFF");
    CHECK(std::string_view{fxValueText(MasterFxParam::CrushBits, 4).data()} == "4");
    CHECK(std::string_view{fxValueText(MasterFxParam::CrushRate, 1).data()} == "OFF");
    CHECK(std::string_view{fxValueText(MasterFxParam::CrushRate, 8).data()} == "/8");
    CHECK(std::string_view{fxValueText(MasterFxParam::GainDb, 0).data()} == "+0DB");
    CHECK(std::string_view{fxValueText(MasterFxParam::GainDb, -24).data()} == "-24DB");
    return true;
}

// On the FX page the controller's Y resets the row (J) and B still goes back.
bool controllerOnFx() {
    const auto reset = workspaceControllerEvent(input::Action::North, true, false, WorkspacePage::Fx, 0);
    const auto back = workspaceControllerEvent(input::Action::South, true, false, WorkspacePage::Fx, 0);
    CHECK(reset && reset->key.keysym.scancode == SDL_SCANCODE_J);
    CHECK(back && back->key.keysym.scancode == SDL_SCANCODE_ESCAPE);
    // NV-01: Select+Right/Left open the F1/F2 links from the controller, and the
    // mapped event keeps Shift so the link shortcut, not a page key, handles it.
    const auto presets = workspaceControllerEvent(input::Action::Right, true, true, WorkspacePage::Fx, 0);
    CHECK(presets && presets->key.keysym.scancode == SDL_SCANCODE_F1 &&
          workspaceDestination(*presets, WorkspacePage::Fx) == WorkspacePage::Presets);
    const auto groove = workspaceControllerEvent(input::Action::Left, true, true, WorkspacePage::Seq, 0);
    CHECK(groove && workspaceDestination(*groove, WorkspacePage::Seq) == WorkspacePage::Groove);
    const auto record = workspaceControllerEvent(input::Action::Right, true, true, WorkspacePage::File, 0);
    CHECK(record && workspaceDestination(*record, WorkspacePage::File) == WorkspacePage::Record);
    const auto power = workspaceControllerEvent(input::Action::Down, true, true, WorkspacePage::Settings, 0);
    CHECK(power && workspaceDestination(*power, WorkspacePage::Settings) == WorkspacePage::Power);
    const auto redo = workspaceControllerEvent(input::Action::Down, true, true, WorkspacePage::Chop, 0);
    CHECK(redo && redo->key.keysym.scancode == SDL_SCANCODE_DOWN); // Chop keeps Select+Down = redo
    const auto bank = workspaceControllerEvent(input::Action::Right, true, true, WorkspacePage::Perform, 0);
    CHECK(bank && bank->key.keysym.scancode == SDL_SCANCODE_RIGHT); // Perform keeps the bank chord
    const auto menu = workspaceControllerEvent(input::Action::Menu, true, false, WorkspacePage::Fx, 0);
    CHECK(menu && menu->key.keysym.scancode == SDL_SCANCODE_ESCAPE);
    return true;
}
}

int main() {
    return navigationAndEditing() && valueText() && controllerOnFx() ? 0 : 1;
}
