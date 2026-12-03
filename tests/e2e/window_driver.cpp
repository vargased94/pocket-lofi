// End-to-end driver for the desktop window (development only).
//
// Runs the real Perform workspace and feeds it keyboard events from a script
// on a second thread through SDL_PushEvent, which SDL documents as thread safe.
// Run with SDL_VIDEODRIVER=dummy and SDL_AUDIODRIVER=disk to capture the audio
// output to SDL_DISKAUDIOFILE. The window code is not modified.
//
// Usage: pocket-lofi-e2e SCRIPT [--data-root DIR] [--kit DIR] [--pad ID FILE]... [--theme ID]
//                        [--report FILE] [--latency-probe] [--audio-frames 128|256|512|1024]
//                        [--face-buttons positions|labels]
//
// --report (CON-06) writes a timestamped session report: every script step and
// "# note" line, the pages and status messages of the window, the audio callback
// load, frame cost and memory once per second, and with --latency-probe the
// input-to-audio measurements of the pad hits made on Perform.
// --builtin-pad-test attaches a virtual controller before the window opens, so the
// window takes it as its own pad and the driver must push events in its name: the
// console path, testable on a desktop without a physical controller.
//
// Gamepad commands drive an SDL virtual game controller attached after start-up,
// so the window sees the same SDL controller events as from a physical pad. When
// a mapped controller is already open (the console's built-in pad), the window
// listens only to it, so the driver pushes the controller events in its name
// instead (do not touch the pad during the run). They
// use the labels of the app (A east, B south, X west, Y north), plus l1 r1 l2 r2
// (with --face-buttons the driver sends the SDL button that means that label, ADR-040)
// (triggers as full-scale axes), up down left right, select, start and menu:
//   btn NAME [MS]        press for MS (default 80) and release
//   sel NAME             Select held around a press of NAME
//   down NAME / up NAME  press NAME and keep it held until "up" (holds across other
//                        gamepad steps, for example X held while Start is pressed)
//   gwait MS             same as wait
//
// Script lines (blank lines are ignored; "# text" lines only go to the report):
//   wait MS             sleep before the next command
//   tap KEY [shift]     key down, 30 ms, key up
//   hold KEY MS [shift] key down, MS ms, key up
//   repeat N KEY [shift] N taps, 30 ms apart
//   quit                ask the window to close
// KEY is an SDL scancode name such as J, Left, Space, Return, F1 or Escape.
#include "audio/diagnostic_tone.hpp"
#include "core/perform_bank.hpp"
#include "ui/session_report.hpp"
#include "ui/window.hpp"

#include <SDL.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace {
struct Step {
    std::string command;
    std::string key;
    int count = 0;
    int ms = 0;
    bool shift = false;
};

bool parseScript(const char* file, std::vector<Step>& steps) {
    std::ifstream input{file};
    if (!input) {
        return false;
    }
    std::string line;
    int number = 0;
    while (std::getline(input, line)) {
        ++number;
        std::istringstream words{line};
        Step step;
        if (!(words >> step.command)) {
            continue;
        }
        if (step.command.front() == '#') {
            const auto text = line.find_first_not_of("# \t");
            if (text != std::string::npos) {
                steps.push_back({"note", line.substr(text)});
            }
            continue;
        }
        bool valid = true;
        if (step.command == "wait") {
            valid = static_cast<bool>(words >> step.ms);
        } else if (step.command == "tap") {
            valid = static_cast<bool>(words >> step.key);
        } else if (step.command == "hold") {
            valid = static_cast<bool>(words >> step.key >> step.ms);
        } else if (step.command == "repeat") {
            valid = static_cast<bool>(words >> step.count >> step.key);
        } else if (step.command == "btn" || step.command == "sel") {
            valid = static_cast<bool>(words >> step.key);
            step.ms = 80;
            if (valid && step.command == "btn") {
                int ms = 0;
                if (words >> ms) step.ms = ms;
            }
            step.count = -1; // marks a gamepad step for the key-name check below
        } else if (step.command == "down" || step.command == "up") {
            valid = static_cast<bool>(words >> step.key);
            step.count = -1;
        } else if (step.command == "gwait") {
            step.command = "wait";
            valid = static_cast<bool>(words >> step.ms);
        } else if (step.command != "quit") {
            valid = false;
        }
        std::string modifier;
        if (valid && (words >> modifier)) {
            valid = modifier == "shift" && step.command != "wait" && step.command != "quit";
            step.shift = valid;
        }
        if (valid && step.count != -1 && !step.key.empty() &&
            SDL_GetScancodeFromName(step.key.c_str()) == SDL_SCANCODE_UNKNOWN) {
            valid = false;
        }
        if (!valid) {
            std::fprintf(stderr, "e2e: invalid script line %d: %s\n", number, line.c_str());
            return false;
        }
        steps.push_back(step);
    }
    return true;
}

void pushKey(SDL_Scancode code, bool down, bool shift) {
    SDL_Event event{};
    event.type = down ? SDL_KEYDOWN : SDL_KEYUP;
    event.key.state = down ? SDL_PRESSED : SDL_RELEASED;
    event.key.keysym.scancode = code;
    event.key.keysym.sym = SDL_GetKeyFromScancode(code);
    event.key.keysym.mod = shift ? KMOD_LSHIFT : KMOD_NONE;
    event.key.timestamp = SDL_GetTicks();
    SDL_PushEvent(&event);
}

void sleepMs(int ms) {
    std::this_thread::sleep_for(std::chrono::milliseconds{ms});
}

SDL_Joystick* pad = nullptr;
SDL_JoystickID target = -1; // controller the window already listens to, if any
pocket_lofi::input::FaceButtons faceButtons = pocket_lofi::input::FaceButtons::Positions;

// SDL button that the window reads as the app's action with the current --face-buttons.
SDL_GameControllerButton faceSdlButton(pocket_lofi::input::Action action) {
    using pocket_lofi::input::SdlFace;
    switch (pocket_lofi::input::faceButton(action, faceButtons).value_or(SdlFace::A)) {
    case SdlFace::A: return SDL_CONTROLLER_BUTTON_A;
    case SdlFace::B: return SDL_CONTROLLER_BUTTON_B;
    case SdlFace::X: return SDL_CONTROLLER_BUTTON_X;
    case SdlFace::Y: return SDL_CONTROLLER_BUTTON_Y;
    }
    return SDL_CONTROLLER_BUTTON_INVALID;
}
pocket_lofi::ui::SessionReport* report = nullptr;

void reportLine(std::string_view kind, const std::string& text) {
    if (report != nullptr) report->line(kind, text);
}

void pushControllerEvent(SDL_GameControllerButton button, bool down) {
    SDL_Event event{};
    event.type = down ? SDL_CONTROLLERBUTTONDOWN : SDL_CONTROLLERBUTTONUP;
    event.cbutton.timestamp = SDL_GetTicks();
    event.cbutton.which = target;
    event.cbutton.button = static_cast<Uint8>(button);
    event.cbutton.state = down ? SDL_PRESSED : SDL_RELEASED;
    SDL_PushEvent(&event);
}

void pushControllerAxis(SDL_GameControllerAxis axis, Sint16 value) {
    SDL_Event event{};
    event.type = SDL_CONTROLLERAXISMOTION;
    event.caxis.timestamp = SDL_GetTicks();
    event.caxis.which = target;
    event.caxis.axis = static_cast<Uint8>(axis);
    event.caxis.value = value;
    SDL_PushEvent(&event);
}

// Sets one control of the virtual controller; false for an unknown name.
bool setControl(const std::string& name, bool down) {
    struct Button { const char* name; SDL_GameControllerButton button; };
    using pocket_lofi::input::Action;
    const Button buttons[] = {
        {"a", faceSdlButton(Action::East)}, {"b", faceSdlButton(Action::South)},
        {"x", faceSdlButton(Action::West)}, {"y", faceSdlButton(Action::North)},
        {"l1", SDL_CONTROLLER_BUTTON_LEFTSHOULDER}, {"r1", SDL_CONTROLLER_BUTTON_RIGHTSHOULDER},
        {"up", SDL_CONTROLLER_BUTTON_DPAD_UP}, {"down", SDL_CONTROLLER_BUTTON_DPAD_DOWN},
        {"left", SDL_CONTROLLER_BUTTON_DPAD_LEFT}, {"right", SDL_CONTROLLER_BUTTON_DPAD_RIGHT},
        {"select", SDL_CONTROLLER_BUTTON_BACK}, {"start", SDL_CONTROLLER_BUTTON_START},
        {"menu", SDL_CONTROLLER_BUTTON_GUIDE},
    };
    if (pad == nullptr && target < 0) {
        return false;
    }
    if (name == "l2" || name == "r2") {
        const auto axis = name == "l2" ? SDL_CONTROLLER_AXIS_TRIGGERLEFT : SDL_CONTROLLER_AXIS_TRIGGERRIGHT;
        if (target >= 0) {
            pushControllerAxis(axis, down ? 32767 : 0);
            return true;
        }
        return SDL_JoystickSetVirtualAxis(pad, axis, down ? 32767 : 0) == 0;
    }
    for (const auto& button : buttons) {
        if (name == button.name) {
            if (target >= 0) {
                pushControllerEvent(button.button, down);
                return true;
            }
            return SDL_JoystickSetVirtualButton(pad, button.button, down ? 1 : 0) == 0;
        }
    }
    return false;
}

void attachPad() {
    // Same choice as input::Diagnostics::openFirst: the first mapped controller.
    for (int device = 0; device < SDL_NumJoysticks(); ++device) {
        if (SDL_IsGameController(device)) {
            target = SDL_JoystickGetDeviceInstanceID(device);
            const char* name = SDL_GameControllerNameForIndex(device);
            reportLine("INPUT", std::string{"mode=events controller="} + (name ? name : "unknown") +
                             " (a mapped controller is open; do not touch it)");
            return;
        }
    }
    const int index = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, SDL_CONTROLLER_AXIS_MAX,
                                                SDL_CONTROLLER_BUTTON_MAX, 0);
    pad = index < 0 ? nullptr : SDL_JoystickOpen(index);
    if (pad == nullptr) {
        std::fprintf(stderr, "e2e: virtual controller unavailable: %s\n", SDL_GetError());
        reportLine("ERROR", std::string{"virtual controller unavailable: "} + SDL_GetError());
    } else {
        reportLine("INPUT", "mode=virtual controller");
    }
}

void press(const Step& step, int ms) {
    const auto code = SDL_GetScancodeFromName(step.key.c_str());
    if (step.shift) {
        pushKey(SDL_SCANCODE_LSHIFT, true, true);
    }
    pushKey(code, true, step.shift);
    sleepMs(ms);
    pushKey(code, false, step.shift);
    if (step.shift) {
        pushKey(SDL_SCANCODE_LSHIFT, false, false);
    }
}

void run(const std::vector<Step>& steps) {
    // Let the window finish opening devices and drawing its first frame.
    sleepMs(800);
    const bool gamepad = std::any_of(steps.begin(), steps.end(), [](const Step& step) { return step.count == -1; });
    if (gamepad) {
        attachPad();
        sleepMs(300);
    }
    for (const auto& step : steps) {
        if (step.command == "note") {
            reportLine("NOTE", step.key);
            continue;
        }
        if (step.command != "wait") {
            reportLine("STEP", step.command + (step.key.empty() ? "" : " " + step.key) +
                            (step.command == "btn" || step.command == "hold" ? " " + std::to_string(step.ms) : "") +
                            (step.command == "repeat" ? " x" + std::to_string(step.count) : "") +
                            (step.shift ? " shift" : ""));
        }
        if (step.command == "btn" || step.command == "sel") {
            const bool chord = step.command == "sel";
            bool ok = !chord || setControl("select", true);
            if (chord) sleepMs(40);
            ok = setControl(step.key, true) && ok;
            sleepMs(step.ms);
            ok = setControl(step.key, false) && ok;
            if (chord) {
                sleepMs(40);
                ok = setControl("select", false) && ok;
            }
            if (!ok) {
                std::fprintf(stderr, "e2e: gamepad step failed: %s %s\n", step.command.c_str(), step.key.c_str());
                reportLine("ERROR", "gamepad step failed: " + step.command + " " + step.key);
            }
            sleepMs(60);
            continue;
        }
        if (step.command == "down" || step.command == "up") {
            if (!setControl(step.key, step.command == "down")) {
                std::fprintf(stderr, "e2e: gamepad step failed: %s %s\n", step.command.c_str(), step.key.c_str());
                reportLine("ERROR", "gamepad step failed: " + step.command + " " + step.key);
            }
            sleepMs(60);
            continue;
        }
        if (step.command == "wait") {
            sleepMs(step.ms);
        } else if (step.command == "tap") {
            press(step, 30);
            sleepMs(30);
        } else if (step.command == "hold") {
            press(step, step.ms);
            sleepMs(30);
        } else if (step.command == "repeat") {
            for (int i = 0; i < step.count; ++i) {
                press(step, 30);
                sleepMs(30);
            }
        } else if (step.command == "quit") {
            break;
        }
    }
    reportLine("NOTE", "script finished");
    SDL_Event quit{};
    quit.type = SDL_QUIT;
    SDL_PushEvent(&quit);
}
}

int main(int argc, char* argv[]) {
    SDL_SetMainReady();
    if (argc < 2) {
        std::fputs("Usage: pocket-lofi-e2e SCRIPT [--data-root DIR] [--kit DIR] [--pad ID FILE]... [--theme ID] "
                   "[--report FILE] [--latency-probe] [--audio-frames 128|256|512|1024] "
                   "[--face-buttons positions|labels]\n", stderr);
        return 2;
    }
    std::vector<Step> steps;
    if (!parseScript(argv[1], steps)) {
        return 2;
    }
    pocket_lofi::PerformWavPaths paths{};
    const char* dataRoot = nullptr;
    const char* kit = nullptr;
    std::string_view theme; // like the app: without --theme the saved setting applies (ST-01)
    const char* reportPath = nullptr;
    bool latencyProbe = false;
    bool builtinPadTest = false;
    int audioFrames = 0;
    for (int arg = 2; arg < argc; ++arg) {
        const std::string_view option{argv[arg]};
        if (option == "--builtin-pad-test") {
            builtinPadTest = true;
        } else if (option == "--report" && arg + 1 < argc) {
            reportPath = argv[++arg];
        } else if (option == "--latency-probe") {
            latencyProbe = true;
        } else if (option == "--audio-frames" && arg + 1 < argc) {
            audioFrames = std::atoi(argv[++arg]);
            if (!pocket_lofi::audio::AudioOutput::validBlock(audioFrames)) {
                std::fprintf(stderr, "e2e: invalid --audio-frames %s\n", argv[arg]);
                return 2;
            }
        } else if (option == "--face-buttons" && arg + 1 < argc) {
            const auto mode = pocket_lofi::input::parseFaceButtons(argv[++arg]);
            if (!mode) {
                std::fprintf(stderr, "e2e: invalid --face-buttons %s\n", argv[arg]);
                return 2;
            }
            faceButtons = *mode;
        } else if (option == "--theme" && arg + 1 < argc) {
            theme = argv[++arg];
        } else if (option == "--data-root" && arg + 1 < argc) {
            dataRoot = argv[++arg];
        } else if (option == "--kit" && arg + 1 < argc) {
            kit = argv[++arg];
        } else if (option == "--pad" && arg + 2 < argc) {
            const auto pad = pocket_lofi::parsePadId(argv[arg + 1]);
            if (!pad) {
                return 2;
            }
            paths[*pad] = argv[arg + 2];
            arg += 2;
        } else {
            std::fprintf(stderr, "e2e: unknown option %s\n", argv[arg]);
            return 2;
        }
    }
    pocket_lofi::ui::SessionReport sessionReport;
    if (reportPath != nullptr) {
        if (!sessionReport.open(reportPath)) {
            std::fprintf(stderr, "e2e: cannot write report %s\n", reportPath);
            return 2;
        }
        report = &sessionReport;
        std::string command = "pocket-lofi-e2e";
        for (int arg = 1; arg < argc; ++arg) {
            command += ' ';
            command += argv[arg];
        }
        report->line("RUN", command);
    }
    if (builtinPadTest) {
        if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) != 0 ||
            SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, SDL_CONTROLLER_AXIS_MAX,
                                      SDL_CONTROLLER_BUTTON_MAX, 0) < 0) {
            std::fprintf(stderr, "e2e: --builtin-pad-test: %s\n", SDL_GetError());
            return 2;
        }
    }
    std::thread driver{run, std::cref(steps)};
    const int status = pocket_lofi::ui::runWindow(theme, false, false, true, paths, {}, dataRoot, kit, latencyProbe,
                                                  audioFrames, report, faceButtons);
    driver.join();
    if (builtinPadTest) {
        SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
    }
    if (report != nullptr) {
        report->line("RUN", "exit status " + std::to_string(status));
    }
    return status;
}
