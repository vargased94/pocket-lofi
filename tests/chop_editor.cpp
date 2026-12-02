#include "core/chop_editor.hpp"
#include "core/pitch.hpp"
#include "core/sample_region.hpp"
#include "ui/chop_input.hpp"
#include "ui/workspace_controller.hpp"

#include <cstdio>

namespace {
using pocket_lofi::ChopEditor;
using pocket_lofi::ChopMark;
using pocket_lofi::ChopMarker;
using pocket_lofi::SampleRegion;

bool regionMapping() {
    using pocket_lofi::mapRegion;
    using pocket_lofi::validRegion;
    // Resampling 22.05 kHz to 48 kHz keeps whole clips whole and never empties a region.
    const auto whole = mapRegion({0, 22050}, 22050, 48000);
    const auto oneFrame = mapRegion({100, 101}, 22050, 48000);
    const auto lastFrame = mapRegion({22049, 22050}, 22050, 48000);
    const auto downsampled = mapRegion({7, 8}, 96000, 48000);
    const auto tiny = mapRegion({0, 1}, 1, 3);
    return whole == SampleRegion{0, 48000} && oneFrame && oneFrame->end > oneFrame->start &&
           oneFrame->start == 217 && oneFrame->end == 220 &&
           lastFrame && lastFrame->end == 48000 && lastFrame->start < 48000 &&
           downsampled == SampleRegion{3, 4} && tiny == SampleRegion{0, 3} &&
           !mapRegion({5, 5}, 10, 10) && !mapRegion({6, 5}, 10, 10) && !mapRegion({0, 11}, 10, 10) &&
           !mapRegion({0, 1}, 0, 10) && !mapRegion({0, 1}, 1, pocket_lofi::maxRegionFrames + 1) &&
           !validRegion({0, 1}, pocket_lofi::maxRegionFrames + 1);
}

bool editorRejectsInvalidSources() {
    ChopEditor editor;
    return !editor.begin(0, 0, 48000, {0, 0}) && !editor.ready() &&
           !editor.begin(0, 100, 0, {0, 100}) &&
           !editor.begin(pocket_lofi::performPadCount, 100, 48000, {0, 100}) &&
           !editor.begin(0, 100, 48000, {50, 50}) &&
           !editor.begin(0, 100, 48000, {60, 40}) &&
           !editor.begin(0, 100, 48000, {0, 101}) &&
           !editor.moveCursor(1) && editor.mark() == ChopMark::Unavailable && !editor.beginAssign() &&
           !editor.coarser() && !editor.finer();
}

bool editorMarksRegion() {
    ChopEditor editor;
    // One second at 1 kHz makes each step a whole number of frames.
    if (!editor.begin(3, 1000, 1000, {0, 1000}) || editor.cursor() != 0 ||
        editor.stepFrames() != 10 || editor.nextMarker() != ChopMarker::Start) {
        return false;
    }
    for (int i = 0; i < 25; ++i) {
        editor.moveCursor(1);
    }
    if (editor.cursor() != 250 || editor.mark() != ChopMark::Start ||
        editor.region() != SampleRegion{250, 1000} || editor.nextMarker() != ChopMarker::End) {
        return false;
    }
    // An end before the start is rejected and the region stays unchanged.
    editor.setCursor(100);
    if (editor.mark() != ChopMark::EndBeforeStart || editor.region() != SampleRegion{250, 1000} ||
        editor.nextMarker() != ChopMarker::End) {
        return false;
    }
    editor.setCursor(750);
    if (editor.mark() != ChopMark::End || editor.region() != SampleRegion{250, 750} ||
        editor.nextMarker() != ChopMarker::Start) {
        return false;
    }
    // A start after the end opens a new region that runs to the clip end.
    editor.setCursor(800);
    if (editor.markStart() != ChopMark::Start || editor.region() != SampleRegion{800, 1000}) {
        return false;
    }
    // The start cannot sit on the clip end, and the end may.
    editor.setCursor(5000);
    if (editor.cursor() != 1000 || editor.markStart() != ChopMark::StartAtClipEnd ||
        editor.markEnd() != ChopMark::End || editor.region() != SampleRegion{800, 1000}) {
        return false;
    }
    // Steps clamp at both clip edges.
    if (!editor.coarser() || editor.stepFrames() != 100 || editor.coarser() ||
        editor.moveCursor(1) || !editor.finer() || !editor.finer() || !editor.finer() ||
        editor.stepFrames() != 1 || editor.finer()) {
        return false;
    }
    editor.setCursor(0);
    return !editor.moveCursor(-1) && editor.cursor() == 0;
}

bool editorHandlesShortClips() {
    ChopEditor editor;
    // A one-frame clip still allows the one-frame region and nothing else.
    if (!editor.begin(0, 1, 22050, {0, 1}) || editor.markEnd() != ChopMark::EndBeforeStart ||
        !editor.moveCursor(1) || editor.cursor() != 1 || editor.markStart() != ChopMark::StartAtClipEnd ||
        editor.markEnd() != ChopMark::End || editor.region() != SampleRegion{0, 1}) {
        return false;
    }
    // Low rates still move at least one frame per step.
    if (!editor.begin(0, 4, 8, {0, 4}) || editor.stepFrames() != 1 || !editor.moveCursor(1) ||
        editor.cursor() != 1 || editor.mark() != ChopMark::Start || editor.region() != SampleRegion{1, 4}) {
        return false;
    }
    editor.setCursor(2);
    return editor.mark() == ChopMark::End && editor.region() == SampleRegion{1, 2};
}

bool assignTargetsWrapAndIncludeSource() {
    ChopEditor editor;
    constexpr auto last = pocket_lofi::performPadCount - 1;
    // The target starts after the source; the source itself can be chosen to update it.
    if (!editor.begin(0, 100, 48000, {0, 100}) || !editor.beginAssign() || editor.target() != 1 ||
        !editor.moveTarget(-1) || editor.target() != 0 || !editor.moveTarget(-1) || editor.target() != last ||
        !editor.moveTarget(2) || editor.target() != 1) {
        return false;
    }
    editor.moveTarget(15);
    if (editor.target() != 16 || !editor.moveTarget(-16) || editor.target() != 0 ||
        !editor.moveTarget(-16) || editor.target() != 48) {
        return false;
    }
    editor.cancelAssign();
    if (editor.assigning() || editor.moveTarget(1)) {
        return false;
    }
    return editor.begin(last, 100, 48000, {0, 100}) && editor.beginAssign() && editor.target() == 0;
}

SDL_Event key(SDL_Scancode code, bool repeat = false, Uint16 mod = KMOD_NONE) {
    SDL_Event event{};
    event.type = SDL_KEYDOWN;
    event.key.keysym.scancode = code;
    event.key.keysym.mod = mod;
    event.key.repeat = repeat ? 1 : 0;
    return event;
}

bool pitchSteps() {
    using pocket_lofi::pitchStep;
    using pocket_lofi::unityPitchStep;
    // Each semitone is within one unit of round(2^(n/12) * 2^32) and steps increase monotonically.
    constexpr double fifth = 1.4983070768766815;
    const auto seventh = static_cast<double>(pitchStep(7)) / static_cast<double>(unityPitchStep);
    for (int semitones = pocket_lofi::minPadPitch; semitones < pocket_lofi::maxPadPitch; ++semitones) {
        if (pitchStep(semitones) >= pitchStep(semitones + 1)) {
            return false;
        }
    }
    ChopEditor editor;
    if (editor.begin(0, 100, 48000, {0, 100}, 25) || editor.begin(0, 100, 48000, {0, 100}, -25) ||
        !editor.begin(0, 100, 48000, {0, 100}, -23) || editor.pitch() != -23 ||
        !editor.changePitch(-1) || editor.changePitch(-1) || editor.pitch() != -24 ||
        !editor.begin(0, 100, 48000, {0, 100}, 24) || editor.changePitch(1) || editor.pitch() != 24) {
        return false;
    }
    return seventh > fifth - 1e-9 && seventh < fifth + 1e-9 && pitchStep(25) == unityPitchStep &&
           pitchStep(-25) == unityPitchStep && pitchStep(-1) < unityPitchStep;
}

bool parameterList() {
    using pocket_lofi::ChopParam;
    ChopEditor editor;
    if (editor.selectParameter(1) || editor.adjust(1)) {
        return false; // nothing to edit before begin
    }
    if (!editor.begin(4, 1000, 1000, {0, 1000}, -3, true, false) || editor.pitch() != -3 || !editor.reverse() ||
        editor.loop() || editor.parameter() != ChopParam::Pitch) {
        return false;
    }
    // Down: REV, LOOP, GATE, CHOKE, PROFILE, SLICES, ZOOM, MODE, KEYS, TAG, then wraps to STEP; up wraps back to TAG.
    if (!editor.selectParameter(1) || editor.parameter() != ChopParam::Reverse || !editor.adjust(-1) ||
        editor.reverse() || !editor.adjust(1) || !editor.reverse() ||
        !editor.selectParameter(1) || editor.parameter() != ChopParam::Loop || !editor.adjust(1) || !editor.loop() ||
        !editor.selectParameter(1) || editor.parameter() != ChopParam::Gate || !editor.adjust(1) || !editor.gate() ||
        !editor.selectParameter(1) || editor.parameter() != ChopParam::Choke || editor.adjust(-1) ||
        !editor.adjust(1) || editor.choke() != 1 ||
        // PROFILE (PR-01) cycles CLEAN -> VINTAGE -> ... and wraps both ways; undo restores it.
        !editor.selectParameter(1) || editor.parameter() != ChopParam::Profile ||
        editor.profile() != pocket_lofi::SoundProfile::Clean || !editor.adjust(1) ||
        editor.profile() != pocket_lofi::SoundProfile::Vintage || !editor.adjust(-1) || !editor.adjust(-1) ||
        editor.profile() != pocket_lofi::SoundProfile::Analog || !editor.undo() ||
        editor.profile() != pocket_lofi::SoundProfile::Clean || !editor.redo() ||
        editor.profile() != pocket_lofi::SoundProfile::Analog ||
        !editor.selectParameter(1) || editor.parameter() != ChopParam::Slices ||
        !editor.selectParameter(1) || editor.parameter() != ChopParam::Zoom ||
        // ADR-038: MODE, KEYS and TAG follow ZOOM before the list wraps to STEP.
        !editor.selectParameter(1) || editor.parameter() != ChopParam::Mode ||
        !editor.selectParameter(1) || editor.parameter() != ChopParam::Keys ||
        !editor.selectParameter(1) || editor.parameter() != ChopParam::Color ||
        !editor.selectParameter(1) || editor.parameter() != ChopParam::Step ||
        !editor.adjust(-1) || editor.step() != ChopEditor::defaultStep + 1 ||
        !editor.selectParameter(-1) || editor.parameter() != ChopParam::Color ||
        !editor.selectParameter(-3) || editor.parameter() != ChopParam::Zoom || editor.adjust(0) ||
        !editor.selectParameter(-3) || editor.parameter() != ChopParam::Choke) {
        return false;
    }
    // Choke groups stop at 16; begin validates them.
    for (int i = 0; i < 20; ++i) {
        static_cast<void>(editor.adjust(1));
    }
    if (editor.choke() != pocket_lofi::maxChopChoke ||
        ChopEditor{}.begin(0, 10, 10, {0, 10}, 0, false, false, true, 17) ||
        ChopEditor{}.begin(0, 10, 10, {0, 10}, 0, false, false, true, -1)) {
        return false;
    }
    // The region, pitch and modes survive parameter changes, and begin resets the selection.
    ChopEditor restored;
    return editor.pitch() == -3 && editor.region() == SampleRegion{0, 1000} &&
           restored.begin(4, 1000, 1000, {0, 1000}, 0, false, true, true, 7) && restored.gate() &&
           restored.choke() == 7 && restored.loop() &&
           editor.begin(4, 1000, 1000, {0, 1000}) && editor.parameter() == ChopParam::Pitch &&
           !editor.reverse() && !editor.loop() && !editor.gate() && editor.choke() == 0;
}

bool slicesAndZoom() {
    using pocket_lofi::ChopParam;
    ChopEditor editor;
    if (!editor.begin(0, 1000, 1000, {100, 107}) || editor.sliceCount() != 1 || editor.slice(0) != SampleRegion{100, 107}) {
        return false;
    }
    editor.selectParameter(6); // SLICES
    for (int i = 0; i < 3; ++i) {
        static_cast<void>(editor.adjust(1));
    }
    // Four slices of 7 frames: boundaries round down and cover the region exactly.
    if (editor.parameter() != ChopParam::Slices || editor.slices() != 4 || editor.sliceCount() != 4 ||
        editor.slice(0) != SampleRegion{100, 101} || editor.slice(1) != SampleRegion{101, 103} ||
        editor.slice(2) != SampleRegion{103, 105} || editor.slice(3) != SampleRegion{105, 107} ||
        editor.slice(4) != SampleRegion{} || editor.sliceAt(0) != 0 || editor.sliceAt(102) != 1 ||
        editor.sliceAt(105) != 3 || editor.sliceAt(999) != 3) {
        return false;
    }
    for (int i = 0; i < 20; ++i) {
        static_cast<void>(editor.adjust(1));
    }
    // 16 slices at most, and never more slices than frames.
    if (editor.slices() != pocket_lofi::maxChopSlices || editor.sliceCount() != 7 || editor.slice(6) != SampleRegion{106, 107}) {
        return false;
    }
    // Slices must fit from the target: 7 slices from D10 end at D16, from D11 they do not.
    editor.beginAssign();
    editor.moveTarget(static_cast<int>(pocket_lofi::performPadCount) - 1 - 6 - 1);
    const bool fitsAtD10 = editor.target() == 57 && editor.targetsFit();
    editor.moveTarget(1);
    if (!fitsAtD10 || editor.targetsFit()) {
        return false;
    }
    editor.cancelAssign();
    // Zoom halves the view each step around the cursor and stays inside the clip.
    editor.selectParameter(1);
    if (editor.parameter() != ChopParam::Zoom || editor.zoom() != 1 || editor.viewStart() != 0 ||
        editor.viewLength() != 1000 || editor.adjust(-1) || !editor.adjust(1) || editor.zoom() != 2 ||
        editor.viewLength() != 500 || editor.viewStart() != 0) {
        return false;
    }
    editor.setCursor(500);
    const bool centred = editor.viewStart() == 250;
    editor.setCursor(1000);
    const bool clampedEnd = editor.viewStart() == 500;
    for (int i = 0; i < 5; ++i) {
        static_cast<void>(editor.adjust(1));
    }
    ChopEditor tiny;
    // Up five times from PITCH wraps past TAG, KEYS and MODE to ZOOM (ADR-038); a 3-frame clip never
    // shows less than one frame.
    const bool tinyView = tiny.begin(0, 3, 1000, {0, 3}) && tiny.selectParameter(-5) &&
                          tiny.parameter() == ChopParam::Zoom && tiny.adjust(1) &&
                          tiny.adjust(1) && tiny.viewLength() == 1;
    return centred && clampedEnd && editor.zoom() == 16 && editor.viewLength() == 62 &&
           editor.viewStart() == 938 && tinyView;
}

bool undoRedo() {
    ChopEditor editor;
    if (!editor.begin(0, 1000, 1000, {0, 1000}) || editor.undo() || editor.redo()) {
        return false;
    }
    editor.setCursor(200);
    static_cast<void>(editor.mark());          // start 200
    editor.setCursor(400);
    static_cast<void>(editor.mark());          // end 400
    static_cast<void>(editor.adjust(3));       // pitch +3
    editor.selectParameter(-1);                // STEP: navigation, not recorded
    static_cast<void>(editor.adjust(1));
    static_cast<void>(editor.mark());          // next marker is start; cursor at the end opens a new region
    if (editor.region() != SampleRegion{400, 1000} || editor.undoDepth() != 4) {
        return false;
    }
    if (!editor.undo() || editor.region() != SampleRegion{200, 400} || editor.pitch() != 3 ||
        !editor.undo() || editor.pitch() != 0 || !editor.undo() || editor.region() != SampleRegion{200, 1000} ||
        editor.nextMarker() != pocket_lofi::ChopMarker::End || editor.cursor() != 400 ||
        !editor.redo() || editor.region() != SampleRegion{200, 400} || editor.redoDepth() != 2) {
        return false;
    }
    // A new edit clears redo; failed edits record nothing.
    editor.selectParameter(1);
    static_cast<void>(editor.adjust(-1));      // pitch -1
    editor.setCursor(100);
    const auto depth = editor.undoDepth();
    if (editor.redoDepth() != 0 || editor.markEnd() != pocket_lofi::ChopMark::EndBeforeStart ||
        editor.undoDepth() != depth) {
        return false;
    }
    // History keeps the last 32 edits.
    for (int i = 0; i < 40; ++i) {
        static_cast<void>(editor.adjust(i % 2 == 0 ? 1 : -1));
    }
    int undone = 0;
    while (editor.undo()) {
        ++undone;
    }
    return undone == static_cast<int>(pocket_lofi::chopHistory) && editor.redoDepth() == pocket_lofi::chopHistory;
}

bool undoAndZoomInput() {
    using namespace pocket_lofi::ui;
    ChopEditor editor;
    if (!editor.begin(0, 1000, 1000, {0, 1000})) {
        return false;
    }
    if (handleChopEvent(editor, key(SDL_SCANCODE_UP, false, KMOD_SHIFT)).status != "NOTHING TO UNDO") {
        return false;
    }
    editor.setCursor(300);
    static_cast<void>(handleChopEvent(editor, key(SDL_SCANCODE_I)));                 // start 300
    if (handleChopEvent(editor, key(SDL_SCANCODE_UP, true, KMOD_SHIFT)).command != ChopCommand::None ||
        handleChopEvent(editor, key(SDL_SCANCODE_UP, false, KMOD_SHIFT)).status != "UNDO" ||
        editor.region() != SampleRegion{0, 1000} ||
        handleChopEvent(editor, key(SDL_SCANCODE_DOWN, false, KMOD_SHIFT)).status != "REDO" ||
        editor.region() != SampleRegion{300, 1000} ||
        handleChopEvent(editor, key(SDL_SCANCODE_DOWN, false, KMOD_SHIFT)).status != "NOTHING TO REDO" ||
        handleChopEvent(editor, key(SDL_SCANCODE_LEFT, false, KMOD_SHIFT)).command != ChopCommand::None) {
        return false;
    }
    editor.beginAssign();
    const bool blockedWhileAssigning =
        handleChopEvent(editor, key(SDL_SCANCODE_UP, false, KMOD_SHIFT)).command == ChopCommand::None;
    editor.cancelAssign();
    // At 4x around frame 500 the view is [375, 625]: the middle of the panel is frame 500.
    editor.selectParameter(7); // ZOOM (PROFILE sits before SLICES)
    static_cast<void>(editor.adjust(1));
    static_cast<void>(editor.adjust(1));
    editor.setCursor(500);
    SDL_Event click{};
    click.type = SDL_MOUSEBUTTONDOWN;
    click.button.button = SDL_BUTTON_LEFT;
    click.button.x = chopWaveformLeft + chopWaveformSpan / 4;
    click.button.y = chopWaveformTop + 1;
    const bool zoomed = editor.zoom() == 4 && editor.viewStart() == 375 && editor.viewLength() == 250;
    const bool clicked = handleChopEvent(editor, click).command == ChopCommand::Redraw && editor.cursor() == 438;
    return blockedWhileAssigning && zoomed && clicked &&
           chopMarkerX(375, 375, 250) == chopWaveformLeft &&
           chopMarkerX(625, 375, 250) == chopWaveformLeft + chopWaveformSpan &&
           chopMarkerX(374, 375, 250) == -1 && chopMarkerX(626, 375, 250) == -1;
}

bool keyboardAndPointerControls() {
    using namespace pocket_lofi::ui;
    ChopEditor editor;
    if (handleChopEvent(editor, key(SDL_SCANCODE_K)).command != ChopCommand::Exit ||
        handleChopEvent(editor, key(SDL_SCANCODE_L)).status != "NO WAV ON PAD" ||
        handleChopEvent(editor, key(SDL_SCANCODE_RIGHT)).command != ChopCommand::None) {
        return false;
    }
    if (!editor.begin(2, 1000, 1000, {0, 1000})) {
        return false;
    }
    const auto right = handleChopEvent(editor, key(SDL_SCANCODE_RIGHT, true));
    const auto mark = handleChopEvent(editor, key(SDL_SCANCODE_I));
    const auto repeatedMark = handleChopEvent(editor, key(SDL_SCANCODE_I, true));
    const auto shifted = handleChopEvent(editor, key(SDL_SCANCODE_I, false, KMOD_SHIFT));
    if (right.command != ChopCommand::Redraw || editor.cursor() != 10 ||
        mark.status != "START SET" || editor.region() != SampleRegion{10, 1000} ||
        repeatedMark.command != ChopCommand::None || shifted.command != ChopCommand::None) {
        return false;
    }
    SDL_Event click{};
    click.type = SDL_MOUSEBUTTONDOWN;
    click.button.button = SDL_BUTTON_LEFT;
    click.button.x = chopWaveformLeft + chopWaveformSpan / 2;
    click.button.y = chopWaveformTop + 10;
    SDL_Event outside = click;
    outside.button.y = chopWaveformTop + chopWaveformHeight;
    if (handleChopEvent(editor, click).command != ChopCommand::Redraw || editor.cursor() != 500 ||
        chopMarkerX(editor.cursor(), editor.frames()) != click.button.x ||
        handleChopEvent(editor, outside).command != ChopCommand::None ||
        handleChopEvent(editor, key(SDL_SCANCODE_3)).status != "END SET" ||
        editor.region() != SampleRegion{10, 500} ||
        handleChopEvent(editor, key(SDL_SCANCODE_1)).status != "START SET" ||
        editor.region() != SampleRegion{500, 1000}) {
        return false;
    }
    editor.setCursor(750);
    static_cast<void>(handleChopEvent(editor, key(SDL_SCANCODE_I)));
    if (editor.region() != SampleRegion{500, 750} ||
        handleChopEvent(editor, key(SDL_SCANCODE_L)).command != ChopCommand::Preview ||
        handleChopEvent(editor, key(SDL_SCANCODE_K)).command != ChopCommand::StopPreview ||
        // Up selects STEP (from the default PITCH), R2 makes it coarser and down returns to PITCH.
        handleChopEvent(editor, key(SDL_SCANCODE_UP)).command != ChopCommand::Redraw ||
        editor.parameter() != pocket_lofi::ChopParam::Step ||
        handleChopEvent(editor, key(SDL_SCANCODE_4)).command != ChopCommand::Redraw || editor.stepFrames() != 100 ||
        handleChopEvent(editor, key(SDL_SCANCODE_4)).status != "STEP LIMIT" ||
        handleChopEvent(editor, key(SDL_SCANCODE_DOWN)).command != ChopCommand::Redraw ||
        editor.parameter() != pocket_lofi::ChopParam::Pitch) {
        return false;
    }
    // L2/R2 change the pitch by semitones; the limit is reported.
    if (handleChopEvent(editor, key(SDL_SCANCODE_4)).command != ChopCommand::Redraw || editor.pitch() != 1 ||
        handleChopEvent(editor, key(SDL_SCANCODE_2)).command != ChopCommand::Redraw ||
        handleChopEvent(editor, key(SDL_SCANCODE_2)).command != ChopCommand::Redraw || editor.pitch() != -1 ||
        handleChopEvent(editor, key(SDL_SCANCODE_2, true)).command != ChopCommand::None ||
        handleChopEvent(editor, key(SDL_SCANCODE_2, false, KMOD_SHIFT)).command != ChopCommand::None) {
        return false;
    }
    for (int i = 0; i < 30; ++i) {
        static_cast<void>(handleChopEvent(editor, key(SDL_SCANCODE_4)));
    }
    if (editor.pitch() != 24 || handleChopEvent(editor, key(SDL_SCANCODE_4)).status != "PITCH LIMIT 24 SEMITONES") {
        return false;
    }
    // Y opens the target, the D-pad moves it, B cancels and A or Y confirms.
    if (handleChopEvent(editor, key(SDL_SCANCODE_J)).command != ChopCommand::Redraw || !editor.assigning() ||
        editor.target() != 3 || handleChopEvent(editor, key(SDL_SCANCODE_DOWN)).command != ChopCommand::Redraw ||
        editor.target() != 19 || handleChopEvent(editor, click).command != ChopCommand::None ||
        handleChopEvent(editor, key(SDL_SCANCODE_K)).status != "ASSIGN CANCELLED" || editor.assigning()) {
        return false;
    }
    static_cast<void>(handleChopEvent(editor, key(SDL_SCANCODE_J)));
    return handleChopEvent(editor, key(SDL_SCANCODE_RIGHT)).command == ChopCommand::Redraw &&
           editor.target() == 4 && handleChopEvent(editor, key(SDL_SCANCODE_LEFT)).command == ChopCommand::Redraw &&
           editor.target() == 3 &&
           handleChopEvent(editor, key(SDL_SCANCODE_L)).command == ChopCommand::Assign &&
           handleChopEvent(editor, key(SDL_SCANCODE_J)).command == ChopCommand::Assign &&
           editor.region() == SampleRegion{500, 750};
}

bool controllerRolesInChop() {
    using namespace pocket_lofi;
    using input::Action;
    using namespace ui;
    const auto mapped = [](Action action, bool select = false) {
        const auto event = workspaceControllerEvent(action, true, select, WorkspacePage::Chop, 1);
        return event ? event->key.keysym.scancode : SDL_SCANCODE_UNKNOWN;
    };
    const auto chord = workspaceControllerEvent(Action::North, true, true, WorkspacePage::Chop, 2);
    const auto otherPage = workspaceControllerEvent(Action::South, true, false, WorkspacePage::Fx, 3);
    // Start becomes Space (short: play/stop, held: panic) except in the virtual
    // keyboard; Select+Start becomes Shift+Space, which arms REC.
    const auto start = workspaceControllerEvent(Action::Start, true, false, WorkspacePage::Perform, 4);
    const auto keyboardStart = workspaceControllerEvent(Action::Start, true, false, WorkspacePage::Keyboard, 5);
    const auto record = workspaceControllerEvent(Action::Start, true, true, WorkspacePage::Perform, 6);
    if (!start || start->key.keysym.scancode != SDL_SCANCODE_SPACE || !keyboardStart ||
        keyboardStart->key.keysym.scancode != SDL_SCANCODE_RETURN || !record ||
        record->key.keysym.scancode != SDL_SCANCODE_SPACE || (record->key.keysym.mod & KMOD_SHIFT) == 0 ||
        mapped(Action::Start) != SDL_SCANCODE_SPACE) {
        return false;
    }
    return mapped(Action::East) == SDL_SCANCODE_L && mapped(Action::South) == SDL_SCANCODE_K &&
           mapped(Action::West) == SDL_SCANCODE_I && mapped(Action::North) == SDL_SCANCODE_J &&
           mapped(Action::L1) == SDL_SCANCODE_1 && mapped(Action::R1) == SDL_SCANCODE_3 &&
           mapped(Action::L2) == SDL_SCANCODE_2 && mapped(Action::R2) == SDL_SCANCODE_4 &&
           mapped(Action::Left) == SDL_SCANCODE_LEFT && mapped(Action::Down) == SDL_SCANCODE_DOWN &&
           chord && workspaceDestination(*chord, WorkspacePage::Chop) == WorkspacePage::Perform &&
           otherPage && otherPage->key.keysym.scancode == SDL_SCANCODE_ESCAPE;
}
}

int main() {
    const bool mapping = regionMapping();
    const bool invalid = editorRejectsInvalidSources();
    const bool marks = editorMarksRegion();
    const bool shortClips = editorHandlesShortClips();
    const bool targets = assignTargetsWrapAndIncludeSource();
    const bool pitch = pitchSteps() && parameterList() && slicesAndZoom() && undoRedo() && undoAndZoomInput();
    const bool controls = keyboardAndPointerControls();
    const bool controller = controllerRolesInChop();
    if (!mapping || !invalid || !marks || !shortClips || !targets || !pitch || !controls || !controller) {
        std::fprintf(stderr, "Chop editor: mapping=%d invalid=%d marks=%d short=%d targets=%d pitch=%d controls=%d controller=%d\n",
                     mapping, invalid, marks, shortClips, targets, pitch, controls, controller);
        return 1;
    }
    return 0;
}
