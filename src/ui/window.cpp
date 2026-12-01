#include "window.hpp"
#include "diagnostic_font.hpp"
#include "perform_font.hpp"
#include "audio/diagnostic_tone.hpp"
#include "input/diagnostics.hpp"
#include "ui/perform_pad_input.hpp"
#include "ui/workspace_navigation.hpp"
#include "ui/chop_input.hpp"
#include "ui/seq_input.hpp"
#include "song_input.hpp"
#include "latency_probe.hpp"
#include "ui/workspace_controller.hpp"
#include "ui/virtual_keyboard.hpp"
#include "ui/desktop_library.hpp"
#include "storage/perform_kit.hpp"
#include "theme_palettes.hpp"

#include <SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <cstdio>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace pocket_lofi::ui {
namespace {
constexpr int width = 320;
constexpr int height = 240;

constexpr Uint32 subsystems = SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER;
constexpr Uint32 allSubsystems = subsystems | SDL_INIT_AUDIO;

struct SdlSession {
    ~SdlSession() { SDL_QuitSubSystem(allSubsystems); }
};

struct WindowPosition {
    int x;
    int y;
};

WindowPosition initialPosition(const std::string& path) {
    WindowPosition saved{};
    std::ifstream file{path};
    const bool hasSavedPosition = static_cast<bool>(file >> saved.x >> saved.y);
    SDL_Rect display{};
    for (int i = 0; hasSavedPosition && i < SDL_GetNumVideoDisplays(); ++i) {
        if (SDL_GetDisplayUsableBounds(i, &display) == 0 &&
            saved.x >= display.x && saved.x <= display.x + display.w - width * 2 &&
            saved.y >= display.y && saved.y <= display.y + display.h - height * 2) {
            return saved;
        }
    }
    if (SDL_GetDisplayUsableBounds(0, &display) == 0 && display.w >= width * 2 + 16) {
        return {display.x + display.w - width * 2 - 16, display.y + 32};
    }
    return {SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED};
}

void savePosition(SDL_Window* window, const std::string& path) {
    std::error_code error;
    if (!path.empty() && !std::filesystem::is_symlink(std::filesystem::symlink_status(path, error))) {
        WindowPosition position{};
        SDL_GetWindowPosition(window, &position.x, &position.y);
        std::ofstream{path} << position.x << ' ' << position.y << '\n';
    }
}

int reportError() {
    std::fprintf(stderr, "SDL2: %s\n", SDL_GetError());
    return 1;
}

bool setColor(SDL_Renderer* renderer, std::uint32_t rgb) {
    return SDL_SetRenderDrawColor(renderer, static_cast<Uint8>(rgb >> 16),
                                  static_cast<Uint8>(rgb >> 8),
                                  static_cast<Uint8>(rgb), 255) == 0;
}

bool fill(SDL_Renderer* renderer, std::uint32_t color, SDL_Rect rect) {
    return setColor(renderer, color) && SDL_RenderFillRect(renderer, &rect) == 0;
}

bool drawBackground(SDL_Renderer* renderer, const Palette& palette) {
    if (SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255) != 0 ||
        SDL_RenderClear(renderer) != 0 ||
        !fill(renderer, palette.background, {0, 0, width, height}) ||
        !fill(renderer, palette.surface, {16, 16, 288, 208}) ||
        !fill(renderer, palette.accent, {16, 16, 288, 4})) {
        return false;
    }
    return true;
}

bool drawDiagnostics(SDL_Renderer* renderer, const Palette& palette,
                     const input::Diagnostics& inputs, const audio::AudioOutput& audioOutput) {
    if (!drawBackground(renderer, palette)) {
        return false;
    }

    const auto label = [&](std::string_view value, int x, int y) {
        return setColor(renderer, palette.foreground) && drawDiagnosticText(renderer, value, x, y);
    };
    if (!label(inputs.connected() ? (inputs.mapped() ? "CONNECTED / SDL MAPPED" :
                                                      "CONNECTED / RAW ONLY") :
                                    "DISCONNECTED / KEYBOARD", 24, 24) ||
        !label(inputs.name(), 24, 32) ||
        !label(inputs.guid(), 24, 40) ||
        !label(inputs.rawEvent(), 24, 48) ||
        !label(inputs.actionEvent(), 172, 48)) {
        return false;
    }

    constexpr std::array labels{
        "NORTH", "WEST", "SOUTH", "EAST", "L1", "L2", "R1", "R2",
        "UP", "DOWN", "LEFT", "RIGHT", "SELECT", "START", "MENU", "L3", "R3"
    };
    static_assert(labels.size() == static_cast<std::size_t>(input::Action::Count));
    for (std::size_t i = 0; i < labels.size(); ++i) {
        const bool pressed = inputs.active(static_cast<input::Action>(i));
        const int x = 24 + static_cast<int>(i % 6) * 46;
        const int y = 60 + static_cast<int>(i / 6) * 24;
        if (!fill(renderer, palette.background, {x, y, 42, 20}) ||
            !fill(renderer, pressed ? palette.accent : palette.muted,
                  {x + (pressed ? 30 : 4), y + 12, 8, 4}) ||
            !label(labels[i], x + 4, y + 4)) {
            return false;
        }
    }
    for (int stick = 0; stick < 2; ++stick) {
        const int x = 92 + stick * 136;
        constexpr int y = 164;
        const int axisX = inputs.axis(stick * 2);
        const int axisY = inputs.axis(stick * 2 + 1);
        const int dx = axisX * 16 / 32767;
        const int dy = axisY * 16 / 32767;
        char values[48]{};
        std::snprintf(values, sizeof(values), "X %d / Y %d", axisX, axisY);
        if (!fill(renderer, palette.background, {x - 20, y - 20, 40, 40}) ||
            !fill(renderer, palette.muted, {x - 16, y - 1, 32, 2}) ||
            !fill(renderer, palette.muted, {x - 1, y - 16, 2, 32}) ||
            !fill(renderer, palette.foreground, {x + dx - 2, y + dy - 2, 4, 4}) ||
            !label(values, x - 52, y + 24)) {
            return false;
        }
    }
    std::string held{"RAW HELD:"};
    for (std::size_t i = 0; i < 256 && held.size() < 64; ++i) {
        if (inputs.rawPressed(i)) {
            held += " " + std::to_string(i);
        }
    }
    return label(held, 24, 204) && label(audioOutput.status(), 24, 212);
}

constexpr int waveformColumns = audio::performWaveformColumns;
using Waveform = audio::PerformWaveform;

constexpr int libraryListTop = 63;
constexpr int libraryRowHeight = 20;
constexpr std::size_t libraryVisibleRows = 6;

constexpr int bankButtonsLeft = 216;
constexpr int bankButtonWidth = 24;
constexpr int bankButtonsTop = 27;
constexpr int bankButtonHeight = 13;
constexpr int padsLeft = 7;
constexpr int padsTop = 93;
constexpr int padPitchX = 77;
constexpr int padPitchY = 28;
constexpr int padWidth = 72;
constexpr int padHeight = 24;

bool selectPerformTarget(const SDL_Event& event, PerformPadInput& input) noexcept {
    if (event.type != SDL_MOUSEBUTTONDOWN || event.button.button != SDL_BUTTON_LEFT) {
        return false;
    }
    const int x = event.button.x;
    const int y = event.button.y;
    if (x >= bankButtonsLeft && x < bankButtonsLeft + bankButtonWidth * static_cast<int>(performBankCount) &&
        y >= bankButtonsTop && y < bankButtonsTop + bankButtonHeight) {
        input.selectBank(static_cast<std::size_t>((x - bankButtonsLeft) / bankButtonWidth));
        return true;
    }
    const int gridX = x - padsLeft;
    const int gridY = y - padsTop;
    if (gridX >= 0 && gridY >= 0 && gridX < padPitchX * static_cast<int>(performGroupSize) &&
        gridY < padPitchY * static_cast<int>(performGroupCount) &&
        gridX % padPitchX < padWidth && gridY % padPitchY < padHeight) {
        const auto group = static_cast<std::size_t>(gridY / padPitchY);
        const auto slot = static_cast<std::size_t>(gridX / padPitchX);
        input.selectPad(input.bank() * performBankSize + group * performGroupSize + slot);
        return true;
    }
    return false;
}

struct LibraryPanel {
    std::filesystem::path folder;
    std::vector<LibraryEntry> entries;
    std::size_t selected = 0;
    std::size_t first = 0;
    bool listed = false;

    void move(int direction) noexcept {
        if (entries.empty()) {
            return;
        }
        if (direction < 0 && selected > 0) {
            --selected;
        } else if (direction > 0 && selected + 1 < entries.size()) {
            ++selected;
        }
        if (selected < first) {
            first = selected;
        } else if (selected >= first + libraryVisibleRows) {
            first = selected - libraryVisibleRows + 1;
        }
    }
};

struct BrowserState {
    LibraryPanel files;
    LibraryPanel kits;
    std::string status;
    bool pendingAudio = false;
    bool stayAfterAudio = false;
    bool controller = false;
    std::size_t importPad = 0;
};

std::string_view sampleName(const char* path) {
    if (path == nullptr) {
        return "TEST CLIP";
    }
    const std::string_view filename{path};
    const auto leaf = filename.substr(filename.find_last_of("/\\") + 1);
    return leaf.substr(0, leaf.find_last_of('.'));
}

bool drawWaveform(SDL_Renderer* renderer, const Palette& palette, const Waveform& waveform,
                  int top, int height) {
    if (!fill(renderer, palette.surface, {7, top, 306, height}) || !setColor(renderer, palette.accent)) {
        return false;
    }
    const int center = top + height / 2;
    float peakLevel = 0.05F;
    for (const auto& peak : waveform) {
        peakLevel = std::max({peakLevel, -peak.minimum, peak.maximum});
    }
    const auto scale = [peakLevel, height](float value) {
        return static_cast<int>(std::lround(value * (height / 2 - 5) / peakLevel));
    };
    for (int column = 0; column < waveformColumns; ++column) {
        const auto& peak = waveform[static_cast<std::size_t>(column)];
        const int x = 12 + column * 2;
        if (SDL_RenderDrawLine(renderer, x, center - scale(peak.maximum),
                               x, center - scale(peak.minimum)) != 0) {
            return false;
        }
    }

    return true;
}

bool drawPerform(SDL_Renderer* renderer, const Palette& palette, const PerformPadInput& padInput,
                 const PerformWavPaths& paths, const Waveform& waveform, const PerformFont& font) {
    if (!drawWaveform(renderer, palette, waveform, 44, 43)) {
        return false;
    }
    const auto selected = padInput.selectedPad();
    const auto label = [&](std::string_view text, float x, int baseline, std::uint32_t color, int size) {
        return font.draw(renderer, text, x, baseline, color, size);
    };
    constexpr std::array keys{'J', 'I', 'K', 'L'};
    for (std::size_t position = 0; position < performBankSize; ++position) {
        const auto pad = padInput.bank() * performBankSize + position;
        const auto group = position / performGroupSize;
        const auto slot = position % performGroupSize;
        const int x = padsLeft + static_cast<int>(slot) * padPitchX;
        const int y = padsTop + static_cast<int>(group) * padPitchY;
        const bool currentGroup = group == padInput.group();
        const bool held = padInput.held(pad);
        const bool focused = pad == selected;
        const auto color = held || focused ? palette.background : palette.foreground;
        const auto base = held || focused ? palette.accent : palette.surface;
        std::array<char, 4> padNumber{};
        std::snprintf(padNumber.data(), padNumber.size(), "%02u", static_cast<unsigned>(position + 1));
        const char key[]{keys[slot], '\0'};
        auto sample = sampleName(paths[pad]).substr(0, 10);
        if (sample.size() == 3 && sample == padId(pad).data()) {
            sample = "WAV";
        }
        const float sampleX = x + 36 - PerformFont::inkWidth(sample, 9) * 0.5F;
        if (!fill(renderer, currentGroup || held ? palette.accent : palette.muted, {x, y, padWidth, padHeight}) ||
            !fill(renderer, base, {x + 1, y + 1, padWidth - 2, padHeight - 2}) ||
            !label(padNumber.data(), x + 4, y + 8, color, 6) ||
            !label(held ? "HELD" : currentGroup ? key : "", x + 53, y + 8, color, 6) ||
            !label(sample, sampleX, y + 19, color, 9)) {
            return false;
        }
    }

    return true;
}

// What the SEQ page shows: the main thread's editing copy and the playhead
// that audio publishes after each block.
struct SeqView {
    const Pattern& pattern; // the pattern being edited
    const SeqCursor& cursor;
    std::size_t bank;
    std::uint32_t playStep;
    bool playing;
    bool recording;
    std::size_t playingPattern; // differs from cursor.pattern while a switch waits for the bar
    int playingBpm;             // transport tempo: the playing pattern's, not the edited one's
};

bool drawSeq(SDL_Renderer* renderer, const Palette& palette, const PerformFont& font,
             const PerformWavPaths& paths, const SeqView& seq) {
    for (std::size_t line = 0; line < seqVisibleRows; ++line) {
        const auto row = seq.cursor.firstRow + line;
        const auto pad = seq.bank * performBankSize + row;
        const int y = seqTop + static_cast<int>(line) * seqRowPitch;
        const auto sample = sampleName(paths[pad]).substr(0, 7);
        if (!font.draw(renderer, sample, 7, y + 10, row == seq.cursor.row ? palette.accent : palette.foreground, 7)) {
            return false;
        }
        for (std::uint32_t step = 0; step < patternSteps; ++step) {
            const int x = seqCellX(step);
            const auto absolute = seq.cursor.bar * patternSteps + step;
            const int velocity = seq.pattern.velocityInStep(pad, absolute);
            const bool active = velocity != 0;
            const auto border = active ? palette.accent : step % 4 == 0 ? palette.muted : palette.surface;
            // Active cells fill from the bottom by velocity: 100 and above fill the
            // cell as in the mockup; the footer also shows the value.
            const int inner = seqCell - 2;
            const int level = active ? std::min(inner, std::max(1, velocity * inner / 100)) : 0;
            if (!fill(renderer, border, {x, y, seqCell, seqCell}) ||
                (level < inner && !fill(renderer, palette.surface, {x + 1, y + 1, inner, inner - level}))) {
                return false;
            }
            // Cursor: a frame around the cell, so it is visible on empty and active steps.
            if (row == seq.cursor.row && step == seq.cursor.step &&
                (seq.cursor.field == SeqField::None || seq.cursor.field == SeqField::Nudge) &&
                (!fill(renderer, palette.foreground, {x - 1, y - 1, seqCell + 2, 1}) ||
                 !fill(renderer, palette.foreground, {x - 1, y + seqCell, seqCell + 2, 1}) ||
                 !fill(renderer, palette.foreground, {x - 1, y, 1, seqCell}) ||
                 !fill(renderer, palette.foreground, {x + seqCell, y, 1, seqCell}))) {
                return false;
            }
        }
    }
    // Playhead: a bar above the playing column when its bar is the visible one.
    if (seq.playing && seq.playingPattern == seq.cursor.pattern && seq.playStep / patternSteps == seq.cursor.bar &&
        !fill(renderer, palette.accent, {seqCellX(seq.playStep % patternSteps), seqTop - 4, seqCell, 2})) {
        return false;
    }
    const auto mark = [&](SeqField field) { return seq.cursor.field == field ? '>' : ' '; };
    std::array<char, 40> settings{};
    std::snprintf(settings.data(), settings.size(), "%cBPM %d %cSW %d%% %cQ %d%% %cBARS %u", mark(SeqField::Bpm),
                  seq.pattern.bpm, mark(SeqField::Swing), seq.pattern.swing, mark(SeqField::Quantize),
                  seq.cursor.quantize, mark(SeqField::Bars), static_cast<unsigned>(seq.pattern.bars));
    // Title row: velocity under the cursor, visible bar and bank.
    const auto pad = seq.bank * performBankSize + seq.cursor.row;
    const int velocity = seq.pattern.velocityInStep(pad, seq.cursor.absoluteStep());
    std::array<char, 8> velocityText{'-', '-', '\0'};
    if (velocity != 0) {
        std::snprintf(velocityText.data(), velocityText.size(), "%d", velocity);
    }
    // Microtiming of the cursor cell in ticks; '>' while NUDGE edits it.
    std::array<char, 8> microText{'-', '-', '\0'};
    if (velocity != 0) {
        std::snprintf(microText.data(), microText.size(), "%+d",
                      seq.pattern.microInStep(pad, seq.cursor.absoluteStep()));
    }
    std::array<char, 48> position{};
    std::snprintf(position.data(), position.size(), "VEL %s %cMT %s  BAR %u/%u  BANK %c", velocityText.data(),
                  mark(SeqField::Nudge), microText.data(), static_cast<unsigned>(seq.cursor.bar + 1),
                  static_cast<unsigned>(seq.pattern.bars), static_cast<char>('A' + seq.bank));
    const std::string_view title{position.data()};
    return font.draw(renderer, settings.data(), 176, 205, palette.accent, 7) &&
           font.draw(renderer, title, 312 - PerformFont::inkWidth(title, 8), 37, palette.foreground, 8);
}

// The Chop mockup uses the same cursor red in every palette.
constexpr std::uint32_t chopCursorColor = 0xD26A55;

bool drawChop(SDL_Renderer* renderer, const Palette& palette, const PerformFont& font,
              const Waveform& waveform, const ChopEditor& chop, std::size_t selectedPad,
              const PerformWavPaths& paths) {
    const auto line = [&](std::string_view text, int baseline, std::uint32_t color) {
        return font.draw(renderer, text.substr(0, 63), 8, baseline, color, 8);
    };
    if (!drawWaveform(renderer, palette, waveform, chopWaveformTop, chopWaveformHeight)) {
        return false;
    }
    std::array<char, 128> first{}; // room for the worst case of every field; real lines stay under 59
    std::array<char, 72> second{};
    if (!chop.ready()) {
        std::snprintf(first.data(), first.size(), "NO WAV ON PAD %s", padId(selectedPad).data());
        return line(first.data(), 177, palette.foreground) &&
               line("LOAD ONE IN PERFORM WITH SHIFT + 2 OR SEL + L2", 193, palette.accent);
    }
    const auto region = chop.region();
    const auto viewStart = chop.viewStart();
    const auto viewLength = chop.viewLength();
    constexpr int markerTop = chopWaveformTop + 1;
    constexpr int markerBottom = chopWaveformTop + chopWaveformHeight;
    // Dashed lines at the region start, every slice boundary and the region end,
    // as in the mockup; boundaries outside the zoomed view are skipped.
    const auto count = chop.sliceCount();
    for (std::uint32_t boundary = 0; boundary <= count; ++boundary) {
        const auto frame = boundary < count ? chop.slice(boundary).start : region.end;
        const int x = chopMarkerX(frame, viewStart, viewLength);
        for (int y = markerTop; x >= 0 && y < markerBottom; y += 5) {
            if (!fill(renderer, palette.foreground, {x, y, 1, std::min(3, markerBottom - y)})) {
                return false;
            }
        }
    }
    const int cursorX = chopMarkerX(chop.cursor(), viewStart, viewLength);
    if (cursorX >= 0 && !fill(renderer, chopCursorColor, {cursorX, markerTop, 1, markerBottom - markerTop})) {
        return false;
    }
    // Frame steps and regions shorter than 1 ms are shown in frames so they never read as 0.000S.
    const bool frameStep = chop.step() >= ChopEditor::frameStep;
    const auto position = [&](std::uint32_t frame, bool frames) {
        std::array<char, 20> value{};
        if (frames) {
            std::snprintf(value.data(), value.size(), "%uFR", static_cast<unsigned>(frame));
        } else {
            std::snprintf(value.data(), value.size(), "%.3fS", static_cast<double>(frame) / chop.rate());
        }
        return value;
    };
    const auto length = region.end - region.start;
    std::array<char, 16> step{};
    if (!frameStep) {
        std::snprintf(step.data(), step.size(), "%u MS",
                      static_cast<unsigned>(ChopEditor::stepMilliseconds[chop.step()]));
    } else {
        std::snprintf(step.data(), step.size(), "1 FRAME");
    }
    // '>' marks the parameter that L2/R2 change; up/down move it. Lines stay under
    // 59 characters, the width of the 8 px font in the 306 px panel.
    const auto mark = [&](ChopParam parameter) { return chop.parameter() == parameter ? '>' : ' '; };
    std::snprintf(first.data(), first.size(), "CURSOR %s / LEN %s /%cSTEP %s /%cZOOM %uX",
                  position(chop.cursor(), frameStep).data(),
                  position(length, frameStep || length < chop.rate() / 1000).data(), mark(ChopParam::Step),
                  step.data(), mark(ChopParam::Zoom), static_cast<unsigned>(chop.zoom()));
    const auto source = padId(chop.sourcePad());
    std::array<char, 16> mode{};
    std::snprintf(mode.data(), mode.size(), "%s%s%s%s%s", chop.reverse() || chop.loop() || chop.gate() ? " " : "",
                  chop.reverse() ? "R" : "", chop.loop() ? "L" : "", chop.gate() ? "G" : "",
                  chop.choke() != 0 ? (std::string{" C"} + std::to_string(chop.choke())).c_str() : "");
    if (chop.assigning()) {
        const auto target = padId(chop.target());
        const auto current = paths[chop.target()] == nullptr ? std::string_view{"EMPTY PAD"}
                                                             : sampleName(paths[chop.target()]).substr(0, 18);
        const auto last = padId(std::min<std::size_t>(chop.target() + count - 1, performPadCount - 1));
        if (count > 1 && !chop.targetsFit()) {
            std::snprintf(second.data(), second.size(), "%u SLICES DO NOT FIT FROM %s", static_cast<unsigned>(count),
                          target.data());
        } else if (count > 1) {
            std::snprintf(second.data(), second.size(), "ASSIGN %u SLICES %+d%s TO %s-%s", static_cast<unsigned>(count),
                          chop.pitch(), mode.data(), target.data(), last.data());
        } else if (chop.target() == chop.sourcePad()) {
            std::snprintf(second.data(), second.size(), "UPDATE %s PITCH %+d%s", source.data(), chop.pitch(),
                          mode.data());
        } else {
            std::snprintf(second.data(), second.size(), "ASSIGN %s %+d%s TO %s / %s%.*s", source.data(),
                          chop.pitch(), mode.data(), target.data(), paths[chop.target()] == nullptr ? "" : "REPLACES ",
                          static_cast<int>(current.size()), current.data());
        }
    } else {
        std::array<char, 8> choke{};
        if (chop.choke() == 0) {
            std::snprintf(choke.data(), choke.size(), "OFF");
        } else {
            std::snprintf(choke.data(), choke.size(), "%d", chop.choke());
        }
        std::snprintf(second.data(), second.size(), "%s%cPITCH %+d%cREV %s%cLOOP %s%cGATE %s%cCHOKE %s%cSLICES %02d",
                      source.data(), mark(ChopParam::Pitch), chop.pitch(),
                      mark(ChopParam::Reverse), chop.reverse() ? "ON" : "OFF",
                      mark(ChopParam::Loop), chop.loop() ? "ON" : "OFF",
                      mark(ChopParam::Gate), chop.gate() ? "ON" : "OFF", mark(ChopParam::Choke), choke.data(),
                      mark(ChopParam::Slices), chop.slices());
    }
    return line(first.data(), 177, palette.foreground) && line(second.data(), 193, palette.accent);
}

bool drawWorkspacePreview(SDL_Renderer* renderer, const Palette& palette, WorkspacePage page,
                          const PerformFont& font, const PerformWavPaths& paths,
                          std::size_t selectedPad, const Waveform& waveform, const VirtualKeyboard& keyboard,
                          const BrowserState& browser, const ChopEditor& chop, const SeqView& seq) {
    const auto text = [&](std::string_view label, int x, int baseline, int size = 8) {
        return font.draw(renderer, label, x, baseline, palette.foreground, size);
    };
    if (page == WorkspacePage::Chop) {
        return drawChop(renderer, palette, font, waveform, chop, selectedPad, paths);
    }
    if (page == WorkspacePage::Seq) {
        return drawSeq(renderer, palette, font, paths, seq);
    }
    if (page == WorkspacePage::Fx || page == WorkspacePage::Mix) {
        constexpr std::array<std::string_view, 7> effects{
            "COMP", "DRIVE", "WOW", "FLUTTER", "NOISE", "TONE", "MIX"
        };
        const bool mixer = page == WorkspacePage::Mix;
        const int rows = mixer ? 8 : static_cast<int>(effects.size());
        for (int row = 0; row < rows; ++row) {
            const int y = 61 + row * 18;
            const auto index = static_cast<std::size_t>(row);
            const auto name = mixer ? sampleName(paths[index]).substr(0, 10) : effects[index];
            if (!text(name, 9, y + 8) || !fill(renderer, palette.surface, {74, y, 195, 10}) ||
                !text("--", 291, y + 8)) {
                return false;
            }
        }
        return true;
    }

    if (page == WorkspacePage::Record) {
        return fill(renderer, palette.surface, {7, 44, 306, 70}) &&
               fill(renderer, palette.muted, {12, 79, 296, 1}) &&
               text("INPUT MONITOR", 8, 135) &&
               fill(renderer, palette.surface, {8, 145, 304, 10}) &&
               text("CAPTURE PREVIEW / INPUT OFF", 8, 180);
    }
    if (page == WorkspacePage::Keyboard) {
        const auto draft = keyboard.draft();
        if (!fill(renderer, palette.surface, {7, 44, 306, 23}) ||
            !text(draft.empty() ? "PROJECT NAME" : draft, 13, 59, 10)) {
            return false;
        }
        for (std::size_t index = 0; index < virtualKeys.size(); ++index) {
            const int x = keyLeft + static_cast<int>(index % keyColumns) * keyPitchX;
            const int y = keyTop + static_cast<int>(index / keyColumns) * keyPitchY;
            const bool selected = static_cast<int>(index) == keyboard.selected();
            if (!fill(renderer, selected ? palette.accent : palette.surface, {x, y, keyWidth, keyHeight}) ||
                !font.draw(renderer, virtualKeys.substr(index, 1), x + 14, y + 12,
                           selected ? palette.background : palette.foreground, 9)) {
                return false;
            }
        }
        return fill(renderer, palette.surface, {8, 196, 88, 12}) &&
               fill(renderer, palette.surface, {100, 196, 88, 12}) &&
               text("ENTER CONFIRM", 12, 205) && text("K CANCEL", 104, 205);
    }

    if (isWavBrowser(page) || page == WorkspacePage::Projects) {
        const bool file = isWavBrowser(page);
        const auto& panel = file ? browser.files : browser.kits;
        const auto title = file ? panel.folder.filename().string() : std::string{"SAVED KITS"};
        if (!text(title.empty() ? "ROOT" : std::string_view{title}.substr(0, 40), 8, 54, 8)) {
            return false;
        }
        if (page == WorkspacePage::File && !text(padId(browser.importPad).data(), 286, 54, 8)) {
            return false;
        }
        if (panel.entries.empty()) {
            return text(panel.listed ? "NO ENTRIES" : "READING FOLDER", 8, 77);
        }
        for (std::size_t line = 0; line < libraryVisibleRows && panel.first + line < panel.entries.size(); ++line) {
            const auto row = panel.first + line;
            const auto& entry = panel.entries[row];
            const int y = libraryListTop + static_cast<int>(line) * libraryRowHeight;
            const bool selected = row == panel.selected;
            const auto color = selected ? palette.background : palette.foreground;
            if (!fill(renderer, selected ? palette.accent : palette.surface, {7, y, 306, libraryRowHeight - 2}) ||
                !font.draw(renderer, selected ? ">" : "", 11, y + 12, color, 8) ||
                !font.draw(renderer, std::string_view{entry.name}.substr(0, 48), 19, y + 12, color, 8) ||
                !font.draw(renderer, file && entry.directory ? "DIR" : "", 291, y + 12, color, 7)) {
                return false;
            }
        }
        return true;
    }

    std::span<const std::string_view> rows;
    constexpr std::array<std::string_view, 6> settings{
        "APPEARANCE", "AUDIO", "CONTROLLER", "STORAGE", "PERFORMANCE", "SYSTEM"
    };
    constexpr std::array<std::string_view, 5> presets{
        "DUSTY SOUL", "CLEAN PRESSING", "BEDROOM TAPE", "BOOM BAP PUNCH", "JAZZ ECHO"
    };
    constexpr std::array<std::string_view, 4> system{"HOST DESKTOP", "VIDEO 640 X 480", "AUDIO", "STORAGE"};
    constexpr std::array<std::string_view, 5> groove{"PROFILE", "SWING", "QUANTIZATION", "KICK OFFSET", "SNARE OFFSET"};
    constexpr std::array<std::string_view, 5> midi{"INPUT", "CHANNEL", "CLOCK", "MAPPING", "MIDI THRU"};
    constexpr std::array<std::string_view, 5> power{"PERFORMANCE PROFILE", "BUFFER", "VOICES", "FPS", "BATTERY"};
    constexpr std::array<std::string_view, 6> profiles{
        "CLEAN", "DUSTY 12", "POCKET 8", "UNDERGROUND", "WARM TAPE", "VINYL SOUL"
    };
    switch (page) {
        case WorkspacePage::Settings: rows = settings; break;
        case WorkspacePage::Presets: rows = presets; break;
        case WorkspacePage::System: rows = system; break;
        case WorkspacePage::Groove: rows = groove; break;
        case WorkspacePage::Midi: rows = midi; break;
        case WorkspacePage::Power: rows = power; break;
        case WorkspacePage::SoundProfile: rows = profiles; break;
        default: return false;
    }

    for (std::size_t row = 0; row < rows.size(); ++row) {
        const int y = 46 + static_cast<int>(row) * 25;
        if (!fill(renderer, palette.surface, {7, y, 306, 22}) || !text(rows[row], 13, y + 14, 9)) {
            return false;
        }
    }
    return true;
}

bool drawSong(SDL_Renderer* renderer, const Palette& palette, const PerformFont& font,
              const SongEditor& song, const std::optional<audio::AudioOutput::ChainPlayback>& playback) {
    std::array<char, 36> line{};
    if (playback) {
        std::snprintf(line.data(), line.size(), "PLAY %02u  PTN%02u  %d BPM",
                      static_cast<unsigned>(playback->entry + 1), static_cast<unsigned>(playback->slot + 1),
                      playback->bpm);
        if (!font.draw(renderer, line.data(), 74, 37, palette.accent, 8)) {
            return false;
        }
    }
    if (song.chain.count == 0) {
        return font.draw(renderer, "CHAIN EMPTY", 12, 62, palette.foreground, 9);
    }
    constexpr std::size_t visible = 9;
    const auto first = song.selected < visible ? 0 : song.selected - visible + 1;
    const auto end = std::min(song.chain.count, first + visible);
    for (auto i = first; i < end; ++i) {
        const auto baseline = 60 + static_cast<int>(i - first) * 15;
        const bool selected = i == song.selected;
        std::snprintf(line.data(), line.size(), "%s %02u   PTN%02u", selected ? ">" : " ",
                      static_cast<unsigned>(i + 1), static_cast<unsigned>(song.chain.slots[i] + 1));
        if (!font.draw(renderer, line.data(), 12, baseline, selected ? palette.accent : palette.foreground, 9)) {
            return false;
        }
    }
    return true;
}

bool drawWorkspace(SDL_Renderer* renderer, const Palette& palette, WorkspacePage page,
                   const PerformPadInput& padInput, const audio::AudioOutput& audioOutput,
                   const Waveform& fallback, const PerformFont& font,
                   const VirtualKeyboard& keyboard, const BrowserState& browser, const ChopEditor& chop,
                   const SeqView& seq, const SongEditor& song,
                   const std::optional<audio::AudioOutput::ChainPlayback>& chainPlayback) {
    const auto label = [&](std::string_view text, float x, int baseline, std::uint32_t color, int size) {
        return font.draw(renderer, text, x, baseline, color, size);
    };
    const auto index = static_cast<std::size_t>(page);
    const auto& kit = audioOutput.kit();
    PerformWavPaths paths{};
    for (std::size_t i = 0; i < paths.size(); ++i) {
        paths[i] = kit[i] ? kit[i].asset->name.c_str() : nullptr;
    }
    const char bankLabel[]{'B', 'A', 'N', 'K', ' ', static_cast<char>('A' + padInput.bank()), '\0'};
    const char groupLabel[]{'G', static_cast<char>('1' + padInput.group()), '\0'};
    std::array<char, 20> rate{};
    std::array<char, 12> block{};
    if (audioOutput.available()) {
        std::snprintf(rate.data(), rate.size(), "%d HZ", audioOutput.sampleRate());
        std::snprintf(block.data(), block.size(), "%u FR", static_cast<unsigned>(audioOutput.blockFrames()));
    }
    // SEQ shows the transport as in the mockup: tempo, pattern and play state.
    const bool seqPage = page == WorkspacePage::Seq;
    if (seqPage) {
        std::snprintf(rate.data(), rate.size(), "%d BPM", seq.playingBpm);
        std::snprintf(block.data(), block.size(), "%s%s", seq.recording ? "REC " : "", seq.playing ? "PLAY" : "STOP");
    }
    // PTN of the edited pattern; "PTN01>02" while a switch waits for the next bar.
    std::array<char, 16> patternLabel{};
    if (chainPlayback) {
        std::snprintf(patternLabel.data(), patternLabel.size(), "SONG PTN%02u",
                      static_cast<unsigned>(chainPlayback->slot + 1));
    } else if (seq.playingPattern != seq.cursor.pattern) {
        std::snprintf(patternLabel.data(), patternLabel.size(), "%sPTN%02u>%02u",
                      seq.cursor.field == SeqField::Pattern ? ">" : "", static_cast<unsigned>(seq.playingPattern + 1),
                      static_cast<unsigned>(seq.cursor.pattern + 1));
    } else {
        std::snprintf(patternLabel.data(), patternLabel.size(), "%sPTN%02u",
                      seq.cursor.field == SeqField::Pattern ? ">" : "", static_cast<unsigned>(seq.cursor.pattern + 1));
    }
    const std::string_view blockLabel{block.data()};
    if (!fill(renderer, palette.background, {0, 0, width, height}) ||
        !fill(renderer, palette.surface, {0, 0, width, 24}) ||
        !label("POCKET LO-FI", 7, 15, palette.accent, 10) ||
        !label(audioOutput.available() || seqPage ? rate.data() : "AUDIO OFF", 135, 15, palette.foreground, 9) ||
        !label(seqPage ? std::string_view{patternLabel.data()} : std::string_view{groupLabel}, 212, 15,
               palette.foreground, 8) ||
        !label(blockLabel, 312 - PerformFont::inkWidth(blockLabel, 8), 15, palette.foreground, 8) ||
        !label(workspaceTitles[index], 7, 37, palette.accent, 10)) {
        return false;
    }

    if (page == WorkspacePage::Perform) {
        for (std::size_t bank = 0; bank < performBankCount; ++bank) {
            const int x = bankButtonsLeft + static_cast<int>(bank) * bankButtonWidth;
            const bool current = padInput.bank() == bank;
            const char bankKey[]{static_cast<char>('A' + bank), '\0'};
            if (!fill(renderer, current ? palette.accent : palette.surface,
                      {x, bankButtonsTop, bankButtonWidth - 1, bankButtonHeight}) ||
                !label(bankKey, x + 9, 37, current ? palette.background : palette.foreground, 8)) {
                return false;
            }
        }
    } else if (page == WorkspacePage::WavPicker) {
        const auto target = std::string{"PAD "} + padId(browser.importPad).data();
        if (!label(target, 312 - PerformFont::inkWidth(target, 8), 37, palette.accent, 8)) {
            return false;
        }
    } else if (page != WorkspacePage::Seq && !label(bankLabel, 312 - PerformFont::inkWidth(bankLabel, 8), 37,
                       palette.foreground, 8)) {
        return false;
    }

    const auto selected = padInput.selectedPad();
    const bool perform = page == WorkspacePage::Perform;
    // Perform shows what the pad plays; Chop shows the whole source with its markers
    // and stays empty without a WAV, since the test clip cannot be chopped.
    static constexpr Waveform emptyWaveform{};
    // Zoomed Chop views summarize only the visible frames, on main.
    Waveform zoomed{};
    if (page == WorkspacePage::Chop && kit[selected] && chop.ready() && chop.zoom() > 1) {
        const auto& clip = kit[selected].asset->clip;
        if (const auto view = mapRegion({chop.viewStart(), chop.viewStart() + chop.viewLength()},
                                        clip.sourceFrames(), clip.frames())) {
            clip.summarize(zoomed, *view);
        }
    }
    const auto& waveform = page == WorkspacePage::Chop && kit[selected] && chop.ready() && chop.zoom() > 1 ? zoomed
        : !kit[selected] ? (page == WorkspacePage::Chop ? emptyWaveform : fallback)
        : page == WorkspacePage::Chop ? kit[selected].asset->waveform : kit[selected].waveform();
    if (perform ? !drawPerform(renderer, palette, padInput, paths, waveform, font)
                : page == WorkspacePage::Song ? !drawSong(renderer, palette, font, song, chainPlayback)
                : !drawWorkspacePreview(renderer, palette, page, font, paths, selected, waveform, keyboard,
                                        browser, chop, seq)) {
        return false;
    }

    for (const auto& link : pageLinks) {
        if (link.source == page &&
            (!fill(renderer, palette.surface, {link.x, linkTop, linkWidth, 12}) ||
             !label(link.label, link.x + 4, linkTop + 9, palette.accent, 7))) {
            return false;
        }
    }
    if (page == WorkspacePage::Projects || isWavBrowser(page)) {
        const bool project = page == WorkspacePage::Projects;
        const auto action = project ? "F2 SAVE" : "F2 PARENT";
        if (!fill(renderer, palette.surface, {90, linkTop, linkWidth, 12}) ||
            !label(action, 94, linkTop + 9, palette.accent, 7)) {
            return false;
        }
        if (project && !keyboard.confirmed().empty() &&
            !label(keyboard.confirmed().substr(0, 31), 175, 205, palette.foreground, 7)) {
            return false;
        }
    }

    std::array<char, 68> operationPrompt{};
    if (seqPage) {
        const auto source = static_cast<unsigned>(seq.cursor.pattern + 1);
        const auto target = static_cast<unsigned>(seq.cursor.copyTarget + 1);
        const auto* confirm = browser.controller ? "A CONFIRM   B CANCEL" : "L CONFIRM   K CANCEL";
        switch (seq.cursor.dialog) {
            case SeqDialog::CopyTarget:
                std::snprintf(operationPrompt.data(), operationPrompt.size(), "COPY PTN%02u TO PTN%02u   %s",
                              source, target, browser.controller ? "DPAD   A OK   B CANCEL" : "ARROWS   L OK   K CANCEL");
                break;
            case SeqDialog::Replace:
                std::snprintf(operationPrompt.data(), operationPrompt.size(), "REPLACE PTN%02u?   %s", target, confirm);
                break;
            case SeqDialog::Clear:
                std::snprintf(operationPrompt.data(), operationPrompt.size(), "CLEAR PTN%02u?   %s", source, confirm);
                break;
            case SeqDialog::None: break;
        }
    }
    if (page == WorkspacePage::Song && song.confirmingDelete) {
        std::snprintf(operationPrompt.data(), operationPrompt.size(), "DELETE ENTRY %02u?   %s",
                      static_cast<unsigned>(song.selected + 1),
                      browser.controller ? "A CONFIRM   B CANCEL" : "L CONFIRM   K CANCEL");
    }
    const auto hint = perform ? (browser.controller ? "DPAD PAD   SEL + L2 LOAD WAV"
                                                   : "ARROWS PAD / BANK   SHIFT + 2 LOAD WAV")
        : page == WorkspacePage::Keyboard ? "ARROWS MOVE   L KEY   I DEL   J SPACE"
        : isWavBrowser(page) ? (browser.controller ? "DPAD BROWSE   A OPEN / ASSIGN   B BACK"
                                                          : "ARROWS BROWSE   ENTER ASSIGN   K BACK")
        : page == WorkspacePage::Projects ? "ARROWS BROWSE   ENTER OPEN   F1 NAME   F2 SAVE"
        : page == WorkspacePage::Song
            ? (browser.controller ? "DPAD EDIT  A ADD  X DEL  B BACK  START PLAY/STOP"
                                  : "ARROWS EDIT  L ADD  I DEL  K BACK  SPACE PLAY/STOP")
        : seqPage && seq.cursor.field == SeqField::Pattern
            ? (browser.controller ? "DPAD PATTERN   X NEXT   Y SONG   B DONE"
                                  : "ARROWS PATTERN   I NEXT   J SONG   K DONE")
        : seqPage && seq.cursor.field == SeqField::Copy
            ? (browser.controller ? "A COPY PATTERN   X NEXT   B DONE" : "L COPY PATTERN   I NEXT   K DONE")
        : seqPage && seq.cursor.field == SeqField::Clear
            ? (browser.controller ? "A CLEAR PATTERN   X NEXT   B DONE" : "L CLEAR PATTERN   I NEXT   K DONE")
        : page == WorkspacePage::Seq && seq.cursor.field != SeqField::None
            ? (browser.controller ? "DPAD CHANGE   X NEXT   B DONE" : "ARROWS CHANGE   I NEXT   K DONE")
        : page == WorkspacePage::Seq
            ? (browser.controller ? "A STEP  B DEL  X EDIT  Y PREVIEW  START PLAY  SEL+START REC"
                                  : "L STEP  K DEL  I EDIT  J PREVIEW  SPACE PLAY  SHIFT+SPACE REC")
        : page == WorkspacePage::Chop && !chop.ready() ? (browser.controller ? "SEL + Y PERFORM" : "ESC PERFORM")
        : page == WorkspacePage::Chop && chop.assigning()
            ? (browser.controller ? "DPAD TARGET   A CONFIRM   B CANCEL" : "ARROWS TARGET   L CONFIRM   K CANCEL")
        : page == WorkspacePage::Chop
            ? (chop.nextMarker() == ChopMarker::Start
                   ? (browser.controller ? "A PREVIEW  B STOP  X MARK START  Y ASSIGN  UP/DOWN + L2/R2 EDIT"
                                         : "L PREVIEW  K STOP  I MARK START  J ASSIGN  UP/DOWN + 2/4 EDIT")
                   : (browser.controller ? "A PREVIEW  B STOP  X MARK END  Y ASSIGN  UP/DOWN + L2/R2 EDIT"
                                         : "L PREVIEW  K STOP  I MARK END  J ASSIGN  UP/DOWN + 2/4 EDIT"))
        : workspaceParent(page) == page ? "PREVIEW   TAB NEXT   SHIFT TAB BACK   ESC PERFORM"
        : "PREVIEW   TAB NEXT   ESC BACK";
    if (!fill(renderer, palette.surface, {0, 210, width, 14}) ||
        !label(operationPrompt[0] != '\0' ? std::string_view{operationPrompt.data()} :
                   browser.status.empty() ? std::string_view{hint} :
                   std::string_view{browser.status}.substr(0, 67), 7, 219, palette.foreground, 7)) {
        return false;
    }
    if (page == WorkspacePage::WavPicker) {
        const auto cancel = browser.controller ? "B BACK / EXIT" : "ESC CANCEL";
        return fill(renderer, palette.surface, {0, tabTop, 96, height - tabTop}) &&
               label(cancel, 7, 235, palette.foreground, 8);
    }
    for (std::size_t i = 0; i < workspaceTabs.size(); ++i) {
        const int x = static_cast<int>(i) * tabWidth;
        const auto tab = workspaceLabels[i];
        const bool current = workspaceTabs[i] == workspaceParent(page);
        if (!fill(renderer, current ? palette.accent : palette.surface, {x, tabTop, tabWidth - 1, 15}) ||
            !label(tab, x + tabWidth / 2 - PerformFont::inkWidth(tab, 8) * 0.5F,
                   235, current ? palette.background : palette.foreground, 8)) {
            return false;
        }
    }
    return true;
}

bool verifyFrame(SDL_Renderer* renderer, const Palette& palette, bool perform) {
    int logicalWidth = 0;
    int logicalHeight = 0;
    SDL_RenderGetLogicalSize(renderer, &logicalWidth, &logicalHeight);
    float scaleX = 0;
    float scaleY = 0;
    SDL_RenderGetScale(renderer, &scaleX, &scaleY);
    const char* quality = SDL_GetHint(SDL_HINT_RENDER_SCALE_QUALITY);
    if (logicalWidth != width || logicalHeight != height ||
        SDL_RenderGetIntegerScale(renderer) != SDL_TRUE ||
        scaleX < 2 || scaleY != scaleX || quality == nullptr ||
        std::string_view{quality} != "0") {
        SDL_SetError("Unexpected logical size, integer scale or filtering");
        return false;
    }

    if (perform) {
        int pixelWidth = 0;
        int pixelHeight = 0;
        if (SDL_GetRendererOutputSize(renderer, &pixelWidth, &pixelHeight) != 0 ||
            pixelWidth != width * 2 || pixelHeight != height * 2 || scaleX != 2) {
            SDL_SetError("Unexpected Perform preview resolution");
            return false;
        }
    }

    // Read across the boundary of the top accent bar to check adjacent rows.
    SDL_Rect viewport{};
    SDL_RenderGetViewport(renderer, &viewport);
    const int scale = static_cast<int>(scaleX);
    const SDL_Rect region{(viewport.x + 20) * scale,
                          (viewport.y + (perform ? 24 : 20)) * scale - 1, 1, 2};
    std::array<Uint32, 2> pixels{};
    if (SDL_RenderReadPixels(renderer, &region, SDL_PIXELFORMAT_ARGB8888,
                             pixels.data(), sizeof(Uint32)) != 0) {
        return false;
    }
    if ((pixels[0] & 0xffffff) != (perform ? palette.surface : palette.accent) ||
        (pixels[1] & 0xffffff) != (perform ? palette.background : palette.surface)) {
        SDL_SetError("Unexpected pixels at the accent boundary");
        return false;
    }
    return true;
}
}

int runWindow(std::string_view theme, bool smokeTest, bool anbernicDevelopment,
              bool performDevelopment, const PerformWavPaths& padWavPaths, const PerformWavPaths& padLabels, const char* dataRoot,
              const char* startupKit, bool latencyProbe, int audioFrames) {
    SDL_SetMainReady();
    // The diagnostic should show controller activity even before the window has focus.
    SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1", SDL_HINT_DEFAULT);
    if (SDL_InitSubSystem(subsystems) != 0) {
        return reportError();
    }
    const SdlSession session;
    input::Diagnostics inputs{(anbernicDevelopment || performDevelopment) ? input::anbernicProfile
                                                                          : input::developmentProfile,
                              !performDevelopment};
    audio::AudioOutput audioOutput;
    const bool localWav = startupKit != nullptr ||
        std::any_of(padWavPaths.begin(), padWavPaths.end(), [](const char* path) { return path != nullptr; });
    const auto audioMode = performDevelopment ? audio::AudioOutput::Mode::Perform
                                              : audio::AudioOutput::Mode::Diagnostic;
    std::vector<Pattern> startupPatterns(maxPatterns); // From --kit (ADR-023, ADR-024).
    PatternChain startupSong{};                         // From --kit (ADR-028).
    if (!smokeTest || localWav) {
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
            std::fprintf(stderr, "SDL audio unavailable: %s\n", SDL_GetError());
        } else if (!audioOutput.open(padWavPaths, audioMode, padLabels, audioFrames)) {
            if (localWav) {
                std::fprintf(stderr, "%s: %s\n", audioOutput.status(), SDL_GetError());
            } else {
                std::fprintf(stderr, "SDL audio device unavailable: %s\n", SDL_GetError());
            }
        }
        if (performDevelopment && audioOutput.available()) {
            std::printf("%s\n", audioOutput.status());
            std::fflush(stdout);
        }
        if (localWav && !audioOutput.available()) {
            return 1;
        }
        if (startupKit != nullptr) {
            // Prepared at the negotiated rate; pads given with --pad keep priority.
            storage::KitLayout layout;
            audio::KitAssets kit;
            std::string error;
            if (!storage::loadKitLayout(startupKit, layout, error) ||
                !storage::prepareKitLayout(layout, audioOutput.sampleRate(), kit, error) ||
                !storage::loadKitPatterns(startupKit, startupPatterns, error) ||
                !storage::loadKitSong(startupKit, startupSong, error)) {
                std::fprintf(stderr, "%s\n", error.c_str());
                return 1;
            }
            auto merged = audioOutput.kit();
            for (std::size_t pad = 0; pad < merged.size(); ++pad) {
                if (padWavPaths[pad] == nullptr) {
                    merged[pad] = std::move(kit[pad]);
                }
            }
            if (!audioOutput.submitKit(std::move(merged))) {
                std::fputs("Startup kit exceeds the audio memory limit\n", stderr);
                return 1;
            }
            for (int wait = 0; audioOutput.kitPending() && wait < 2000; ++wait) {
                SDL_Delay(1);
            }
            if (audioOutput.kitPending()) {
                std::fputs("Audio did not accept the startup kit\n", stderr);
                return 1;
            }
            audioOutput.retireKit();
        }
    }
    const auto& palette = paletteFor(theme);
    const auto title = std::string{"Pocket Lo-Fi | "} +
        (performDevelopment ? "Perform | " : "") + std::string{palette.name};

    std::string placementFile;
    DataFolders dataFolders;
    if (!smokeTest || dataRoot != nullptr) {
        std::filesystem::path root;
        if (dataRoot != nullptr) {
            root = dataRoot;
        } else if (char* directory = SDL_GetPrefPath("PocketLoFi", "PocketLoFi")) {
            root = directory;
            SDL_free(directory);
        }
        if (performDevelopment) {
            std::string error;
            auto folders = prepareDataFolders(root, error);
            if (!folders) {
                std::fprintf(stderr, "%s\n", error.c_str());
                return 1;
            }
            dataFolders = std::move(*folders);
            root = dataFolders.root;
        }
        if (!smokeTest && !root.empty()) {
            const auto placement = root / "window-position.txt";
            std::error_code error;
            if (!std::filesystem::is_symlink(std::filesystem::symlink_status(placement, error))) {
                placementFile = placement.string();
            }
        }
    }
    const auto& kitFolder = dataFolders.kits;
    const auto& sampleRoot = dataFolders.samples;
    const auto placement = smokeTest ? WindowPosition{SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED}
                                     : initialPosition(placementFile);
    std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window{
        SDL_CreateWindow(title.c_str(), placement.x, placement.y,
                         width * 2, height * 2,
                         (anbernicDevelopment || performDevelopment) ? 0 : SDL_WINDOW_ALLOW_HIGHDPI),
        SDL_DestroyWindow
    };
    if (!window) {
        return reportError();
    }

    SDL_SetHintWithPriority(SDL_HINT_RENDER_SCALE_QUALITY, "0", SDL_HINT_OVERRIDE);
    std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer{
        SDL_CreateRenderer(window.get(), -1, 0), SDL_DestroyRenderer
    };
    std::optional<PerformFont> performFont;
    if (performDevelopment && renderer) {
        performFont.emplace(renderer.get());
        if (!performFont->ready()) {
            return reportError();
        }
    }
    PerformPadInput padInput{input::developmentProfile.holdMilliseconds};
    Waveform fallback{};
    if (performDevelopment && audioOutput.available()) {
        audioOutput.summarizeFallback(fallback);
    }
    auto page = WorkspacePage::Perform;
    VirtualKeyboard keyboard;
    DesktopLibrary library{dataFolders};
    BrowserState browser;
    ChopEditor chop;
    // Trigger identifier of each held pad, so its release stops only that press.
    std::array<std::uint32_t, performPadCount> heldTriggers{};
    HoldGesture startHold;
    // Main's editing copies of PTN01..PTN16; audio gets snapshots of the playing
    // one (ADR-023, ADR-024). seqCursor.pattern is the edited pattern.
    std::vector<Pattern> patterns = startupPatterns;
    SeqCursor seqCursor;
    SongEditor song;
    song.chain = startupSong;
    bool patternDirty = patterns.front().count != 0;
    std::uint64_t patternGeneration = 0;
    const auto editedPatternIdentity = [&] {
        return patternGeneration * maxPatterns + seqCursor.pattern;
    };
    std::size_t playingPattern = 0;
    bool switchQueued = false;   // the next submit is a switch at the next bar
    bool awaitingSwitch = false; // submitted; audio switches on the bar line
    std::size_t awaitedPattern = 0;
    // Play waits until the latest edit is published, so it never starts on a stale tempo.
    bool playRequested = false;
    bool startingTransport = false; // protects the active slot until audio acknowledges Play
    std::optional<std::size_t> drawnChainEntry;
    std::uint32_t drawnStep = patternSteps;
    const audio::PerformAsset* chopAsset = nullptr;
    browser.files.folder = sampleRoot;
    browser.controller = inputs.mapped();
    browser.kits.folder = kitFolder;
    const auto drawFrame = [&] {
        const auto playback = audioOutput.chainPlayback();
        return performDevelopment ? drawWorkspace(renderer.get(), palette, page, padInput, audioOutput, fallback, *performFont, keyboard, browser, chop,
                                                  SeqView{patterns[seqCursor.pattern], seqCursor, padInput.bank(), audioOutput.playStep(),
                                                          audioOutput.playing(), audioOutput.recording() && !audioOutput.chainBusy(),
                                                          playback ? playback->slot : playingPattern,
                                                          playback ? playback->bpm : patterns[playingPattern].bpm},
                                                  song, playback) :
                                    drawDiagnostics(renderer.get(), palette, inputs, audioOutput);
    };
    if (!renderer || SDL_RenderSetLogicalSize(renderer.get(), width, height) != 0 ||
        SDL_RenderSetIntegerScale(renderer.get(), SDL_TRUE) != 0 ||
        !drawFrame() ||
        (smokeTest && !verifyFrame(renderer.get(), palette, performDevelopment))) {
        return reportError();
    }
    SDL_RenderPresent(renderer.get());
    if (performDevelopment && !smokeTest) {
        int pixelWidth = 0;
        int pixelHeight = 0;
        if (SDL_GetRendererOutputSize(renderer.get(), &pixelWidth, &pixelHeight) == 0) {
            std::printf("PERFORM VIDEO %d x %d\n", pixelWidth, pixelHeight);
            std::fflush(stdout);
        }
    }
    savePosition(window.get(), placementFile);

    if (smokeTest) {
        if (performDevelopment) {
            for (std::size_t view = 0; view < workspaceTitles.size(); ++view) {
                page = static_cast<WorkspacePage>(view);
                if (!drawFrame() || !verifyFrame(renderer.get(), palette, true)) {
                    return reportError();
                }
                if (page == WorkspacePage::WavPicker) {
                    continue;
                }
                const auto tab = static_cast<int>(workspaceParent(page));
                const SDL_Rect cell{(tab * tabWidth + 2) * 2, (tabTop + 1) * 2, 1, 1};
                Uint32 color = 0;
                if (SDL_RenderReadPixels(renderer.get(), &cell, SDL_PIXELFORMAT_ARGB8888,
                                         &color, sizeof(color)) != 0 ||
                    (color & 0xffffff) != palette.accent) {
                    SDL_SetError("Missing active workspace tab");
                    return reportError();
                }
            }
        }
        SDL_Event quit{};
        quit.type = SDL_QUIT;
        if (SDL_PushEvent(&quit) != 1) {
            return reportError();
        }
    }

    const auto listCurrentPage = [&] {
        if (library.busy() || browser.pendingAudio) {
            return;
        }
        if (isWavBrowser(page) && !browser.files.listed) {
            library.list(browser.files.folder, false);
        } else if (page == WorkspacePage::Projects && !browser.kits.listed && !kitFolder.empty()) {
            library.list(kitFolder, true);
        }
    };
    // Chop edits the selected pad and starts from the region that pad plays.
    const auto beginChop = [&] {
        chop.clear();
        chopAsset = nullptr;
        const auto pad = padInput.selectedPad();
        const auto& kitPad = audioOutput.kit()[pad];
        if (kitPad) {
            const auto& clip = kitPad.asset->clip;
            if (chop.begin(pad, clip.sourceFrames(), clip.sourceRate(), kitPad.region, kitPad.pitch,
                           kitPad.reverse, kitPad.loop, kitPad.gate, kitPad.choke)) {
                chopAsset = kitPad.asset.get();
            }
        }
    };
    const auto navigate = [&](WorkspacePage destination) {
        if (page != destination) {
            padInput.cancelHeld();
            seqCursor.dialog = SeqDialog::None;
            song.confirmingDelete = false;
            page = destination;
            if (page == WorkspacePage::Chop) {
                beginChop();
            }
            if (isWavBrowser(page)) {
                browser.importPad = padInput.selectedPad();
                browser.files.listed = false;
            }
            if (page == WorkspacePage::Keyboard) {
                keyboard.begin();
            }
        }
        listCurrentPage();
    };
    const auto import = [&](const std::filesystem::path& file) {
        if (!library.busy() && !browser.pendingAudio && audioOutput.available()) {
            const auto target = isWavBrowser(page) ? browser.importPad : padInput.selectedPad();
            library.import(file, target, audioOutput.sampleRate(), audioOutput.kit());
            browser.status = "PREPARING WAV";
        } else if (!audioOutput.available()) {
            browser.status = "AUDIO UNAVAILABLE";
        }
    };
    const auto handleBrowser = [&](const SDL_Event& event) {
        const bool isFile = isWavBrowser(page);
        auto& panel = isFile ? browser.files : browser.kits;
        const bool key = event.type == SDL_KEYDOWN && event.key.repeat == 0;
        const auto code = key ? event.key.keysym.scancode : SDL_SCANCODE_UNKNOWN;
        const bool click = event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT;
        const bool actionButton = click && event.button.x >= 90 && event.button.x < 90 + linkWidth &&
                                  event.button.y >= linkTop && event.button.y < linkTop + 12;
        if (code == SDL_SCANCODE_UP || code == SDL_SCANCODE_DOWN) {
            panel.move(code == SDL_SCANCODE_UP ? -1 : 1);
            browser.status.clear();
            return true;
        }
        if (event.type == SDL_MOUSEWHEEL) {
            if (event.wheel.y != 0) {
                panel.move(event.wheel.y > 0 ? -1 : 1);
            }
            return true;
        }
        if (isFile && code == SDL_SCANCODE_K &&
            (library.busy() || browser.pendingAudio || panel.folder == sampleRoot ||
             panel.folder.parent_path() == panel.folder || panel.folder.parent_path().empty())) {
            browser.status.clear();
            navigate(WorkspacePage::Perform);
            return true;
        }
        if (library.busy() || browser.pendingAudio) {
            return false;
        }
        if (code == SDL_SCANCODE_F5) {
            library.list(panel.folder, !isFile);
            browser.status = "READING FOLDER";
            return true;
        }
        if (code == SDL_SCANCODE_F2 || actionButton ||
            (isFile && (code == SDL_SCANCODE_BACKSPACE || code == SDL_SCANCODE_K))) {
            if (isFile) {
                const auto parent = panel.folder.parent_path();
                if (panel.folder != sampleRoot && !parent.empty() && parent != panel.folder) {
                    library.list(parent, false);
                    browser.status = "READING FOLDER";
                }
            } else if (kitFolder.empty()) {
                browser.status = "KIT DIRECTORY UNAVAILABLE";
            } else if (keyboard.confirmed().empty()) {
                browser.status = "SET KIT NAME WITH F1";
            } else {
                library.save(std::string{keyboard.confirmed()}, audioOutput.kit(), patterns, song.chain);
                browser.status = "SAVING KIT";
            }
            return true;
        }

        bool activate = code == SDL_SCANCODE_RETURN || code == SDL_SCANCODE_L;
        if (click && event.button.x >= 7 && event.button.x < 313 &&
            event.button.y >= libraryListTop &&
            event.button.y < libraryListTop + static_cast<int>(libraryVisibleRows) * libraryRowHeight) {
            const auto row = panel.first + static_cast<std::size_t>((event.button.y - libraryListTop) / libraryRowHeight);
            if (row < panel.entries.size()) {
                panel.selected = row;
                activate = true;
            }
        }
        if (!activate || panel.entries.empty()) {
            return false;
        }
        const auto& entry = panel.entries[panel.selected];
        if (isFile && entry.directory) {
            library.list(entry.path, false);
            browser.status = "READING FOLDER";
        } else if (isFile) {
            import(entry.path);
        } else if (audioOutput.available()) {
            library.open(entry.path, audioOutput.sampleRate());
            browser.status = "OPENING KIT";
        } else {
            browser.status = "AUDIO UNAVAILABLE";
        }
        return true;
    };
    const auto completeFileWork = [&] {
        bool redraw = false;
        if (auto result = library.poll()) {
            redraw = true;
            browser.status = result->message;
            if (result->action == LibraryAction::Files || result->action == LibraryAction::Kits ||
                result->action == LibraryAction::Save) {
                auto& panel = result->action == LibraryAction::Files ? browser.files : browser.kits;
                panel.listed = true;
                if (result->success) {
                    panel.folder = std::move(result->directory);
                    panel.entries = std::move(result->entries);
                    panel.first = panel.selected = 0;
                }
            } else if (result->success) {
                browser.pendingAudio = audioOutput.submitKit(std::move(result->assets));
                if (!browser.pendingAudio) {
                    browser.status = "AUDIO BUSY / KIT UNCHANGED";
                } else if (result->action == LibraryAction::Open) {
                    patterns = result->patterns;
                    ++patternGeneration;
                    song = {};
                    song.chain = result->song; // The kit's chain replaces the session's (ADR-028).
                    seqCursor.pattern = 0;
                    seqCursor.bar = 0;
                    playingPattern = 0;
                    switchQueued = awaitingSwitch = false;
                    startingTransport = false;
                    patternDirty = true;
                }
            }
            listCurrentPage();
        }
        if (browser.pendingAudio && !audioOutput.kitPending()) {
            browser.pendingAudio = false;
            audioOutput.retireKit();
            if (browser.stayAfterAudio) {
                browser.stayAfterAudio = false;
            } else {
                navigate(WorkspacePage::Perform);
            }
            redraw = true;
        }
        return redraw;
    };
    // The target pad shares the source asset and stores only the region.
    const auto assignChop = [&] {
        if (library.busy() || browser.pendingAudio || !audioOutput.available()) {
            browser.status = audioOutput.available() ? "AUDIO BUSY / PAD UNCHANGED" : "AUDIO UNAVAILABLE";
            return;
        }
        auto updated = audioOutput.kit();
        const auto source = chop.sourcePad();
        const auto target = chop.target();
        if (updated[source].asset.get() != chopAsset) {
            beginChop();
            browser.status = "PAD CHANGED / CHOP RESET";
            return;
        }
        // One slice per pad from the target on, all published in one kit change.
        const auto count = chop.sliceCount();
        if (!chop.targetsFit()) {
            browser.status = "SLICES DO NOT FIT / PADS UNCHANGED";
            return;
        }
        try {
            const auto asset = updated[source].asset;
            for (std::uint32_t index = 0; index < count; ++index) {
                auto pad = audio::regionPad(asset, count > 1 ? chop.slice(index) : chop.region());
                if (!pad) {
                    browser.status = "INVALID REGION / PADS UNCHANGED";
                    return;
                }
                pad->pitch = static_cast<std::int8_t>(chop.pitch());
                pad->reverse = chop.reverse();
                pad->loop = chop.loop();
                pad->gate = chop.gate();
                pad->choke = static_cast<std::uint8_t>(chop.choke());
                updated[target + index] = std::move(*pad);
            }
        } catch (...) {
            browser.status = "NO MEMORY / PADS UNCHANGED";
            return;
        }
        if (!audioOutput.submitKit(std::move(updated))) {
            browser.status = "AUDIO BUSY / PAD UNCHANGED";
            return;
        }
        browser.pendingAudio = true;
        browser.stayAfterAudio = true;
        chop.cancelAssign();
        if (count > 1) {
            browser.status = std::to_string(count) + " SLICES ASSIGNED TO " + padId(target).data() + "-" +
                             padId(target + count - 1).data();
        } else {
            browser.status = std::string{target == source ? "UPDATED " : "REGION ASSIGNED TO "} + padId(target).data();
        }
    };
    const auto handleChop = [&](const SDL_Event& event) {
        const auto outcome = handleChopEvent(chop, event);
        if (outcome.command == ChopCommand::None) {
            return false;
        }
        browser.status = outcome.status;
        const bool sourceChanged = chop.ready() && audioOutput.kit()[chop.sourcePad()].asset.get() != chopAsset;
        if (outcome.command == ChopCommand::Exit) {
            navigate(WorkspacePage::Perform);
        } else if (outcome.command == ChopCommand::StopPreview) {
            audioOutput.stopPreview();
            browser.status = "PREVIEW STOPPED";
        } else if (outcome.command == ChopCommand::Preview && sourceChanged) {
            beginChop();
            browser.status = "PAD CHANGED / CHOP RESET";
        } else if (outcome.command == ChopCommand::Preview) {
            // With slices, A plays the slice under the cursor.
            const bool sliced = chop.sliceCount() > 1;
            const auto region = sliced ? chop.slice(chop.sliceAt(chop.cursor())) : chop.region();
            browser.status = audioOutput.previewRegion(chop.sourcePad(), region, chop.pitch(), chop.reverse(),
                                                       chop.loop())
                ? (chop.loop() ? "PREVIEW LOOP / B STOPS" : sliced ? "PREVIEW SLICE" : "PREVIEW REGION")
                : audioOutput.available() ? "AUDIO BUSY" : "AUDIO UNAVAILABLE";
        } else if (outcome.command == ChopCommand::Assign) {
            assignChop();
        }
        return true;
    };

    const auto flushReleases = [&] {
        padInput.takeReleases([&](std::size_t pad) {
            if (heldTriggers[pad] != 0) {
                audioOutput.releasePad(pad, heldTriggers[pad]);
                heldTriggers[pad] = 0;
            }
        });
    };

    auto probe = latencyProbe ? std::make_unique<LatencyProbe>(audioOutput) : nullptr;
    SDL_Event event{};
    while (true) {
        // A held Start needs a wake-up to fire the panic before it is released; a
        // pending pattern needs retries, and playback redraws the playhead.
        const bool waitingForWork = library.busy() || browser.pendingAudio || startHold.down() || patternDirty ||
                                    playRequested || awaitingSwitch || audioOutput.playing() || audioOutput.chainBusy();
        const bool probeWaiting = probe && probe->waiting();
        const int received = probeWaiting ? SDL_WaitEventTimeout(&event, 1)
                           : waitingForWork ? SDL_WaitEventTimeout(&event, 16) : SDL_WaitEvent(&event);
        const auto inputCounter = probe && received == 1 && page == WorkspacePage::Perform
            ? SDL_GetPerformanceCounter() : 0;
        if (probe) {
            probe->collect();
        }
        if (received != 1 && !waitingForWork && !probeWaiting) {
            break;
        }
        bool redraw = completeFileWork();
        bool patternOperation = false;
        if (received == 1 && (event.type == SDL_QUIT ||
            (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_CLOSE))) {
            savePosition(window.get(), placementFile);
            return 0;
        }
        if (received == 1 && event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_MOVED) {
            savePosition(window.get(), placementFile);
        }
        bool controllerEvent = false;
        if (received == 1 && performDevelopment &&
            (event.type == SDL_CONTROLLERBUTTONDOWN || event.type == SDL_CONTROLLERBUTTONUP ||
             event.type == SDL_CONTROLLERAXISMOTION || event.type == SDL_JOYDEVICEADDED ||
             event.type == SDL_JOYDEVICEREMOVED)) {
            std::array<bool, static_cast<std::size_t>(input::Action::Count)> before{};
            for (std::size_t i = 0; i < before.size(); ++i) {
                before[i] = inputs.active(static_cast<input::Action>(i));
            }
            if (inputs.handle(event)) {
                if (event.type == SDL_JOYDEVICEREMOVED) {
                    padInput.cancelHeld();
                    seqCursor.dialog = SeqDialog::None;
                    song.confirmingDelete = false;
                    redraw = true;
                } else {
                    const bool select = inputs.active(input::Action::Select);
                    for (std::size_t i = 0; i < before.size(); ++i) {
                        const auto action = static_cast<input::Action>(i);
                        const bool down = inputs.active(action);
                        if (down != before[i]) {
                            if (auto translated = workspaceControllerEvent(action, down, select, page,
                                                                           event.common.timestamp)) {
                                event = *translated;
                                controllerEvent = true;
                                break;
                            }
                        }
                    }
                }
                if (browser.controller != inputs.mapped()) {
                    browser.controller = inputs.mapped();
                    redraw = true;
                }
            }
        }
        if (received == 1 && event.type == SDL_DROPFILE) {
            const std::unique_ptr<char, decltype(&SDL_free)> file{event.drop.file, SDL_free};
            if (performDevelopment && file && (page == WorkspacePage::Perform || isWavBrowser(page))) {
                import(file.get());
                redraw = true;
            }
        } else if (received == 1 && performDevelopment) {
            const bool key = event.type == SDL_KEYDOWN && event.key.repeat == 0;
            const bool keyboardButton = page == WorkspacePage::Keyboard &&
                event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT &&
                event.button.y >= 196 && event.button.y < 208;
            const bool confirmName = page == WorkspacePage::Keyboard &&
                ((key && event.key.keysym.scancode == SDL_SCANCODE_RETURN) ||
                 (keyboardButton && event.button.x >= 8 && event.button.x < 96));
            const bool cancelName = page == WorkspacePage::Keyboard &&
                ((key && event.key.keysym.scancode == SDL_SCANCODE_K &&
                  (event.key.keysym.mod & KMOD_SHIFT) == 0) ||
                 (keyboardButton && event.button.x >= 100 && event.button.x < 188));
            const bool space = page != WorkspacePage::Keyboard &&
                (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP) && event.key.keysym.scancode == SDL_SCANCODE_SPACE;
            const bool startKey = space && (event.key.keysym.mod & KMOD_SHIFT) == 0;
            if (space && !startKey) {
                // Select+Start arms or disarms overdub recording.
                if (event.type == SDL_KEYDOWN && event.key.repeat == 0 && audioOutput.available()) {
                    if (audioOutput.chainBusy()) {
                        browser.status = "REC SUSPENDED IN SONG";
                    } else {
                        audioOutput.setRecording(!audioOutput.recording());
                        browser.status = audioOutput.recording() ? "REC ARMED / START TO PLAY" : "REC OFF";
                    }
                    redraw = true;
                }
            } else if (startKey) {
                if (event.type == SDL_KEYUP) {
                    // A hold that reached the threshold is the panic, never a short press.
                    if (startHold.poll(SDL_GetTicks())) {
                        audioOutput.panic();
                        browser.status = "PANIC / ALL VOICES STOPPED";
                    } else if (startHold.release() && audioOutput.available()) {
                        if (audioOutput.chainBusy() || audioOutput.playing()) {
                            audioOutput.stopTransport();
                            browser.status = "STOP";
                        } else if (page == WorkspacePage::Song) {
                            if (song.chain.count == 0) {
                                browser.status = "ADD A PATTERN FIRST";
                            } else if (!startingTransport && !playRequested &&
                                       audioOutput.playChain(song.chain, patterns)) {
                                browser.status.clear();
                            } else {
                                browser.status = "AUDIO BUSY / TRY AGAIN";
                            }
                        } else {
                            // Stopped: the edited pattern is the one that plays.
                            if (playingPattern != seqCursor.pattern && !awaitingSwitch) {
                                playingPattern = seqCursor.pattern;
                                switchQueued = false;
                                patternDirty = true;
                            }
                            if (patternDirty && audioOutput.submitPattern(
                                    patterns[seqCursor.pattern], false, editedPatternIdentity())) {
                                patternDirty = false;
                            }
                            playRequested = true;
                            browser.status = "PLAY";
                        }
                    }
                    startHold.release();
                    redraw = true;
                } else if (event.key.repeat == 0) {
                    startHold.press(SDL_GetTicks());
                }
            } else if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                startHold.cancel();
                padInput.cancelHeld();
                seqCursor.dialog = SeqDialog::None;
                song.confirmingDelete = false;
                redraw = true;
            } else if (confirmName || cancelName) {
                if (confirmName) {
                    keyboard.confirm();
                }
                browser.status.clear();
                navigate(WorkspacePage::Projects);
                redraw = true;
            } else if (const auto destination = workspaceDestination(event, page)) {
                if (page != *destination) {
                    browser.status.clear();
                    navigate(*destination);
                    redraw = true;
                }
            } else if (key && event.key.keysym.scancode == SDL_SCANCODE_ESCAPE) {
                savePosition(window.get(), placementFile);
                return 0;
            } else if (page == WorkspacePage::Keyboard) {
                redraw = keyboard.handle(event) || redraw;
            } else if (isWavBrowser(page) || page == WorkspacePage::Projects) {
                redraw = handleBrowser(event) || redraw;
            } else if (page == WorkspacePage::Chop) {
                redraw = handleChop(event) || redraw;
            } else if (page == WorkspacePage::Song) {
                const auto outcome = handleSongEvent(song, event);
                if (outcome != SongInput::None) {
                    browser.status = outcome == SongInput::Full ? "CHAIN FULL / 16 ENTRIES" : "";
                    if (outcome == SongInput::Back) navigate(WorkspacePage::Seq);
                    redraw = true;
                }
            } else if (page == WorkspacePage::Seq && seqCursor.field == SeqField::Pattern && key &&
                       event.key.keysym.scancode == SDL_SCANCODE_J) {
                browser.status.clear();
                navigate(WorkspacePage::Song);
                redraw = true;
            } else if (page == WorkspacePage::Seq) {
                patternOperation = seqCursor.dialog != SeqDialog::None ||
                    ((seqCursor.field == SeqField::Copy || seqCursor.field == SeqField::Clear) &&
                     event.type == SDL_KEYDOWN && event.key.keysym.scancode == SDL_SCANCODE_L);
                const auto outcome = patternOperation ? SeqOutcome{} :
                    handleSeqEvent(seqCursor, patterns[seqCursor.pattern], padInput.bank(), event);
                if (outcome.command != SeqCommand::None) {
                    browser.status = outcome.status;
                    redraw = true;
                }
                if (outcome.command == SeqCommand::PatternSelected) {
                    // Playing: switch on the next bar of the current pattern. Stopped: at once.
                    seqCursor.bar = std::min(seqCursor.bar, patterns[seqCursor.pattern].bars - 1);
                    if (audioOutput.chainBusy()) {
                        switchQueued = false;
                    } else if (audioOutput.playing()) {
                        // The latest choice before the bar line wins: a new one replaces
                        // the queued switch, and the sounding pattern cancels it.
                        // The awaited pattern is already queued, or already sounding if the
                        // bar line passed before main noticed: choosing it again does nothing.
                        switchQueued = seqCursor.pattern != playingPattern;
                        if (awaitingSwitch && seqCursor.pattern == awaitedPattern) {
                            switchQueued = false;
                        } else if (awaitingSwitch && !switchQueued) {
                            audioOutput.cancelQueuedPattern();
                            awaitedPattern = playingPattern;
                        }
                    } else {
                        playingPattern = seqCursor.pattern;
                    }
                    patternDirty = true;
                } else if (outcome.command == SeqCommand::PatternChanged) {
                    patternDirty = true;
                } else if (outcome.command == SeqCommand::Preview && audioOutput.triggerPad(outcome.pad) == 0) {
                    browser.status = audioOutput.available() ? "AUDIO QUEUE FULL / PAD SKIPPED" : "AUDIO UNAVAILABLE";
                }
            } else if (page == WorkspacePage::Perform && selectPerformTarget(event, padInput)) {
                browser.status.clear();
                redraw = true;
            } else if (page == WorkspacePage::Perform) {
                std::optional<std::size_t> trigger;
                redraw = padInput.handle(event, trigger, controllerEvent) || redraw;
                if (trigger) {
                    heldTriggers[*trigger] = audioOutput.triggerPad(*trigger, inputCounter);
                    if (probe && inputCounter != 0) {
                        probe->trigger(heldTriggers[*trigger], controllerEvent);
                    }
                    if (heldTriggers[*trigger] == 0 && audioOutput.available()) {
                        browser.status = "AUDIO QUEUE FULL / PAD SKIPPED";
                    }
                }
            }
        } else if (received == 1) {
            redraw = audioOutput.handle(event) || inputs.handle(event);
        }
        if (performDevelopment) {
            flushReleases();
            const bool running = audioOutput.playing();
            if (running) {
                startingTransport = false;
            }
            // Recorded hits come back from audio; quantize them into main's pattern.
            audio::AudioOutput::RecordedHit hit;
            while (audioOutput.popRecorded(hit)) {
                // The callback identifies the snapshot that actually received
                // the hit, even if main has yet to acknowledge a bar switch.
                if (hit.patternIdentity / maxPatterns != patternGeneration) {
                    continue;
                }
                const auto slot = static_cast<std::size_t>(hit.patternIdentity % maxPatterns);
                auto& target = patterns[slot];
                const auto placed = quantizeHit(hit.time, seqCursor.quantize, target.lengthTicks(), target.swing);
                if (target.insert({placed.tick, hit.pad, defaultVelocity, placed.micro})) {
                    patternDirty = patternDirty || slot == seqCursor.pattern;
                    redraw = redraw || page == WorkspacePage::Seq;
                } else if (target.count == maxPatternEvents) {
                    browser.status = "PATTERN FULL / HIT NOT RECORDED";
                }
            }
            if (patternOperation) {
                const auto active = !audioOutput.chainBusy() && (running || startingTransport || playRequested)
                    ? playingPattern : maxPatterns;
                const auto pending = awaitingSwitch ? awaitedPattern : switchQueued ? seqCursor.pattern : maxPatterns;
                const auto outcome = handlePatternOperation(seqCursor, patterns, event, active, pending);
                if (outcome.command != SeqCommand::None) {
                    browser.status = outcome.status;
                    patternDirty = patternDirty || outcome.command == SeqCommand::PatternChanged;
                    redraw = true;
                }
            }
            // Without an audio device main's copy is all there is to save.
            // Publish the edited pattern: a queued switch goes at the next bar; other
            // edits wait while a switch is pending, then apply at once.
            if (awaitingSwitch && !audioOutput.patternPending()) {
                // Audio reports what it plays, since a cancellation can lose the race
                // with the bar line; a later selection queues again.
                awaitingSwitch = false;
                const auto identity = audioOutput.activePatternIdentity();
                playingPattern = identity / maxPatterns == patternGeneration
                    ? static_cast<std::size_t>(identity % maxPatterns) : awaitedPattern;
                if (seqCursor.pattern != playingPattern) {
                    switchQueued = audioOutput.playing();
                    playingPattern = switchQueued ? playingPattern : seqCursor.pattern;
                    patternDirty = true;
                }
                redraw = redraw || page == WorkspacePage::Seq;
            }
            if (patternDirty && !audioOutput.chainBusy() && (!awaitingSwitch || switchQueued) &&
                (playingPattern == seqCursor.pattern || switchQueued) &&
                (!audioOutput.available() ||
                 audioOutput.submitPattern(patterns[seqCursor.pattern], switchQueued, editedPatternIdentity()))) {
                patternDirty = false;
                awaitingSwitch = switchQueued && audioOutput.available();
                awaitedPattern = seqCursor.pattern;
                if (switchQueued && !audioOutput.available()) {
                    playingPattern = seqCursor.pattern;
                }
                switchQueued = false;
            } else if (patternDirty && playingPattern != seqCursor.pattern && !switchQueued && !awaitingSwitch) {
                patternDirty = false; // edits to a pattern that is not sounding stay in main
            }
            if (playRequested && !patternDirty) {
                audioOutput.play();
                startingTransport = audioOutput.available();
                playRequested = false;
            }
            const auto chainPlayback = audioOutput.chainPlayback();
            const auto entry = chainPlayback ? std::optional{chainPlayback->entry} : std::nullopt;
            if (entry != drawnChainEntry) {
                drawnChainEntry = entry;
                redraw = redraw || page == WorkspacePage::Song || page == WorkspacePage::Seq;
            }
            // The playhead is redrawn only when its step changes.
            const auto step = audioOutput.playing() ? audioOutput.playStep() : patternSteps;
            if (page == WorkspacePage::Seq && step != drawnStep) {
                drawnStep = step;
                redraw = true;
            }
            if (startHold.poll(SDL_GetTicks())) {
                audioOutput.panic();
                browser.status = "PANIC / ALL VOICES STOPPED";
                redraw = true;
            }
        }
        redraw = redraw || (received == 1 && event.type == SDL_WINDOWEVENT &&
                            event.window.event == SDL_WINDOWEVENT_EXPOSED);
        if (redraw) {
            if (!drawFrame()) {
                return reportError();
            }
            SDL_RenderPresent(renderer.get());
        }
    }
    return reportError();
}
}
