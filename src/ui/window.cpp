#include "window.hpp"
#include "diagnostic_font.hpp"
#include "perform_font.hpp"
#include "audio/diagnostic_tone.hpp"
#include "input/diagnostics.hpp"
#include "ui/perform_pad_input.hpp"
#include "ui/workspace_navigation.hpp"
#include "ui/workspace_controller.hpp"
#include "ui/virtual_keyboard.hpp"
#include "ui/desktop_library.hpp"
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

bool drawWorkspacePreview(SDL_Renderer* renderer, const Palette& palette, WorkspacePage page,
                          const PerformFont& font, const PerformWavPaths& paths,
                          std::size_t selectedPad, const Waveform& waveform, const VirtualKeyboard& keyboard,
                          const BrowserState& browser) {
    const auto text = [&](std::string_view label, int x, int baseline, int size = 8) {
        return font.draw(renderer, label, x, baseline, palette.foreground, size);
    };
    if (page == WorkspacePage::Chop) {
        return drawWaveform(renderer, palette, waveform, 44, 116) &&
               text(sampleName(paths[selectedPad]).substr(0, 38), 8, 177, 10) &&
               text("SLICE EDITOR PREVIEW", 8, 193);
    }
    if (page == WorkspacePage::Seq) {
        for (int row = 0; row < 8; ++row) {
            const int y = 50 + row * 18;
            const auto sample = sampleName(paths[static_cast<std::size_t>(row)]).substr(0, 7);
            if (!text(sample, 7, y + 10, 7)) {
                return false;
            }
            for (int step = 0; step < 16; ++step) {
                const int x = 47 + step * 33 / 2;
                const auto color = step % 4 == 0 ? palette.muted : palette.surface;
                if (!fill(renderer, color, {x, y, 13, 13}) ||
                    !fill(renderer, palette.surface, {x + 1, y + 1, 11, 11})) {
                    return false;
                }
            }
        }
        return true;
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
    constexpr std::array<std::string_view, 5> song{"INTRO", "VERSE", "HOOK", "BREAK", "OUTRO"};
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
        case WorkspacePage::Song: rows = song; break;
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

bool drawWorkspace(SDL_Renderer* renderer, const Palette& palette, WorkspacePage page,
                   const PerformPadInput& padInput, const audio::AudioOutput& audioOutput,
                   const Waveform& fallback, const PerformFont& font,
                   const VirtualKeyboard& keyboard, const BrowserState& browser) {
    const auto label = [&](std::string_view text, float x, int baseline, std::uint32_t color, int size) {
        return font.draw(renderer, text, x, baseline, color, size);
    };
    const auto index = static_cast<std::size_t>(page);
    const auto& kit = audioOutput.kit();
    PerformWavPaths paths{};
    for (std::size_t i = 0; i < paths.size(); ++i) {
        paths[i] = kit[i] ? kit[i]->name.c_str() : nullptr;
    }
    const char bankLabel[]{'B', 'A', 'N', 'K', ' ', static_cast<char>('A' + padInput.bank()), '\0'};
    const char groupLabel[]{'G', static_cast<char>('1' + padInput.group()), '\0'};
    std::array<char, 20> rate{};
    std::array<char, 12> block{};
    if (audioOutput.available()) {
        std::snprintf(rate.data(), rate.size(), "%d HZ", audioOutput.sampleRate());
        std::snprintf(block.data(), block.size(), "%u FR", static_cast<unsigned>(audioOutput.blockFrames()));
    }
    const std::string_view blockLabel{block.data()};
    if (!fill(renderer, palette.background, {0, 0, width, height}) ||
        !fill(renderer, palette.surface, {0, 0, width, 24}) ||
        !label("POCKET LO-FI", 7, 15, palette.accent, 10) ||
        !label(audioOutput.available() ? rate.data() : "AUDIO OFF", 135, 15, palette.foreground, 9) ||
        !label(groupLabel, 220, 15, palette.foreground, 8) ||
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
    } else if (!label(bankLabel, 312 - PerformFont::inkWidth(bankLabel, 8), 37,
                       palette.foreground, 8)) {
        return false;
    }

    const auto selected = padInput.selectedPad();
    const auto& waveform = kit[selected] ? kit[selected]->waveform : fallback;
    const bool perform = page == WorkspacePage::Perform;
    if (perform ? !drawPerform(renderer, palette, padInput, paths, waveform, font)
                : !drawWorkspacePreview(renderer, palette, page, font, paths, selected, waveform, keyboard, browser)) {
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

    const auto hint = perform ? (browser.controller ? "DPAD PAD   SEL + L2 LOAD WAV"
                                                   : "ARROWS PAD / BANK   SHIFT + 2 LOAD WAV")
        : page == WorkspacePage::Keyboard ? "ARROWS MOVE   L KEY   I DEL   J SPACE"
        : isWavBrowser(page) ? (browser.controller ? "DPAD BROWSE   A OPEN / ASSIGN   B BACK"
                                                          : "ARROWS BROWSE   ENTER ASSIGN   K BACK")
        : page == WorkspacePage::Projects ? "ARROWS BROWSE   ENTER OPEN   F1 NAME   F2 SAVE"
        : workspaceParent(page) == page ? "PREVIEW   TAB NEXT   SHIFT TAB BACK   ESC PERFORM"
        : "PREVIEW   TAB NEXT   ESC BACK";
    if (!fill(renderer, palette.surface, {0, 210, width, 14}) ||
        !label(browser.status.empty() ? std::string_view{hint} :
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
              bool performDevelopment, const PerformWavPaths& padWavPaths, const PerformWavPaths& padLabels, const char* dataRoot) {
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
    const bool localWav = std::any_of(padWavPaths.begin(), padWavPaths.end(),
                                      [](const char* path) { return path != nullptr; });
    const auto audioMode = performDevelopment ? audio::AudioOutput::Mode::Perform
                                              : audio::AudioOutput::Mode::Diagnostic;
    if (!smokeTest || localWav) {
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
            std::fprintf(stderr, "SDL audio unavailable: %s\n", SDL_GetError());
        } else if (!audioOutput.open(padWavPaths, audioMode, padLabels)) {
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
    browser.files.folder = sampleRoot;
    browser.controller = inputs.mapped();
    browser.kits.folder = kitFolder;
    const auto drawFrame = [&] {
        return performDevelopment ? drawWorkspace(renderer.get(), palette, page, padInput, audioOutput, fallback, *performFont, keyboard, browser) :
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
    const auto navigate = [&](WorkspacePage destination) {
        if (page != destination) {
            padInput.cancelHeld();
            page = destination;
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
                library.save(std::string{keyboard.confirmed()}, audioOutput.kit());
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
                }
            }
            listCurrentPage();
        }
        if (browser.pendingAudio && !audioOutput.kitPending()) {
            browser.pendingAudio = false;
            audioOutput.retireKit();
            navigate(WorkspacePage::Perform);
            redraw = true;
        }
        return redraw;
    };

    SDL_Event event{};
    while (true) {
        const bool waitingForWork = library.busy() || browser.pendingAudio;
        const int received = waitingForWork ? SDL_WaitEventTimeout(&event, 16) : SDL_WaitEvent(&event);
        if (received != 1 && !waitingForWork) {
            break;
        }
        bool redraw = completeFileWork();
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
            if (confirmName || cancelName) {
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
            } else if (page == WorkspacePage::Perform && selectPerformTarget(event, padInput)) {
                browser.status.clear();
                redraw = true;
            } else if (page == WorkspacePage::Perform) {
                std::optional<std::size_t> trigger;
                redraw = padInput.handle(event, trigger, controllerEvent) || redraw;
                if (trigger) {
                    static_cast<void>(audioOutput.playPad(*trigger));
                }
            }
        } else if (received == 1) {
            redraw = audioOutput.handle(event) || inputs.handle(event);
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
