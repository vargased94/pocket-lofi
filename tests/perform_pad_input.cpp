#include "ui/perform_pad_input.hpp"
#include "ui/workspace_navigation.hpp"
#include "ui/workspace_controller.hpp"
#include "ui/virtual_keyboard.hpp"
#include "ui/seq_input.hpp"
#include "ui/song_input.hpp"

#include <array>
#include <cstdio>
#include <vector>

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
    // Menu is the controller's Escape on every page, including the ones where B is local.
    const auto quit = workspaceControllerEvent(Action::Menu, true, false, WorkspacePage::Perform, 7);
    const auto seqBack = workspaceControllerEvent(Action::Menu, true, false, WorkspacePage::Seq, 8);
    const auto keyboardBack = workspaceControllerEvent(Action::Menu, true, false, WorkspacePage::Keyboard, 9);
    const bool menuEscapes = quit && quit->key.keysym.scancode == SDL_SCANCODE_ESCAPE && seqBack &&
                             seqBack->key.keysym.scancode == SDL_SCANCODE_ESCAPE && keyboardBack &&
                             keyboardBack->key.keysym.scancode == SDL_SCANCODE_ESCAPE;
    return menuEscapes && down && right && pads.handle(*down, trigger, true) && !trigger &&
           pads.handle(*right, trigger, true) && !trigger && pads.selectedPad() == parsePadId("A06") &&
           open && workspaceDestination(*open, WorkspacePage::Perform) == WorkspacePage::WavPicker &&
           released && !workspaceDestination(*released, WorkspacePage::WavPicker) &&
           selectWav && selectWav->key.keysym.scancode == SDL_SCANCODE_L &&
           back && back->key.keysym.scancode == SDL_SCANCODE_K;
}

bool releasesKeepPadIdentity() {
    using namespace pocket_lofi;
    ui::PerformPadInput input{200};
    std::optional<std::size_t> trigger;
    std::vector<std::size_t> released;
    const auto key = [&](Uint32 type, SDL_Scancode code) {
        SDL_Event event{};
        event.type = type;
        event.key.keysym.scancode = code;
        static_cast<void>(input.handle(event, trigger));
        input.takeReleases([&](std::size_t pad) { released.push_back(pad); });
    };
    key(SDL_KEYDOWN, SDL_SCANCODE_J);
    if (trigger != parsePadId("A01")) {
        return false;
    }
    key(SDL_KEYDOWN, SDL_SCANCODE_DOWN); // bank B while A01 is held
    key(SDL_KEYDOWN, SDL_SCANCODE_K);    // B03
    key(SDL_KEYUP, SDL_SCANCODE_J);      // releases A01, not B01
    if (input.bank() != 1 || released != std::vector<std::size_t>{*parsePadId("A01")}) {
        return false;
    }
    key(SDL_KEYDOWN, SDL_SCANCODE_L);    // B04
    input.cancelHeld();                  // focus loss or navigation releases the rest
    input.takeReleases([&](std::size_t pad) { released.push_back(pad); });
    key(SDL_KEYUP, SDL_SCANCODE_K);      // already released: nothing new
    return released == std::vector<std::size_t>{*parsePadId("A01"), *parsePadId("B03"), *parsePadId("B04")};
}

bool seqEditing() {
    using namespace pocket_lofi;
    using namespace ui;
    Pattern pattern;
    SeqCursor cursor;
    const auto key = [&](SDL_Scancode code, bool repeat = false, Uint16 mod = KMOD_NONE) {
        SDL_Event event{};
        event.type = SDL_KEYDOWN;
        event.key.keysym.scancode = code;
        event.key.keysym.mod = mod;
        event.key.repeat = repeat ? 1 : 0;
        return handleSeqEvent(cursor, pattern, 1, event); // bank B
    };
    // A inserts on the cursor, again does nothing, B deletes.
    if (key(SDL_SCANCODE_L).command != SeqCommand::PatternChanged || !pattern.hasStep(*parsePadId("B01"), 0) ||
        key(SDL_SCANCODE_L).command != SeqCommand::None || key(SDL_SCANCODE_K).command != SeqCommand::PatternChanged ||
        pattern.count != 0 || key(SDL_SCANCODE_K).command != SeqCommand::None) {
        return false;
    }
    // Left wraps to step 16; down scrolls after 8 rows; up stops at the first row.
    if (key(SDL_SCANCODE_LEFT).command != SeqCommand::Redraw || cursor.step != 15 ||
        key(SDL_SCANCODE_UP).command != SeqCommand::None) {
        return false;
    }
    for (int i = 0; i < 20; ++i) {
        static_cast<void>(key(SDL_SCANCODE_DOWN, i > 0));
    }
    if (cursor.row != 15 || cursor.firstRow != 8 || key(SDL_SCANCODE_L).command != SeqCommand::PatternChanged ||
        !pattern.hasStep(*parsePadId("B16"), 15)) {
        return false;
    }
    const auto preview = key(SDL_SCANCODE_J);
    if (preview.command != SeqCommand::Preview || preview.pad != *parsePadId("B16") ||
        key(SDL_SCANCODE_J, true).command != SeqCommand::None ||
        key(SDL_SCANCODE_L, false, KMOD_SHIFT).command != SeqCommand::None) {
        return false;
    }
    // X edits BPM, then swing, then returns; values stay in range.
    if (key(SDL_SCANCODE_I).command != SeqCommand::Redraw || cursor.field != SeqField::Bpm ||
        key(SDL_SCANCODE_RIGHT).command != SeqCommand::PatternChanged || pattern.bpm != defaultBpm + 1) {
        return false;
    }
    for (int i = 0; i < 400; ++i) {
        static_cast<void>(key(SDL_SCANCODE_LEFT, true));
    }
    if (pattern.bpm != minBpm || key(SDL_SCANCODE_LEFT).status != "BPM 30-300" ||
        key(SDL_SCANCODE_I).command != SeqCommand::Redraw || cursor.field != SeqField::Swing) {
        return false;
    }
    for (int i = 0; i < 40; ++i) {
        static_cast<void>(key(SDL_SCANCODE_UP, true));
    }
    if (pattern.swing != maxSwing || key(SDL_SCANCODE_DOWN).command != SeqCommand::PatternChanged ||
        pattern.swing != maxSwing - 1 || key(SDL_SCANCODE_L).command != SeqCommand::None ||
        key(SDL_SCANCODE_K).command != SeqCommand::Redraw || cursor.field != SeqField::None) {
        return false;
    }
    // Quantize follows swing in the edit cycle, moves by 5% and stays within 0-100%.
    if (key(SDL_SCANCODE_I).command != SeqCommand::Redraw || cursor.field != SeqField::Bpm ||
        key(SDL_SCANCODE_I).command != SeqCommand::Redraw || key(SDL_SCANCODE_I).command != SeqCommand::Redraw ||
        cursor.field != SeqField::Quantize || cursor.quantize != maxQuantize ||
        key(SDL_SCANCODE_UP).status != "QUANTIZE 0-100%" || key(SDL_SCANCODE_DOWN).command != SeqCommand::Redraw ||
        cursor.quantize != 95 || key(SDL_SCANCODE_I).command != SeqCommand::Redraw || cursor.field != SeqField::Bars) {
        return false;
    }
    // Bars 1-4; L1/R1 move between them; shrinking keeps hits by refusing.
    if (key(SDL_SCANCODE_LEFT).status != "BARS 1-4" || key(SDL_SCANCODE_RIGHT).command != SeqCommand::PatternChanged ||
        key(SDL_SCANCODE_RIGHT).command != SeqCommand::PatternChanged || pattern.bars != 3 ||
        key(SDL_SCANCODE_I).command != SeqCommand::Redraw || cursor.field != SeqField::Nudge ||
        key(SDL_SCANCODE_I).command != SeqCommand::Redraw || cursor.field != SeqField::Pattern ||
        key(SDL_SCANCODE_I).command != SeqCommand::Redraw || cursor.field != SeqField::Copy ||
        key(SDL_SCANCODE_I).command != SeqCommand::Redraw || cursor.field != SeqField::Clear ||
        key(SDL_SCANCODE_I).command != SeqCommand::Redraw || cursor.field != SeqField::Recall || // ADR-036
        key(SDL_SCANCODE_L).command != SeqCommand::Recall || cursor.field != SeqField::Recall || // A recalls
        key(SDL_SCANCODE_I).command != SeqCommand::Redraw || cursor.field != SeqField::None ||
        key(SDL_SCANCODE_1).status != "NO MORE BARS" || key(SDL_SCANCODE_3).command != SeqCommand::Redraw ||
        key(SDL_SCANCODE_3).command != SeqCommand::Redraw || cursor.bar != 2 || key(SDL_SCANCODE_3).status != "NO MORE BARS") {
        return false;
    }
    // A hit in bar 3 (absolute step 47): velocity moves by 5 within 1-127.
    if (key(SDL_SCANCODE_4).status != "NO HIT TO SET VELOCITY" || key(SDL_SCANCODE_L).command != SeqCommand::PatternChanged ||
        !pattern.hasStep(*parsePadId("B16"), 2 * patternSteps + cursor.step) ||
        key(SDL_SCANCODE_2).command != SeqCommand::PatternChanged ||
        pattern.velocityInStep(*parsePadId("B16"), cursor.absoluteStep()) != 95) {
        return false;
    }
    for (int i = 0; i < 30; ++i) {
        static_cast<void>(key(SDL_SCANCODE_4));
    }
    if (pattern.velocityInStep(*parsePadId("B16"), cursor.absoluteStep()) != maxVelocity ||
        key(SDL_SCANCODE_4).status != "VELOCITY 1-127") {
        return false;
    }
    // Two bars would drop the hit in bar 3: refused, nothing removed.
    static_cast<void>(key(SDL_SCANCODE_I));
    static_cast<void>(key(SDL_SCANCODE_I));
    static_cast<void>(key(SDL_SCANCODE_I));
    static_cast<void>(key(SDL_SCANCODE_I));
    if (cursor.field != SeqField::Bars || key(SDL_SCANCODE_LEFT).status != "CLEAR HITS IN LAST BAR FIRST" ||
        pattern.bars != 3 || key(SDL_SCANCODE_I).command != SeqCommand::Redraw || cursor.field != SeqField::Nudge ||
        key(SDL_SCANCODE_I).command != SeqCommand::Redraw || cursor.field != SeqField::Pattern ||
        key(SDL_SCANCODE_I).command != SeqCommand::Redraw || cursor.field != SeqField::Copy ||
        key(SDL_SCANCODE_I).command != SeqCommand::Redraw || cursor.field != SeqField::Clear ||
        key(SDL_SCANCODE_I).command != SeqCommand::Redraw || cursor.field != SeqField::Recall || // ADR-036
        key(SDL_SCANCODE_I).command != SeqCommand::Redraw || cursor.field != SeqField::None ||
        key(SDL_SCANCODE_K).command != SeqCommand::PatternChanged) {
        return false;
    }
    // With bar 3 empty, two bars are accepted and the cursor follows into bar 2.
    for (int i = 0; i < 4; ++i) {
        static_cast<void>(key(SDL_SCANCODE_I));
    }
    if (key(SDL_SCANCODE_LEFT).command != SeqCommand::PatternChanged || pattern.bars != 2 || cursor.bar != 1 ||
        key(SDL_SCANCODE_I).command != SeqCommand::Redraw || cursor.field != SeqField::Nudge) {
        return false;
    }
    // NUDGE: left/right move 5 ticks, up/down 1, within ±119; nothing without a hit.
    if (key(SDL_SCANCODE_RIGHT).status != "NO HIT TO NUDGE") {
        return false;
    }
    cursor.field = SeqField::None;
    static_cast<void>(key(SDL_SCANCODE_L));
    cursor.field = SeqField::Nudge;
    const auto nudged = *parsePadId("B16");
    if (key(SDL_SCANCODE_RIGHT).command != SeqCommand::PatternChanged ||
        key(SDL_SCANCODE_DOWN).command != SeqCommand::PatternChanged ||
        pattern.microInStep(nudged, cursor.absoluteStep()) != 4) {
        return false;
    }
    for (int i = 0; i < 40; ++i) {
        static_cast<void>(key(SDL_SCANCODE_LEFT, true));
    }
    if (pattern.microInStep(nudged, cursor.absoluteStep()) != -maxMicro ||
        key(SDL_SCANCODE_LEFT).status != "NUDGE -119 TO +119 TICKS" || key(SDL_SCANCODE_I).command != SeqCommand::Redraw ||
        cursor.field != SeqField::Pattern) {
        return false;
    }
    // PTN selects PTN01..PTN16 without touching the edited pattern.
    if (key(SDL_SCANCODE_LEFT).status != "PATTERNS 1-16" || key(SDL_SCANCODE_RIGHT).command != SeqCommand::PatternSelected ||
        cursor.pattern != 1 || key(SDL_SCANCODE_UP).command != SeqCommand::PatternSelected || cursor.pattern != 2) {
        return false;
    }
    for (int i = 0; i < 20; ++i) {
        static_cast<void>(key(SDL_SCANCODE_RIGHT, true));
    }
    if (cursor.pattern != maxPatterns - 1 || key(SDL_SCANCODE_RIGHT).status != "PATTERNS 1-16") {
        return false;
    }
    cursor.pattern = 0;
    if (key(SDL_SCANCODE_I).command != SeqCommand::Redraw || cursor.field != SeqField::Copy ||
        key(SDL_SCANCODE_I).command != SeqCommand::Redraw || cursor.field != SeqField::Clear ||
        key(SDL_SCANCODE_I).command != SeqCommand::Redraw || cursor.field != SeqField::Recall || // ADR-036
        key(SDL_SCANCODE_I).command != SeqCommand::Redraw || cursor.field != SeqField::None ||
        key(SDL_SCANCODE_K).command != SeqCommand::PatternChanged) {
        return false;
    }
    cursor.bar = 0;
    // A recorded off-grid hit fills its cell: A does not add another, B clears it.
    if (!pattern.insert({cursor.step * stepTicks + 37, static_cast<std::uint8_t>(*parsePadId("B16")), 100}) ||
        key(SDL_SCANCODE_L).command != SeqCommand::None || key(SDL_SCANCODE_K).command != SeqCommand::PatternChanged ||
        pattern.hasInStep(*parsePadId("B16"), cursor.step) || !pattern.setStep(*parsePadId("B16"), 15, true)) {
        return false;
    }
    // On the controller, B deletes in SEQ instead of leaving the page.
    const auto south = workspaceControllerEvent(input::Action::South, true, false, WorkspacePage::Seq, 1);
    return south && south->key.keysym.scancode == SDL_SCANCODE_K && pattern.hasStep(*parsePadId("B16"), 15);
}

bool patternOperations() {
    using namespace pocket_lofi;
    using namespace ui;
    std::vector<Pattern> patterns(maxPatterns);
    auto& source = patterns.back();
    source.bpm = 123;
    source.swing = 61;
    source.bars = 4;
    if (!source.insert({3 * barTicks, 5, 73, -17}) || !patterns[0].setStep(0, 0, true)) {
        return false;
    }
    SeqCursor cursor;
    cursor.pattern = maxPatterns - 1;
    cursor.field = SeqField::Copy;
    const auto press = [&](SDL_Scancode code, std::size_t active = maxPatterns,
                           std::size_t pending = maxPatterns, Uint16 mod = KMOD_NONE) {
        SDL_Event event{};
        event.type = SDL_KEYDOWN;
        event.key.keysym.scancode = code;
        event.key.keysym.mod = mod;
        return handlePatternOperation(cursor, patterns, event, active, pending);
    };
    if (press(SDL_SCANCODE_L, maxPatterns, maxPatterns, KMOD_SHIFT).command != SeqCommand::None ||
        press(SDL_SCANCODE_L).command != SeqCommand::Redraw || cursor.dialog != SeqDialog::CopyTarget ||
        cursor.copyTarget != 0 || press(SDL_SCANCODE_LEFT).command != SeqCommand::Redraw ||
        press(SDL_SCANCODE_L).status != "CHOOSE A DIFFERENT PATTERN") {
        return false;
    }
    const auto startReplace = [&] {
        return press(SDL_SCANCODE_L).command == SeqCommand::Redraw &&
               press(SDL_SCANCODE_L).command == SeqCommand::Redraw && cursor.dialog == SeqDialog::Replace;
    };
    if (!startReplace() || press(SDL_SCANCODE_K).command != SeqCommand::Redraw ||
        cursor.dialog != SeqDialog::None || !patterns[0].hasStep(0, 0) ||
        !startReplace() || press(SDL_SCANCODE_L, maxPatterns, 0).status != "STOP TRANSPORT FIRST" ||
        !patterns[0].hasStep(0, 0) || !startReplace() || press(SDL_SCANCODE_L, cursor.pattern).status != "PATTERN COPIED" ||
        cursor.pattern != maxPatterns - 1 || patterns[0].events != source.events || patterns[0].count != source.count ||
        patterns[0].bpm != 123 || patterns[0].swing != 61 || patterns[0].bars != 4) {
        return false;
    }
    // A controller A opens and confirms CLEAR using the same SEQ input path.
    cursor.field = SeqField::Clear;
    const auto east = workspaceControllerEvent(input::Action::East, true, false, WorkspacePage::Seq, 1);
    if (!east || handlePatternOperation(cursor, patterns, *east, cursor.pattern, maxPatterns).status !=
                     "STOP TRANSPORT FIRST" ||
        handlePatternOperation(cursor, patterns, *east, maxPatterns, maxPatterns).command != SeqCommand::Redraw ||
        cursor.dialog != SeqDialog::Clear || press(SDL_SCANCODE_K).command != SeqCommand::Redraw ||
        source.count != 1 || press(SDL_SCANCODE_L).command != SeqCommand::Redraw ||
        handlePatternOperation(cursor, patterns, *east, maxPatterns, maxPatterns).command != SeqCommand::PatternChanged) {
        return false;
    }
    return cursor.dialog == SeqDialog::None && source.count == 0 && source.bpm == 123 &&
           source.swing == 61 && source.bars == 4 && patterns[0].count == 1 &&
           patterns[0].events[0].micro == -17;
}

bool songEditing() {
    using namespace pocket_lofi;
    using namespace ui;
    SongEditor song;
    const auto key = [&](SDL_Scancode code, Uint16 mod = KMOD_NONE) {
        SDL_Event event{};
        event.type = SDL_KEYDOWN;
        event.key.keysym.scancode = code;
        event.key.keysym.mod = mod;
        return handleSongEvent(song, event);
    };
    if (key(SDL_SCANCODE_I) != SongInput::None || key(SDL_SCANCODE_L, KMOD_SHIFT) != SongInput::None ||
        key(SDL_SCANCODE_L) != SongInput::Redraw || key(SDL_SCANCODE_RIGHT) != SongInput::Redraw ||
        key(SDL_SCANCODE_L) != SongInput::Redraw || song.chain.count != 2 ||
        song.chain.slots[0] != 1 || song.chain.slots[1] != 1 || song.selected != 1) {
        return false;
    }
    for (std::size_t i = 2; i < maxPatterns; ++i) {
        if (key(SDL_SCANCODE_L) != SongInput::Redraw) {
            return false;
        }
    }
    const auto south = workspaceControllerEvent(input::Action::South, true, false, WorkspacePage::Song, 1);
    if (!south || key(SDL_SCANCODE_L) != SongInput::Full || song.chain.count != maxPatterns ||
        key(SDL_SCANCODE_I) != SongInput::Redraw || !song.confirmingDelete ||
        handleSongEvent(song, *south) != SongInput::Redraw || song.confirmingDelete ||
        song.chain.count != maxPatterns || key(SDL_SCANCODE_I) != SongInput::Redraw ||
        key(SDL_SCANCODE_L) != SongInput::Redraw || song.chain.count != maxPatterns - 1 ||
        song.selected != maxPatterns - 2) {
        return false;
    }
    return handleSongEvent(song, *south) == SongInput::Back;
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
    const bool keyboardPassed = virtualKeyboardDraft() && releasesKeepPadIdentity() && seqEditing() && patternOperations() && songEditing();
    if (!mappingPassed || !filteringPassed || !groupsPassed || !banksPassed || !navigationPassed || !controllerPassed || !keyboardPassed) {
        std::fprintf(stderr, "Perform pad input: mapping=%d filtering=%d groups=%d banks=%d navigation=%d controller=%d keyboard=%d\n",
                     mappingPassed, filteringPassed, groupsPassed, banksPassed, navigationPassed, controllerPassed, keyboardPassed);
        return 1;
    }
    return 0;
}
