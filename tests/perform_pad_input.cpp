#include "ui/perform_pad_input.hpp"

#include <array>
#include <cstdio>

namespace {
bool keyboardMapsFourPads() {
    constexpr std::array keys{
        SDL_SCANCODE_J, SDL_SCANCODE_I, SDL_SCANCODE_K, SDL_SCANCODE_L
    };
    for (std::size_t pad = 0; pad < keys.size(); ++pad) {
        SDL_Event event{};
        event.type = SDL_KEYDOWN;
        event.key.keysym.scancode = keys[pad];
        const auto down = pocket_lofi::ui::performPadKeyEvent(event);
        if (!down || down->pad != pad || !down->pressed) {
            return false;
        }
        event.type = SDL_KEYUP;
        const auto up = pocket_lofi::ui::performPadKeyEvent(event);
        if (!up || up->pad != pad || up->pressed) {
            return false;
        }
    }
    return true;
}

bool ignoresRepeatAndOtherKeys() {
    SDL_Event event{};
    event.type = SDL_KEYDOWN;
    event.key.keysym.scancode = SDL_SCANCODE_J;
    event.key.repeat = 1;
    if (pocket_lofi::ui::performPadKeyEvent(event)) {
        return false;
    }
    event.key.repeat = 0;
    event.key.keysym.scancode = SDL_SCANCODE_P;
    if (pocket_lofi::ui::performPadKeyEvent(event)) {
        return false;
    }
    event.type = SDL_WINDOWEVENT;
    return !pocket_lofi::ui::performPadKeyEvent(event);
}
}


int main() {
    const bool mappingPassed = keyboardMapsFourPads();
    const bool filteringPassed = ignoresRepeatAndOtherKeys();
    if (!mappingPassed || !filteringPassed) {
        std::fprintf(stderr, "Perform pad input: mapping=%d filtering=%d\n",
                     mappingPassed, filteringPassed);
        return 1;
    }
    return 0;
}
