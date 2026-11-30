#pragma once

#include <SDL.h>

#include <array>
#include <cstddef>
#include <optional>

namespace pocket_lofi::ui {
struct PadKeyEvent {
    std::size_t pad;
    bool pressed;
};

[[nodiscard]] inline std::optional<PadKeyEvent> performPadKeyEvent(const SDL_Event& event) noexcept {
    if (event.type != SDL_KEYDOWN && event.type != SDL_KEYUP) {
        return std::nullopt;
    }
    if (event.type == SDL_KEYDOWN && event.key.repeat != 0) {
        return std::nullopt;
    }

    constexpr std::array keys{
        SDL_SCANCODE_J, SDL_SCANCODE_I, SDL_SCANCODE_K, SDL_SCANCODE_L
    };
    for (std::size_t pad = 0; pad < keys.size(); ++pad) {
        if (event.key.keysym.scancode == keys[pad]) {
            return PadKeyEvent{pad, event.type == SDL_KEYDOWN};
        }
    }
    return std::nullopt;
}
}
