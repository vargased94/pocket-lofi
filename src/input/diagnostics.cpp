#include "diagnostics.hpp"

#include <algorithm>
#include <cstdio>
#include <optional>

namespace pocket_lofi::input {
namespace {
constexpr std::array buttonKeys{
    SDL_SCANCODE_J, SDL_SCANCODE_I, SDL_SCANCODE_K, SDL_SCANCODE_L,
    SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3, SDL_SCANCODE_4,
    SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,
    SDL_SCANCODE_LSHIFT, SDL_SCANCODE_SPACE, SDL_SCANCODE_ESCAPE
};
constexpr std::array controllerButtons{
    SDL_CONTROLLER_BUTTON_Y, SDL_CONTROLLER_BUTTON_X, SDL_CONTROLLER_BUTTON_A, SDL_CONTROLLER_BUTTON_B,
    SDL_CONTROLLER_BUTTON_LEFTSHOULDER, SDL_CONTROLLER_BUTTON_INVALID,
    SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, SDL_CONTROLLER_BUTTON_INVALID,
    SDL_CONTROLLER_BUTTON_DPAD_UP, SDL_CONTROLLER_BUTTON_DPAD_DOWN,
    SDL_CONTROLLER_BUTTON_DPAD_LEFT, SDL_CONTROLLER_BUTTON_DPAD_RIGHT,
    SDL_CONTROLLER_BUTTON_BACK, SDL_CONTROLLER_BUTTON_START, SDL_CONTROLLER_BUTTON_GUIDE,
    SDL_CONTROLLER_BUTTON_LEFTSTICK, SDL_CONTROLLER_BUTTON_RIGHTSTICK
};
constexpr std::array actionNames{
    "NORTH", "WEST", "SOUTH", "EAST", "L1", "L2", "R1", "R2",
    "UP", "DOWN", "LEFT", "RIGHT", "SELECT", "START", "MENU", "L3", "R3"
};
constexpr std::array axisKeys{
    std::array{SDL_SCANCODE_A, SDL_SCANCODE_D}, std::array{SDL_SCANCODE_W, SDL_SCANCODE_S},
    std::array{SDL_SCANCODE_F, SDL_SCANCODE_H}, std::array{SDL_SCANCODE_T, SDL_SCANCODE_G}
};
constexpr auto index(Action action) { return static_cast<std::size_t>(action); }
// The four face buttons go through faceAction, so --face-buttons decides A and B (ADR-040).
constexpr std::optional<SdlFace> sdlFace(Uint8 button) {
    switch (button) {
    case SDL_CONTROLLER_BUTTON_A: return SdlFace::A;
    case SDL_CONTROLLER_BUTTON_B: return SdlFace::B;
    case SDL_CONTROLLER_BUTTON_X: return SdlFace::X;
    case SDL_CONTROLLER_BUTTON_Y: return SdlFace::Y;
    default: return std::nullopt;
    }
}
static_assert(actionNames.size() == index(Action::Count));
static_assert(controllerButtons.size() == index(Action::Count));
}

Diagnostics::Diagnostics(Profile profile, bool trace, FaceButtons face)
    : profile_(profile), trace_(trace), face_(face) {
    SDL_SetHintWithPriority(SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS, "0", SDL_HINT_OVERRIDE);
    openFirst();
}
Diagnostics::~Diagnostics() { close(); }

void Diagnostics::openFirst() {
    // Prefer a mapped device. A raw joystick remains available for identification.
    for (int device = 0; device < SDL_NumJoysticks() && !controller_; ++device) {
        if (SDL_IsGameController(device)) {
            controller_ = SDL_GameControllerOpen(device);
        }
    }
    joystick_ = controller_ ? SDL_GameControllerGetJoystick(controller_) : nullptr;
    for (int device = 0; device < SDL_NumJoysticks() && !joystick_; ++device) {
        joystick_ = SDL_JoystickOpen(device);
    }
    if (joystick_) {
        instance_ = SDL_JoystickInstanceID(joystick_);
        SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(joystick_), guid_.data(),
                                  static_cast<int>(guid_.size()));
        if (trace_) {
            std::printf("Joystick connected: %s GUID=%s mode=%s face=%s\n", name().data(), guid_.data(),
                        mapped() ? "GameController" : "raw", faceButtonsName(face_));
            if (controller_) {
                std::printf("SDL mapped: start=%d back=%d shoulders=%d/%d triggers=%d/%d sticks=%d%d/%d%d\n",
                            SDL_GameControllerHasButton(controller_, SDL_CONTROLLER_BUTTON_START),
                            SDL_GameControllerHasButton(controller_, SDL_CONTROLLER_BUTTON_BACK),
                            SDL_GameControllerHasButton(controller_, SDL_CONTROLLER_BUTTON_LEFTSHOULDER),
                            SDL_GameControllerHasButton(controller_, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER),
                            SDL_GameControllerHasAxis(controller_, SDL_CONTROLLER_AXIS_TRIGGERLEFT),
                            SDL_GameControllerHasAxis(controller_, SDL_CONTROLLER_AXIS_TRIGGERRIGHT),
                            SDL_GameControllerHasAxis(controller_, SDL_CONTROLLER_AXIS_LEFTX),
                            SDL_GameControllerHasAxis(controller_, SDL_CONTROLLER_AXIS_LEFTY),
                            SDL_GameControllerHasAxis(controller_, SDL_CONTROLLER_AXIS_RIGHTX),
                            SDL_GameControllerHasAxis(controller_, SDL_CONTROLLER_AXIS_RIGHTY));
            }
        }
    }
}

std::string_view Diagnostics::name() const {
    const char* value = joystick_ ? SDL_JoystickName(joystick_) : nullptr;
    return value ? value : (joystick_ ? "UNKNOWN" : "KEYBOARD");
}

void Diagnostics::close() {
    if (controller_) {
        SDL_GameControllerClose(controller_);
    } else if (joystick_) {
        SDL_JoystickClose(joystick_);
    }
    controller_ = nullptr;
    joystick_ = nullptr;
    instance_ = -1;
    guid_.fill(0);
    rawEvent_.fill(0);
    rawButtons_.fill(false);
    controllerActions_.fill(false);
    axes_.fill(0);
}

bool Diagnostics::active(Action action) const { return actions_[index(action)]; }
Release Diagnostics::lastRelease(Action action) const { return releases_[index(action)]; }

bool Diagnostics::keyboardAction(std::size_t i) const {
    return (i < buttonKeys.size() && keys_[buttonKeys[i]]) ||
           (i == index(Action::Select) && keys_[SDL_SCANCODE_RSHIFT]);
}

void Diagnostics::updateActions(Uint32 timestamp, bool cancelled) {
    for (std::size_t i = 0; i < actions_.size(); ++i) {
        const bool pressed = keyboardAction(i) || controllerActions_[i];
        if (actions_[i] == pressed) {
            continue;
        }
        actions_[i] = pressed;
        if (pressed) {
            pressedAt_[i] = timestamp;
        } else {
            releases_[i] = cancelled ? Release::Cancelled :
                classifyRelease(timestamp - pressedAt_[i], profile_.holdMilliseconds);
        }
        const char* transition = pressed ? "DOWN" :
            (releases_[i] == Release::Cancelled ? "CANCEL" :
             releases_[i] == Release::Long ? "LONG UP" : "SHORT UP");
        std::snprintf(actionEvent_.data(), actionEvent_.size(), "%s %s", actionNames[i], transition);
        if (trace_) std::puts(actionEvent_.data());
    }
}

int Diagnostics::axis(std::size_t i) const {
    if (i >= axes_.size()) {
        return 0;
    }
    const auto [negative, positive] = axisKeys[i];
    if (keys_[negative] || keys_[positive]) {
        return (keys_[positive] - keys_[negative]) * 32767;
    }
    const int deadzone = profile_.deadzonePercent * 32767 / 100;
    return axes_[i] >= -deadzone && axes_[i] <= deadzone ? 0 : axes_[i];
}

bool Diagnostics::handle(const SDL_Event& event) {
    const auto timestamp = event.common.timestamp;
    switch (event.type) {
    case SDL_WINDOWEVENT:
        if (event.window.event != SDL_WINDOWEVENT_FOCUS_LOST) {
            return false;
        }
        keys_.fill(false);
        updateActions(timestamp, true);
        return true;
    case SDL_KEYDOWN:
    case SDL_KEYUP: {
        const auto key = event.key.keysym.scancode;
        if (event.key.repeat || key <= SDL_SCANCODE_UNKNOWN || key >= SDL_NUM_SCANCODES) {
            return false;
        }
        keys_[key] = event.type == SDL_KEYDOWN;
        updateActions(timestamp, false);
        return true;
    }
    case SDL_JOYDEVICEADDED:
        if (!joystick_ || (!mapped() && SDL_IsGameController(event.jdevice.which))) {
            close();
            openFirst();
            return true;
        }
        return false;
    case SDL_JOYDEVICEREMOVED:
        if (joystick_ && event.jdevice.which == instance_) {
            if (trace_) std::printf("Joystick disconnected: %s GUID=%s\n", name().data(), guid_.data());
            close();
            updateActions(timestamp, true);
            openFirst();
            return true;
        }
        return false;
    case SDL_CONTROLLERBUTTONDOWN:
    case SDL_CONTROLLERBUTTONUP: {
        if (!mapped() || !SDL_JoystickGetAttached(joystick_) || event.cbutton.which != instance_) {
            return false;
        }
        const auto match = std::find(controllerButtons.begin(), controllerButtons.end(), event.cbutton.button);
        if (match == controllerButtons.end()) {
            return false;
        }
        const auto face = sdlFace(event.cbutton.button);
        const auto action = face ? index(faceAction(*face, face_))
                                 : static_cast<std::size_t>(match - controllerButtons.begin());
        controllerActions_[action] = event.type == SDL_CONTROLLERBUTTONDOWN;
        updateActions(timestamp, false);
        return true;
    }
    case SDL_CONTROLLERAXISMOTION:
        if (!mapped() || !SDL_JoystickGetAttached(joystick_) || event.caxis.which != instance_) {
            return false;
        }
        if (event.caxis.axis < axes_.size()) {
            axes_[event.caxis.axis] = event.caxis.value;
        } else if (event.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT ||
                   event.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) {
            const auto action = event.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT ? Action::L2 : Action::R2;
            controllerActions_[index(action)] = event.caxis.value >= 16384;
            updateActions(timestamp, false);
        }
        return true;
    case SDL_JOYBUTTONDOWN:
    case SDL_JOYBUTTONUP:
        if (joystick_ && event.jbutton.which == instance_) {
            rawButtons_[event.jbutton.button] = event.type == SDL_JOYBUTTONDOWN;
            std::snprintf(rawEvent_.data(), rawEvent_.size(), "BUTTON %u %s",
                          static_cast<unsigned>(event.jbutton.button),
                          event.type == SDL_JOYBUTTONDOWN ? "DOWN" : "UP");
            if (trace_) std::puts(rawEvent_.data());
            return true;
        }
        return false;
    case SDL_JOYAXISMOTION:
        if (joystick_ && event.jaxis.which == instance_) {
            std::snprintf(rawEvent_.data(), rawEvent_.size(), "AXIS %u %d",
                          static_cast<unsigned>(event.jaxis.axis), event.jaxis.value);
            return true;
        }
        return false;
    case SDL_JOYHATMOTION:
        if (joystick_ && event.jhat.which == instance_) {
            std::snprintf(rawEvent_.data(), rawEvent_.size(), "HAT %u %02X",
                          static_cast<unsigned>(event.jhat.hat), static_cast<unsigned>(event.jhat.value));
            if (trace_) std::puts(rawEvent_.data());
            return true;
        }
        return false;
    default:
        return false;
    }
}
}
