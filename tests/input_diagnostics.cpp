#include "input/diagnostics.hpp"

#include <cstdio>

namespace {
using pocket_lofi::input::Action;
using pocket_lofi::input::Release;
bool key(pocket_lofi::input::Diagnostics& input, Uint32 type, SDL_Scancode code, Uint32 timestamp = 0, Uint8 repeat = 0) {
    SDL_Event event{};
    event.type = type;
    event.key.keysym.scancode = code;
    event.key.repeat = repeat;
    event.key.timestamp = timestamp;
    return input.handle(event);
}

void drain(pocket_lofi::input::Diagnostics& input) {
    SDL_Event event{};
    while (SDL_PollEvent(&event) == 1) {
        input.handle(event);
    }
}

bool keyboard(pocket_lofi::input::Diagnostics& input) {
    if (!key(input, SDL_KEYDOWN, SDL_SCANCODE_1, 100) ||
        !key(input, SDL_KEYDOWN, SDL_SCANCODE_J, 101) ||
        !input.active(Action::L1) || !input.active(Action::North) ||
        key(input, SDL_KEYDOWN, SDL_SCANCODE_J, 110, 1) ||
        !key(input, SDL_KEYUP, SDL_SCANCODE_J, 299) ||
        !input.active(Action::L1) || input.active(Action::North) ||
        input.lastRelease(Action::North) != Release::Short ||
        !key(input, SDL_KEYUP, SDL_SCANCODE_1, 300) ||
        input.lastRelease(Action::L1) != Release::Long ||
        !key(input, SDL_KEYDOWN, SDL_SCANCODE_1, 400) ||
        !key(input, SDL_KEYDOWN, SDL_SCANCODE_W) || input.axis(1) != -32767 ||
        !key(input, SDL_KEYDOWN, SDL_SCANCODE_S) || input.axis(1) != 0 ||
        !key(input, SDL_KEYUP, SDL_SCANCODE_W) || input.axis(1) != 32767) {
        return false;
    }
    SDL_Event lostFocus{};
    lostFocus.type = SDL_WINDOWEVENT;
    lostFocus.window.event = SDL_WINDOWEVENT_FOCUS_LOST;
    return input.handle(lostFocus) && !input.active(Action::L1) && input.axis(1) == 0 &&
           input.lastRelease(Action::L1) == Release::Cancelled;
}

bool joystick(pocket_lofi::input::Diagnostics& input) {
    const int index = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER,
                                                SDL_CONTROLLER_AXIS_MAX, SDL_CONTROLLER_BUTTON_MAX, 0);
    if (index < 0) {
        return false;
    }
    drain(input);
    SDL_Joystick* device = SDL_JoystickOpen(index);
    if (!device) {
        return false;
    }
    bool ok = input.connected() && input.mapped() && !input.guid().empty() &&
              SDL_JoystickSetVirtualButton(device, SDL_CONTROLLER_BUTTON_Y, 1) == 0 &&
              SDL_JoystickSetVirtualButton(device, SDL_CONTROLLER_BUTTON_LEFTSHOULDER, 1) == 0 &&
              SDL_JoystickSetVirtualButton(device, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, 1) == 0 &&
              SDL_JoystickSetVirtualButton(device, SDL_CONTROLLER_BUTTON_BACK, 1) == 0 &&
              SDL_JoystickSetVirtualButton(device, SDL_CONTROLLER_BUTTON_START, 1) == 0 &&
              SDL_JoystickSetVirtualAxis(device, SDL_CONTROLLER_AXIS_LEFTX, -32768) == 0 &&
              SDL_JoystickSetVirtualAxis(device, SDL_CONTROLLER_AXIS_LEFTY, 3932) == 0 &&
              SDL_JoystickSetVirtualAxis(device, SDL_CONTROLLER_AXIS_RIGHTX, 32767) == 0 &&
              SDL_JoystickSetVirtualAxis(device, SDL_CONTROLLER_AXIS_RIGHTY, -12000) == 0 &&
              SDL_JoystickSetVirtualAxis(device, SDL_CONTROLLER_AXIS_TRIGGERLEFT, 32767) == 0 &&
              SDL_JoystickSetVirtualAxis(device, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 32767) == 0;
    drain(input);
    ok = ok && input.active(Action::North) && input.active(Action::L1) &&
         input.active(Action::R1) && input.active(Action::L2) && input.active(Action::R2) &&
         input.active(Action::Select) && input.active(Action::Start) &&
         input.axis(0) == -32768 && input.axis(1) == 0 &&
         input.axis(2) == 32767 && input.axis(3) == -12000;

    ok = key(input, SDL_KEYDOWN, SDL_SCANCODE_J) && ok;
    ok = (SDL_JoystickSetVirtualButton(device, SDL_CONTROLLER_BUTTON_Y, 0) == 0) && ok;
    ok = (SDL_JoystickSetVirtualAxis(device, SDL_CONTROLLER_AXIS_LEFTY, 3933) == 0) && ok;
    drain(input);
    ok = ok && input.active(Action::North) && input.active(Action::L1) && input.axis(1) == 3933;
    ok = key(input, SDL_KEYUP, SDL_SCANCODE_J) && !input.active(Action::North) && ok;

    SDL_JoystickClose(device);
    ok = (SDL_JoystickDetachVirtual(index) == 0) && ok;
    drain(input);
    return ok && !input.connected() && !input.active(Action::L1) &&
           !input.active(Action::Select) && input.axis(0) == 0 && input.axis(1) == 0 &&
           input.lastRelease(Action::L1) == Release::Cancelled;
}
}

// ADR-040: only A and B change with the mode; the inverse returns the same button.
using pocket_lofi::input::FaceButtons;
using pocket_lofi::input::SdlFace;
using pocket_lofi::input::faceAction;
using pocket_lofi::input::faceButton;
static_assert(faceAction(SdlFace::A, FaceButtons::Positions) == Action::South);
static_assert(faceAction(SdlFace::B, FaceButtons::Positions) == Action::East);
static_assert(faceAction(SdlFace::A, FaceButtons::Labels) == Action::East);
static_assert(faceAction(SdlFace::B, FaceButtons::Labels) == Action::South);
static_assert(faceAction(SdlFace::X, FaceButtons::Labels) == Action::West);
static_assert(faceAction(SdlFace::Y, FaceButtons::Labels) == Action::North);
static_assert(faceAction(SdlFace::X, FaceButtons::Positions) == Action::West);
static_assert(faceAction(SdlFace::Y, FaceButtons::Positions) == Action::North);
static_assert(!faceButton(Action::L1, FaceButtons::Labels));
static_assert(!pocket_lofi::input::parseFaceButtons("xbox"));
static_assert(!pocket_lofi::input::parseFaceButtons(""));
static_assert(pocket_lofi::input::parseFaceButtons("labels") == FaceButtons::Labels);
static_assert(pocket_lofi::input::parseFaceButtons("positions") == FaceButtons::Positions);
constexpr bool roundTrip() {
    for (const auto mode : {FaceButtons::Positions, FaceButtons::Labels}) {
        for (const auto button : {SdlFace::A, SdlFace::B, SdlFace::X, SdlFace::Y}) {
            if (faceButton(faceAction(button, mode), mode) != button) return false;
        }
    }
    return true;
}
static_assert(roundTrip());

// A real SDL event through the adapter: with labels, SDL A is the app's A (East).
bool faceButtons(FaceButtons mode) {
    pocket_lofi::input::Diagnostics input{{"test", 12, 200}, false, mode};
    const int index = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER,
                                                SDL_CONTROLLER_AXIS_MAX, SDL_CONTROLLER_BUTTON_MAX, 0);
    if (index < 0) {
        return false;
    }
    drain(input);
    SDL_Joystick* device = SDL_JoystickOpen(index);
    if (!device) {
        return false;
    }
    const bool labels = mode == FaceButtons::Labels;
    bool ok = input.mapped() && input.faceButtons() == mode &&
              SDL_JoystickSetVirtualButton(device, SDL_CONTROLLER_BUTTON_A, 1) == 0;
    drain(input);
    ok = ok && input.active(labels ? Action::East : Action::South) &&
         !input.active(labels ? Action::South : Action::East);
    ok = (SDL_JoystickSetVirtualButton(device, SDL_CONTROLLER_BUTTON_A, 0) == 0) && ok;
    ok = (SDL_JoystickSetVirtualButton(device, SDL_CONTROLLER_BUTTON_B, 1) == 0) && ok;
    ok = (SDL_JoystickSetVirtualButton(device, SDL_CONTROLLER_BUTTON_X, 1) == 0) && ok;
    drain(input);
    ok = ok && input.active(labels ? Action::South : Action::East) &&
         !input.active(labels ? Action::East : Action::South) && input.active(Action::West);
    SDL_JoystickClose(device);
    ok = (SDL_JoystickDetachVirtual(index) == 0) && ok;
    drain(input);
    return ok && !input.active(Action::East) && !input.active(Action::South);
}

int main() {
    SDL_SetMainReady();
    // Keep the virtual device deterministic even when a real controller is plugged in.
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI, "0");
    SDL_SetHint(SDL_HINT_JOYSTICK_IOKIT, "0");
    SDL_SetHint(SDL_HINT_JOYSTICK_MFI, "0");
    if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) != 0) {
        std::fprintf(stderr, "SDL init: %s\n", SDL_GetError());
        return 1;
    }
    bool passed = false;
    {
        pocket_lofi::input::Diagnostics input{{"test", 12, 200}};
        const bool keysPassed = keyboard(input);
        const bool devicePassed = joystick(input);
        if (!keysPassed || !devicePassed) {
            std::fprintf(stderr, "Input diagnostics: keyboard=%d joystick=%d (%s)\n",
                         keysPassed, devicePassed, SDL_GetError());
        }
        passed = keysPassed && devicePassed;
    }
    for (const auto mode : {FaceButtons::Positions, FaceButtons::Labels}) {
        if (!faceButtons(mode)) {
            std::fprintf(stderr, "Input diagnostics: face buttons %s failed (%s)\n",
                         pocket_lofi::input::faceButtonsName(mode), SDL_GetError());
            passed = false;
        }
    }
    SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
    return passed ? 0 : 1;
}
