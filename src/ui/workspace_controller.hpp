#pragma once

#include "input/actions.hpp"
#include "workspace_navigation.hpp"

namespace pocket_lofi::ui {

// Route normalized physical positions through the desktop workspace actions.
// Chords take priority before page-local buttons.
[[nodiscard]] inline std::optional<SDL_Event> workspaceControllerEvent(
    input::Action action, bool down, bool select, WorkspacePage page, Uint32 timestamp) noexcept {
    using input::Action;
    constexpr std::array keys{SDL_SCANCODE_J, SDL_SCANCODE_I, SDL_SCANCODE_K, SDL_SCANCODE_L,
                              SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3, SDL_SCANCODE_4,
                              SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT};
    auto code = SDL_SCANCODE_UNKNOWN;
    const auto index = static_cast<std::size_t>(action);
    if (index < keys.size()) {
        code = keys[index];
    }
    if (!select && page == WorkspacePage::Projects) {
        if (action == Action::North) code = SDL_SCANCODE_F1;
        if (action == Action::West) code = SDL_SCANCODE_F2;
    }
    // Chop, Seq and Song keep B for local stop/cancel/delete.
    if (!select && page != WorkspacePage::Perform && page != WorkspacePage::Keyboard &&
        page != WorkspacePage::Chop && page != WorkspacePage::Seq && page != WorkspacePage::Song && !isWavBrowser(page) &&
        action == Action::South) {
        code = SDL_SCANCODE_ESCAPE;
    }
    // Menu is Escape everywhere: back to the previous page, and quit from Perform.
    // It is the only quit route on a console without a keyboard.
    if (action == Action::Menu) {
        code = SDL_SCANCODE_ESCAPE;
    }
    if (!select && page == WorkspacePage::Keyboard && action == Action::Start) {
        code = SDL_SCANCODE_RETURN;
    } else if (action == Action::Start) {
        code = SDL_SCANCODE_SPACE; // short: play/stop, held: panic; with Select: REC
    }
    if (code == SDL_SCANCODE_UNKNOWN) {
        return std::nullopt;
    }
    SDL_Event event{};
    event.type = down ? SDL_KEYDOWN : SDL_KEYUP;
    event.key.timestamp = timestamp;
    event.key.keysym.scancode = code;
    event.key.keysym.mod = select ? KMOD_SHIFT : KMOD_NONE;
    return event;
}
}
