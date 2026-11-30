#include "ui/perform_pad_input.hpp"
#include "ui/workspace_navigation.hpp"
#include "ui/workspace_controller.hpp"
#include "ui/virtual_keyboard.hpp"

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

bool groupGesturesAndPadIdentity() {
    pocket_lofi::ui::PerformPadInput input{200};
    std::optional<std::size_t> trigger;
    const auto key = [&](Uint32 type, SDL_Scancode scancode, Uint32 timestamp) {
        SDL_Event event{};
        event.type = type;
        event.key.timestamp = timestamp;
        event.key.keysym.scancode = scancode;
        return input.handle(event, trigger);
    };

    if (!key(SDL_KEYDOWN, SDL_SCANCODE_2, 10) || input.group() != 1 || trigger ||
        !key(SDL_KEYUP, SDL_SCANCODE_2, 80) || input.group() != 1 ||
        !key(SDL_KEYDOWN, SDL_SCANCODE_4, 100) || input.group() != 3 ||
        !key(SDL_KEYDOWN, SDL_SCANCODE_L, 110) || trigger != 15 || !input.highlighted(15) ||
        !key(SDL_KEYUP, SDL_SCANCODE_4, 120) || input.group() != 1 ||
        key(SDL_KEYDOWN, SDL_SCANCODE_L, 125) || trigger ||
        !key(SDL_KEYUP, SDL_SCANCODE_L, 130) || trigger ||
        !key(SDL_KEYDOWN, SDL_SCANCODE_L, 140) || trigger != 7 ||
        !input.highlighted(7) || input.highlighted(15) ||
        !key(SDL_KEYUP, SDL_SCANCODE_L, 145) ||
        !key(SDL_KEYDOWN, SDL_SCANCODE_3, 150) || input.group() != 2 ||
        !key(SDL_KEYUP, SDL_SCANCODE_3, 350) || input.group() != 1 ||
        !key(SDL_KEYDOWN, SDL_SCANCODE_1, 400) ||
        !key(SDL_KEYDOWN, SDL_SCANCODE_4, 410) || input.group() != 3 ||
        !key(SDL_KEYUP, SDL_SCANCODE_1, 420) || input.group() != 3 ||
        !key(SDL_KEYUP, SDL_SCANCODE_4, 430) || input.group() != 1 ||
        !key(SDL_KEYDOWN, SDL_SCANCODE_LEFT, 431) || trigger || input.selectedPad() != 6 ||
        !key(SDL_KEYDOWN, SDL_SCANCODE_RIGHT, 432) || trigger || input.selectedPad() != 7) {
        return false;
    }
    if (!key(SDL_KEYDOWN, SDL_SCANCODE_4, 450) ||
        !key(SDL_KEYDOWN, SDL_SCANCODE_J, 460) || trigger != 12) {
        return false;
    }
    SDL_Event focus{};
    focus.type = SDL_WINDOWEVENT;
    focus.window.event = SDL_WINDOWEVENT_FOCUS_LOST;
    return input.handle(focus, trigger) && !trigger && input.group() == 1 &&
           !key(SDL_KEYUP, SDL_SCANCODE_4, 470) &&
           key(SDL_KEYDOWN, SDL_SCANCODE_J, 480) && trigger == 4;
}


bool bankSwitchPreservesHeldPad() {
    using namespace pocket_lofi;
    ui::PerformPadInput input{200};
    std::optional<std::size_t> trigger;
    const auto key = [&](Uint32 type, SDL_Scancode scancode, Uint16 mod = 0) {
        SDL_Event event{};
        event.type = type;
        event.key.keysym.scancode = scancode;
        event.key.keysym.mod = mod;
        return input.handle(event, trigger);
    };
    if (!key(SDL_KEYDOWN, SDL_SCANCODE_J) || trigger != parsePadId("A01") ||
        !key(SDL_KEYDOWN, SDL_SCANCODE_DOWN) || trigger || input.bank() != 1 ||
        !input.held(*parsePadId("A01")) ||
        !key(SDL_KEYDOWN, SDL_SCANCODE_RIGHT, KMOD_SHIFT) || input.bank() != 2 ||
        !key(SDL_KEYDOWN, SDL_SCANCODE_LEFT, KMOD_SHIFT) || input.bank() != 1 ||
        !key(SDL_KEYDOWN, SDL_SCANCODE_I) || trigger != parsePadId("B02") ||
        !key(SDL_KEYUP, SDL_SCANCODE_J) || input.held(*parsePadId("A01"))) {
        return false;
    }
    input.selectPad(*parsePadId("D16"));
    return input.bank() == 3 && input.group() == 3 && input.selectedPad() == 63 &&
           input.held(*parsePadId("B02")) && !parsePadId("A17") && !parsePadId("E01");
}

bool workspaceNavigation() {
    using namespace pocket_lofi::ui;
    constexpr std::array shortcuts{SDL_SCANCODE_J, SDL_SCANCODE_I, SDL_SCANCODE_K, SDL_SCANCODE_L,
                                      SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3, SDL_SCANCODE_4};
    for (std::size_t tab = 0; tab < workspaceTabs.size(); ++tab) {
        SDL_Event click{};
        click.type = SDL_MOUSEBUTTONDOWN;
        click.button.button = SDL_BUTTON_LEFT;
        click.button.x = static_cast<int>(tab) * tabWidth + tabWidth / 2;
        click.button.y = tabTop;
        SDL_Event key{};
        key.type = SDL_KEYDOWN;
        key.key.keysym.scancode = shortcuts[tab];
        key.key.keysym.mod = KMOD_SHIFT;
        const auto shortcutPage = workspaceTabs[tab] == WorkspacePage::File
            ? WorkspacePage::WavPicker : workspaceTabs[tab];
        if (workspaceDestination(click, WorkspacePage::Perform) != workspaceTabs[tab] ||
            workspaceDestination(key, WorkspacePage::Perform) != shortcutPage ||
            workspaceDestination(key, WorkspacePage::Chop) != workspaceTabs[tab]) {
            return false;
        }
        key.key.repeat = 1;
        click.button.y = tabTop - 1;
        if (workspaceDestination(key, WorkspacePage::Perform) ||
            workspaceDestination(click, WorkspacePage::Perform)) {
            return false;
        }
    }

    for (const auto& link : pageLinks) {
        SDL_Event event{};
        event.type = SDL_KEYDOWN;
        event.key.keysym.scancode = link.shortcut;
        if (workspaceDestination(event, link.source) != link.destination) {
            return false;
        }
        event.key.keysym.scancode = SDL_SCANCODE_ESCAPE;
        if (workspaceDestination(event, link.destination) != link.source) {
            return false;
        }
        event.type = SDL_MOUSEBUTTONDOWN;
        event.button.button = SDL_BUTTON_LEFT;
        event.button.x = link.x + 2;
        event.button.y = linkTop;
        if (workspaceDestination(event, link.source) != link.destination) {
            return false;
        }
    }
    SDL_Event key{};
    key.type = SDL_KEYDOWN;
    key.key.keysym.scancode = SDL_SCANCODE_TAB;
    if (workspaceDestination(key, WorkspacePage::Settings) != WorkspacePage::Perform) {
        return false;
    }
    key.key.keysym.mod = KMOD_SHIFT;
    if (workspaceDestination(key, WorkspacePage::Perform) != WorkspacePage::Settings) {
        return false;
    }
    key.key.keysym.scancode = SDL_SCANCODE_ESCAPE;
    return workspaceDestination(key, WorkspacePage::Fx) == WorkspacePage::Perform &&
           workspaceDestination(key, WorkspacePage::WavPicker) == WorkspacePage::Perform &&
           !workspaceDestination(key, WorkspacePage::Perform);
}


bool controllerQuickWavRoute() {
    using namespace pocket_lofi;
    using input::Action;
    using namespace ui;
    PerformPadInput pads{200};
    std::optional<std::size_t> trigger;
    const auto down = workspaceControllerEvent(Action::Down, true, false, WorkspacePage::Perform, 1);
    const auto right = workspaceControllerEvent(Action::Right, true, false, WorkspacePage::Perform, 2);
    const auto open = workspaceControllerEvent(Action::L2, true, true, WorkspacePage::Perform, 3);
    const auto released = workspaceControllerEvent(Action::L2, false, true, WorkspacePage::WavPicker, 4);
    const auto selectWav = workspaceControllerEvent(Action::East, true, false, WorkspacePage::WavPicker, 5);
    const auto back = workspaceControllerEvent(Action::South, true, false, WorkspacePage::WavPicker, 6);
    return down && right && pads.handle(*down, trigger, true) && !trigger &&
           pads.handle(*right, trigger, true) && !trigger && pads.selectedPad() == parsePadId("A06") &&
           open && workspaceDestination(*open, WorkspacePage::Perform) == WorkspacePage::WavPicker &&
           released && !workspaceDestination(*released, WorkspacePage::WavPicker) &&
           selectWav && selectWav->key.keysym.scancode == SDL_SCANCODE_L &&
           back && back->key.keysym.scancode == SDL_SCANCODE_K;
}

bool virtualKeyboardDraft() {
    using namespace pocket_lofi::ui;
    VirtualKeyboard keyboard;
    keyboard.begin();
    const auto key = [&](SDL_Scancode code) {
        SDL_Event event{};
        event.type = SDL_KEYDOWN;
        event.key.keysym.scancode = code;
        return keyboard.handle(event);
    };
    if (!key(SDL_SCANCODE_L) || !key(SDL_SCANCODE_RIGHT) || !key(SDL_SCANCODE_L) ||
        !key(SDL_SCANCODE_J) || !key(SDL_SCANCODE_I) || keyboard.draft() != "AB" ||
        !keyboard.confirmed().empty()) {
        return false;
    }
    SDL_Event click{};
    click.type = SDL_MOUSEBUTTONDOWN;
    click.button.button = SDL_BUTTON_LEFT;
    click.button.x = keyLeft + 7 * keyPitchX + 1;
    click.button.y = keyTop + 5 * keyPitchY + 1;
    if (!keyboard.handle(click) || keyboard.draft() != "AB=") {
        return false;
    }
    keyboard.confirm();
    for (int i = 0; i < 40; ++i) {
        if (!key(SDL_SCANCODE_L)) {
            return false;
        }
    }
    if (keyboard.draft().size() != 32 || keyboard.confirmed() != "AB=") {
        return false;
    }
    keyboard.begin();
    return keyboard.selected() == 0 && keyboard.draft() == "AB=";
}

}


int main() {
    const bool mappingPassed = keyboardMapsFourPads();
    const bool filteringPassed = ignoresRepeatAndOtherKeys();
    const bool groupsPassed = groupGesturesAndPadIdentity();
    const bool banksPassed = bankSwitchPreservesHeldPad();
    const bool navigationPassed = workspaceNavigation();
    const bool controllerPassed = controllerQuickWavRoute();
    const bool keyboardPassed = virtualKeyboardDraft();
    if (!mappingPassed || !filteringPassed || !groupsPassed || !banksPassed || !navigationPassed || !controllerPassed || !keyboardPassed) {
        std::fprintf(stderr, "Perform pad input: mapping=%d filtering=%d groups=%d banks=%d navigation=%d controller=%d keyboard=%d\n",
                     mappingPassed, filteringPassed, groupsPassed, banksPassed, navigationPassed, controllerPassed, keyboardPassed);
        return 1;
    }
    return 0;
}
