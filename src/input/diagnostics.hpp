#pragma once

#include "actions.hpp"
#include "profiles.hpp"

#include <SDL.h>

#include <array>
#include <string_view>

namespace pocket_lofi::input {
class Diagnostics {
public:
    explicit Diagnostics(Profile profile = developmentProfile, bool trace = true,
                         FaceButtons face = FaceButtons::Positions);
    ~Diagnostics();
    Diagnostics(const Diagnostics&) = delete;
    Diagnostics& operator=(const Diagnostics&) = delete;

    bool handle(const SDL_Event& event);
    bool active(Action action) const;
    Release lastRelease(Action action) const;
    int axis(std::size_t index) const;
    bool connected() const { return joystick_ != nullptr; }
    bool mapped() const { return controller_ != nullptr; }
    FaceButtons faceButtons() const { return face_; }
    std::string_view name() const;
    std::string_view guid() const { return guid_.data(); }
    bool rawPressed(std::size_t i) const { return i < rawButtons_.size() && rawButtons_[i]; }
    std::string_view rawEvent() const { return rawEvent_.data(); }
    std::string_view actionEvent() const { return actionEvent_.data(); }

private:
    void openFirst();
    void close();
    void updateActions(Uint32 timestamp, bool cancelled);
    bool keyboardAction(std::size_t index) const;

    Profile profile_;
    bool trace_;
    FaceButtons face_;
    std::array<bool, SDL_NUM_SCANCODES> keys_{};
    std::array<bool, static_cast<std::size_t>(Action::Count)> controllerActions_{};
    std::array<bool, static_cast<std::size_t>(Action::Count)> actions_{};
    std::array<Uint32, static_cast<std::size_t>(Action::Count)> pressedAt_{};
    std::array<Release, static_cast<std::size_t>(Action::Count)> releases_{};
    std::array<int, 4> axes_{};
    std::array<bool, 256> rawButtons_{};
    std::array<char, 33> guid_{};
    std::array<char, 64> rawEvent_{};
    std::array<char, 64> actionEvent_{};
    SDL_GameController* controller_ = nullptr;
    SDL_Joystick* joystick_ = nullptr;
    SDL_JoystickID instance_ = -1;
};
}
