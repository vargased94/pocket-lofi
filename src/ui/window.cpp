#include "window.hpp"
#include "diagnostic_font.hpp"
#include "audio/diagnostic_tone.hpp"
#include "input/diagnostics.hpp"
#include "ui/perform_pad_input.hpp"
#include "theme_palettes.hpp"

#include <SDL.h>

#include <array>
#include <fstream>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>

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
    if (!path.empty()) {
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

bool drawPerform(SDL_Renderer* renderer, const Palette& palette,
                 const std::array<bool, 4>& activePads, std::size_t selectedPad,
                 const audio::AudioOutput& audioOutput) {
    if (!drawBackground(renderer, palette)) {
        return false;
    }
    const auto label = [&](std::string_view value, int x, int y) {
        return setColor(renderer, palette.foreground) && drawDiagnosticText(renderer, value, x, y);
    };
    if (!label("PERFORM / BANK A", 24, 28) ||
        !label("SYNTHETIC CLIP / ONE VOICE", 24, 40)) {
        return false;
    }

    constexpr std::array padLabels{"A01  J / Y", "A02  I / X", "A03  K / B", "A04  L / A"};
    for (std::size_t pad = 0; pad < padLabels.size(); ++pad) {
        const int x = 24 + static_cast<int>(pad % 2) * 136;
        const int y = 56 + static_cast<int>(pad / 2) * 52;
        const bool highlighted = activePads[pad] || selectedPad == pad;
        if (!fill(renderer, highlighted ? palette.accent : palette.muted, {x, y, 128, 44}) ||
            !fill(renderer, palette.background, {x + 4, y + 4, 120, 36}) ||
            !label(padLabels[pad], x + 12, y + 12) ||
            !label(activePads[pad] ? "PLAYING" : "TEST CLIP", x + 12, y + 24)) {
            return false;
        }
    }
    auto audioStatus = std::string_view{audioOutput.status()};
    if (const auto testHotkeys = audioStatus.find(" P:TONE"); testHotkeys != std::string_view::npos) {
        audioStatus = audioStatus.substr(0, testHotkeys);
    }
    return label("ALL PADS SHARE ONE SAMPLE", 24, 172) &&
           label(audioStatus, 24, 188) &&
           label("WAV READY / MONO DEMO", 24, 200) &&
           label("J I K L: TRIGGER / RELEASE", 24, 212);
}

bool verifyFrame(SDL_Renderer* renderer, const Palette& palette) {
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

    // Read across the boundary of the top accent bar to check adjacent rows.
    SDL_Rect viewport{};
    SDL_RenderGetViewport(renderer, &viewport);
    const int scale = static_cast<int>(scaleX);
    const SDL_Rect region{(viewport.x + 20) * scale,
                          (viewport.y + 20) * scale - 1, 1, 2};
    std::array<Uint32, 2> pixels{};
    if (SDL_RenderReadPixels(renderer, &region, SDL_PIXELFORMAT_ARGB8888,
                             pixels.data(), sizeof(Uint32)) != 0) {
        return false;
    }
    if ((pixels[0] & 0xffffff) != palette.accent ||
        (pixels[1] & 0xffffff) != palette.surface) {
        SDL_SetError("Unexpected pixels at the accent boundary");
        return false;
    }
    return true;
}
}

int runWindow(std::string_view theme, bool smokeTest, bool anbernicDevelopment,
              bool performDevelopment) {
    SDL_SetMainReady();
    // The diagnostic should show controller activity even before the window has focus.
    SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1", SDL_HINT_DEFAULT);
    if (SDL_InitSubSystem(subsystems) != 0) {
        return reportError();
    }
    const SdlSession session;
    std::optional<input::Diagnostics> inputs;
    if (!performDevelopment) {
        inputs.emplace(anbernicDevelopment ? input::anbernicProfile : input::developmentProfile);
    }
    audio::AudioOutput audioOutput;
    if (!smokeTest) {
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
            std::fprintf(stderr, "SDL audio unavailable: %s\n", SDL_GetError());
        } else if (!audioOutput.open()) {
            std::fprintf(stderr, "SDL audio device unavailable: %s\n", SDL_GetError());
        }
    }
    const auto& palette = paletteFor(theme);
    const auto title = std::string{"Pocket Lo-Fi | "} +
        (performDevelopment ? "Perform | " : "") + std::string{palette.name};

    std::string placementFile;
    if (!smokeTest) {
        if (char* directory = SDL_GetPrefPath("PocketLoFi", "PocketLoFi")) {
            placementFile = std::string{directory} + "window-position.txt";
            SDL_free(directory);
        }
    }
    const auto placement = smokeTest ? WindowPosition{SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED}
                                     : initialPosition(placementFile);
    std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window{
        SDL_CreateWindow(title.c_str(), placement.x, placement.y,
                         width * 2, height * 2,
                         anbernicDevelopment ? 0 : SDL_WINDOW_ALLOW_HIGHDPI),
        SDL_DestroyWindow
    };
    if (!window) {
        return reportError();
    }

    SDL_SetHintWithPriority(SDL_HINT_RENDER_SCALE_QUALITY, "0", SDL_HINT_OVERRIDE);
    std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer{
        SDL_CreateRenderer(window.get(), -1, 0), SDL_DestroyRenderer
    };
    std::array<bool, 4> activePads{};
    std::size_t selectedPad = activePads.size();
    const auto drawFrame = [&] {
        return performDevelopment ? drawPerform(renderer.get(), palette, activePads, selectedPad, audioOutput) :
                                    drawDiagnostics(renderer.get(), palette, *inputs, audioOutput);
    };
    if (!renderer || SDL_RenderSetLogicalSize(renderer.get(), width, height) != 0 ||
        SDL_RenderSetIntegerScale(renderer.get(), SDL_TRUE) != 0 ||
        !drawFrame() ||
        (smokeTest && !verifyFrame(renderer.get(), palette))) {
        return reportError();
    }
    SDL_RenderPresent(renderer.get());
    savePosition(window.get(), placementFile);

    if (smokeTest) {
        SDL_Event quit{};
        quit.type = SDL_QUIT;
        if (SDL_PushEvent(&quit) != 1) {
            return reportError();
        }
    }

    SDL_Event event{};
    while (SDL_WaitEvent(&event) == 1) {
        if (event.type == SDL_QUIT ||
            (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_CLOSE)) {
            savePosition(window.get(), placementFile);
            return 0;
        }
        if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_MOVED) {
            savePosition(window.get(), placementFile);
        }
        bool redraw = false;
        if (performDevelopment) {
            if (const auto padEvent = performPadKeyEvent(event)) {
                activePads[padEvent->pad] = padEvent->pressed;
                if (padEvent->pressed) {
                    selectedPad = padEvent->pad;
                    static_cast<void>(audioOutput.playTestClip());
                }
                redraw = true;
            } else if (event.type == SDL_WINDOWEVENT &&
                       event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                activePads.fill(false);
                redraw = true;
            }
        } else {
            redraw = audioOutput.handle(event) || inputs->handle(event);
        }
        redraw = redraw || (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_EXPOSED);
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
