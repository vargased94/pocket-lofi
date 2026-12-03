#include "window.hpp"
#include "diagnostic_font.hpp"
#include "perform_font.hpp"
#include "audio/diagnostic_tone.hpp"
#include "input/diagnostics.hpp"
#include "ui/perform_pad_input.hpp"
#include "ui/workspace_navigation.hpp"
#include "ui/chop_input.hpp"
#include "ui/seq_input.hpp"
#include "ui/fx_input.hpp"
#include "ui/mix_input.hpp"
#include "ui/app_settings.hpp"
#include "ui/fx_presets.hpp"
#include "song_input.hpp"
#include "latency_probe.hpp"
#include "ui/session_report.hpp"
#include "ui/workspace_controller.hpp"
#include "ui/virtual_keyboard.hpp"
#include "ui/desktop_library.hpp"
#include "storage/perform_kit.hpp"
#include "core/hit_history.hpp"
#include "core/onset_detect.hpp"
#include "theme_palettes.hpp"

#include <SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <cstdio>
#include <filesystem>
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

// Pad colour tags (ADR-039): six tones taken from the theme, so every theme keeps its look.
std::uint32_t blend(std::uint32_t a, std::uint32_t b) noexcept {
    return (((a >> 16 & 0xffU) + (b >> 16 & 0xffU)) / 2) << 16 | (((a >> 8 & 0xffU) + (b >> 8 & 0xffU)) / 2) << 8 |
           ((a & 0xffU) + (b & 0xffU)) / 2;
}

std::uint32_t padTagColor(const Palette& palette, int tag) noexcept {
    switch (tag) {
        case 1: return palette.accent;
        case 2: return palette.foreground;
        case 3: return palette.muted;
        case 4: return blend(palette.accent, palette.background);
        case 5: return blend(palette.accent, palette.foreground);
        default: return blend(palette.muted, palette.accent);
    }
}

bool drawPerform(SDL_Renderer* renderer, const Palette& palette, const PerformPadInput& padInput,
                 const PerformWavPaths& paths, const Waveform& waveform, const PerformFont& font,
                 const audio::KitAssets& kit) {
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
        // Colour tag: a stripe along the bottom edge of the pad.
        if (kit[pad] && kit[pad].color != 0 &&
            !fill(renderer, padTagColor(palette, kit[pad].color), {x + 2, y + padHeight - 4, padWidth - 4, 2})) {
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

// What the FX page shows: main's copy of the master FX settings (FX-01).
struct FxView {
    const MasterFxSettings& settings;
    const FxCursor& cursor;
    const LevelMeter* meter = nullptr;
};

// Master level meter (ME-01): L/R peak bars on a -48..0 dBFS scale with a 2 s hold
// tick, short-term loudness and LIM while the limiter acts. Null when audio is off.
inline constexpr double meterFloorDb = -48.0;

std::string meterText(const LevelMeter* meter) {
    if (meter == nullptr) {
        return "METER OFF";
    }
    const double lufs = meter->shortTermLufs();
    std::array<char, 24> text{};
    if (lufs < -70.0) {
        std::snprintf(text.data(), text.size(), "S -INF%s", meter->limiting() ? " LIM" : "");
    } else {
        std::snprintf(text.data(), text.size(), "S %.1f%s", lufs, meter->limiting() ? " LIM" : "");
    }
    return text.data();
}

bool drawMeter(SDL_Renderer* renderer, const Palette& palette, const PerformFont& font, const LevelMeter* meter,
               int x, int y, int width, int textX) {
    const auto position = [width](float level) {
        if (level <= 0.0F) {
            return 0;
        }
        const double dbfs = std::clamp(20.0 * std::log10(static_cast<double>(level)), meterFloorDb, 0.0);
        return static_cast<int>(std::lround((dbfs - meterFloorDb) / -meterFloorDb * width));
    };
    for (std::size_t channel = 0; channel < 2; ++channel) {
        const int top = y + static_cast<int>(channel) * 5;
        const float level = meter != nullptr ? meter->peak(channel) : 0.0F;
        const int filled = position(level);
        // Above -6 dBFS the bar switches to the accent colour.
        if (!fill(renderer, palette.surface, {x, top, width, 3}) ||
            (filled > 0 && !fill(renderer, level > 0.5F ? palette.accent : palette.foreground, {x, top, filled, 3}))) {
            return false;
        }
    }
    if (meter != nullptr) {
        const int hold = position(meter->peakHold());
        if (hold > 0 && !fill(renderer, palette.accent, {x + std::min(hold, width - 1), y - 1, 1, 10})) {
            return false;
        }
    }
    const auto text = meterText(meter);
    return font.draw(renderer, text, textX, y + 9, meter != nullptr && meter->limiting() ? palette.accent
                                                                                          : palette.foreground, 7);
}

// What the RECORD page shows (RS-01).
struct RecordView {
    bool active = false;
    bool saving = false;
    double seconds = 0.0;
    double limit = 5.0;
    std::size_t pad = 0;
    const LevelMeter* meter = nullptr;
};

bool drawRecord(SDL_Renderer* renderer, const Palette& palette, const PerformFont& font, const RecordView& view) {
    const int width = static_cast<int>(std::lround(296.0 * std::clamp(view.seconds / view.limit, 0.0, 1.0)));
    std::array<char, 48> line{};
    std::snprintf(line.data(), line.size(), "%s  %.1f / %.0f S", view.active ? "REC" : view.saving ? "SAVING" : "READY",
                  view.seconds, view.limit);
    std::array<char, 48> target{};
    std::snprintf(target.data(), target.size(), "SOURCE MASTER OUT  TO PAD %s", padId(view.pad).data());
    return fill(renderer, palette.surface, {7, 48, 306, 30}) &&
           (width <= 0 || fill(renderer, view.active ? palette.accent : palette.muted, {12, 53, width, 20})) &&
           font.draw(renderer, line.data(), 12, 96, view.active ? palette.accent : palette.foreground, 10) &&
           font.draw(renderer, target.data(), 12, 118, palette.foreground, 8) &&
           font.draw(renderer, "SAVES SAMPLES/REC-NNN.WAV  PCM16 STEREO", 12, 136, palette.muted, 7) &&
           drawMeter(renderer, palette, font, view.meter, 12, 156, 200, 220);
}

// What the PRESETS page shows (FX-06).
struct PresetsView {
    const PresetCursor& cursor;
    const std::array<std::optional<MasterFxSettings>, userPresetSlots>& user;
    const MasterFxSettings& current;
};

bool drawPresets(SDL_Renderer* renderer, const Palette& palette, const PerformFont& font, const PresetsView& view) {
    for (std::size_t row = 0; row < presetRows; ++row) {
        const int y = 44 + static_cast<int>(row) * 16;
        const bool selected = row == view.cursor.row;
        const bool builtIn = row < builtInPresets().size();
        const auto slot = row - builtInPresets().size();
        const std::optional<MasterFxSettings> settings =
            builtIn ? std::optional{builtInPresets()[row].settings} : view.user[slot];
        const bool active = settings && *settings == view.current;
        std::string name = builtIn ? std::string{builtInPresets()[row].name} : "USER " + std::to_string(slot + 1);
        const auto color = selected ? palette.background : settings ? palette.foreground : palette.muted;
        if (!fill(renderer, selected ? palette.accent : palette.surface, {7, y, 306, 14}) ||
            !font.draw(renderer, name, 13, y + 11, color, 8) ||
            !font.draw(renderer, active ? "ACTIVE" : settings ? "" : "EMPTY", 250, y + 11, color, 7)) {
            return false;
        }
    }
    return true;
}

// What the SETTINGS page shows (ST-01); SYSTEM and POWER reuse the audio facts.
struct SettingsView {
    const AppSettings& settings;
    const SettingsCursor& cursor;
    int rate = 0;
    int frames = 0;
    std::string_view dataRoot;
    std::uint32_t droppedMeterBlocks = 0;
    std::string_view loadText;   // SYSTEM monitor (ADR-039): callback load of the last second
    std::string_view memoryText; // resident memory and kit audio
};

// SYSTEM monitor (ADR-039): callback load per second from the CON-06 histogram,
// resident memory and the audio memory of the kit.
struct SystemMonitorState {
    audio::CallbackLoadSnapshot last{};
    Uint32 at = 0;
    std::string load = "-";
    std::string memory = "-";
};

void updateSystemMonitor(SystemMonitorState& state, const audio::CallbackLoadSnapshot& now, std::size_t kitBytes,
                         std::size_t skipBytes) {
    std::uint64_t blocks = 0;
    std::uint64_t weighted = 0;
    std::size_t peak = 0;
    for (std::size_t bin = 0; bin < now.histogram.size(); ++bin) {
        const auto count = now.histogram[bin] >= state.last.histogram[bin] ? now.histogram[bin] - state.last.histogram[bin] : 0;
        blocks += count;
        weighted += count * bin;
        peak = count != 0 ? bin : peak;
    }
    const auto overruns = now.overruns >= state.last.overruns ? now.overruns - state.last.overruns : 0;
    std::array<char, 48> load{};
    if (blocks == 0) {
        std::snprintf(load.data(), load.size(), "NO AUDIO BLOCKS");
    } else {
        std::snprintf(load.data(), load.size(), "AVG %u%% PEAK %zu%%%s  LATE %llu", static_cast<unsigned>(weighted / blocks),
                      peak, peak + 1 >= audio::CallbackLoadSnapshot::bins ? "+" : "", static_cast<unsigned long long>(overruns));
    }
    state.load = load.data();
    std::array<char, 48> memory{};
    const auto resident = residentKilobytes();
    std::snprintf(memory.data(), memory.size(), "RSS %s  KIT %zu MB  SKIP %zu MB",
                  resident ? (std::to_string(*resident / 1024) + " MB").c_str() : "-", kitBytes >> 20, skipBytes >> 20);
    state.memory = memory.data();
    state.last = now;
}

// GROOVE (GR-01): swing templates for the edited pattern.
struct GrooveTemplate {
    std::string_view name;
    int swing;
};
inline constexpr std::array<GrooveTemplate, 6> grooveTemplates{{
    {"STRAIGHT", 50}, {"LIGHT", 54}, {"MEDIUM", 58}, {"HEAVY", 62}, {"LAZY", 66}, {"MAXIMUM", 75}}};
struct GrooveView {
    const Pattern& pattern;
    std::size_t patternIndex;
    std::size_t row;
};

bool drawSettings(SDL_Renderer* renderer, const Palette& palette, const PerformFont& font, const SettingsView& view) {
    std::array<char, 48> offset{};
    std::snprintf(offset.data(), offset.size(), "%d MS", view.settings.recordingOffsetMs);
    std::array<char, 48> audio{};
    if (view.rate > 0) {
        std::snprintf(audio.data(), audio.size(), "%d HZ  %d FR", view.rate, view.frames);
    } else {
        std::snprintf(audio.data(), audio.size(), "OFF");
    }
    std::string theme{paletteFor(view.settings.theme).name};
    std::transform(theme.begin(), theme.end(), theme.begin(), [](unsigned char c) {
        return static_cast<char>(std::toupper(c));
    });
    std::string root{view.dataRoot.size() > 26 ? view.dataRoot.substr(view.dataRoot.size() - 26) : view.dataRoot};
    std::transform(root.begin(), root.end(), root.begin(), [](unsigned char c) {
        return static_cast<char>(std::toupper(c));
    });
    const std::array<std::pair<std::string_view, std::string>, 5> rows{{
        {"THEME", theme}, {"REC OFFSET", offset.data()}, {"AUDIO", audio.data()}, {"DATA", root},
        {"VERSION", POCKET_LOFI_VERSION}}};
    for (std::size_t row = 0; row < rows.size(); ++row) {
        const int y = 46 + static_cast<int>(row) * 25;
        const bool editable = row < static_cast<std::size_t>(SettingsRow::Count);
        const bool selected = editable && row == static_cast<std::size_t>(view.cursor.row);
        const auto color = selected ? palette.background : editable ? palette.foreground : palette.muted;
        if (!fill(renderer, selected ? palette.accent : palette.surface, {7, y, 306, 22}) ||
            !font.draw(renderer, rows[row].first, 13, y + 14, color, 9) ||
            !font.draw(renderer, rows[row].second, 130, y + 14, color, 8)) {
            return false;
        }
    }
    return true;
}

// What the MIX page shows: main's copy of the pad channels (MX-01).
struct MixView {
    const MixerSettings& settings;
    const MixCursor& cursor;
    const LevelMeter* meter = nullptr;
};

bool drawMix(SDL_Renderer* renderer, const Palette& palette, const PerformFont& font,
             const PerformWavPaths& paths, const MixView& mix) {
    constexpr int barX = 92;
    constexpr int barWidth = 80;
    constexpr int span = maxPadVolumeDb - minPadVolumeDb;
    constexpr std::array<std::string_view, mixFieldCount> fieldNames{"VOL", "PAN", "CUT", "BUS"};
    constexpr std::array<std::string_view, mixBusFieldCount> busFieldNames{"VOL", "FILTER", "DRIVE", "DUCK"};
    constexpr int zeroX = barX + barWidth * (0 - minPadVolumeDb) / span;
    const bool solos = mix.settings.anySolo();
    std::array<char, 32> heading{};
    if (mix.cursor.buses() && mix.cursor.row == mixSidechainRow) {
        std::snprintf(heading.data(), heading.size(), "BUSES  SIDECHAIN %s",
                      mix.cursor.busField == MixBusField::Filter ? "RELEASE" : "KEY");
    } else if (mix.cursor.buses()) {
        std::snprintf(heading.data(), heading.size(), "BUSES  BUS %c  %s", static_cast<char>('A' + mix.cursor.row),
                      busFieldNames[static_cast<std::size_t>(mix.cursor.busField)].data());
    } else {
        std::snprintf(heading.data(), heading.size(), "BANK %c  PAD %02zu  %s",
                      static_cast<char>('A' + mix.cursor.bank), mix.cursor.row + 1,
                      fieldNames[static_cast<std::size_t>(mix.cursor.field)].data());
    }
    if (!font.draw(renderer, heading.data(), 9, 55, palette.muted, 7) ||
        !drawMeter(renderer, palette, font, mix.meter, 124, 46, 110, 240)) {
        return false;
    }
    if (mix.cursor.buses()) {
        // Buses A..C (ADR-033): volume bar, FILTER and DRIVE, mute; the pads routed there.
        for (std::size_t row = 0; row < mixerBusCount; ++row) {
            const auto& bus = mix.settings.buses[row];
            const bool selected = row == mix.cursor.row;
            const auto color = selected ? palette.accent : bus.mute ? palette.muted : palette.foreground;
            const auto fieldColor = [&](MixBusField field) {
                return selected && mix.cursor.busField != field ? palette.foreground : color;
            };
            int routed = 0;
            for (const auto& pad : mix.settings.pads) {
                routed += pad.bus == static_cast<int>(row) + 1 ? 1 : 0;
            }
            const int y = 61 + static_cast<int>(row) * 18;
            std::array<char, 16> name{};
            std::snprintf(name.data(), name.size(), "BUS %c  %d", static_cast<char>('A' + row), routed);
            std::array<char, 12> filter{};
            std::snprintf(filter.data(), filter.size(), bus.filter >= maxBusFilter ? "F--" : "F%d", bus.filter);
            std::array<char, 12> drive{};
            std::snprintf(drive.data(), drive.size(), bus.drive == 0 ? "D--" : "D%d", bus.drive);
            std::array<char, 12> duck{};
            std::snprintf(duck.data(), duck.size(), bus.duck == 0 ? "DK--" : "DK%d", bus.duck);
            const int filled = barWidth * (bus.volumeDb - minPadVolumeDb) / span;
            if (!font.draw(renderer, name.data(), 9, y + 8, color, 8) ||
                !fill(renderer, palette.surface, {barX, y, barWidth, 10}) ||
                (filled > 0 && !fill(renderer, selected ? palette.accent : palette.muted, {barX, y, filled, 10})) ||
                !fill(renderer, palette.foreground, {zeroX, y - 1, 1, 12}) ||
                !font.draw(renderer, mixVolumeText(bus.volumeDb).data(), 178, y + 8,
                           fieldColor(MixBusField::Volume), 8) ||
                !font.draw(renderer, filter.data(), 210, y + 8, fieldColor(MixBusField::Filter), 7) ||
                !font.draw(renderer, drive.data(), 236, y + 8, fieldColor(MixBusField::Drive), 7) ||
                !font.draw(renderer, duck.data(), 262, y + 8, fieldColor(MixBusField::Duck), 7) ||
                !font.draw(renderer, "M", 300, y + 8, bus.mute ? palette.accent : palette.muted, 8)) {
                return false;
            }
        }
        // Sidechain (ADR-039): the key pad and the release of the ducking.
        const bool sidechain = mix.cursor.row == mixSidechainRow;
        const int y = 61 + static_cast<int>(mixSidechainRow) * 18;
        std::array<char, 16> key{};
        std::snprintf(key.data(), key.size(), "KEY %s",
                      mix.settings.duckKey == noDuckKey ? "OFF"
                                                        : padId(static_cast<std::size_t>(mix.settings.duckKey)).data());
        std::array<char, 16> release{};
        std::snprintf(release.data(), release.size(), "REL %dMS", mix.settings.duckRelease);
        const auto sideColor = [&](MixBusField field) {
            const bool edited = (field == MixBusField::Filter) == (mix.cursor.busField == MixBusField::Filter);
            return sidechain && edited ? palette.accent : palette.foreground;
        };
        return font.draw(renderer, "SIDECHAIN", 9, y + 8, sidechain ? palette.accent : palette.foreground, 8) &&
               font.draw(renderer, key.data(), 92, y + 8, sideColor(MixBusField::Volume), 8) &&
               font.draw(renderer, release.data(), 178, y + 8, sideColor(MixBusField::Filter), 8) &&
               font.draw(renderer, "PADS JOIN A BUS WITH THE BUS FIELD", 9, 61 + 5 * 18, palette.muted, 7);
    }
    // Per-pad level (MT-02): a line under the volume bar, -48..0 dBFS.
    const auto drawPadLevel = [&](std::size_t pad, int y) {
        const float level = mix.meter != nullptr ? mix.meter->padPeak(pad) : 0.0F;
        if (level <= 0.0F) {
            return true;
        }
        const double dbfs = std::clamp(20.0 * std::log10(static_cast<double>(level)), -48.0, 0.0);
        const int width = static_cast<int>(std::lround((dbfs + 48.0) / 48.0 * barWidth));
        return width <= 0 || fill(renderer, level > 0.5F ? palette.accent : palette.foreground, {barX, y, width, 2});
    };
    for (std::size_t line = 0; line < mixVisibleRows; ++line) {
        const auto row = mix.cursor.firstRow + line;
        const auto pad = mix.cursor.bank * performBankSize + row;
        const auto& channel = mix.settings.pads[pad];
        const bool selected = row == mix.cursor.row;
        const bool audible = mix.settings.audible(pad);
        const auto color = selected ? palette.accent : audible ? palette.foreground : palette.muted;
        // On the selected row only the edited field is highlighted.
        const auto fieldColor = [&](MixField field) {
            return selected && mix.cursor.field != field ? palette.foreground : color;
        };
        const int y = 61 + static_cast<int>(line) * 18;
        const auto id = padId(pad);
        std::string label{id.data()};
        label += ' ';
        label += sampleName(paths[pad]).substr(0, 6);
        const int filled = barWidth * (channel.volumeDb - minPadVolumeDb) / span;
        if (!font.draw(renderer, label, 9, y + 8, color, 8) ||
            !fill(renderer, palette.surface, {barX, y, barWidth, 10}) ||
            (filled > 0 && !fill(renderer, audible ? (selected ? palette.accent : palette.muted) : palette.surface,
                                 {barX, y, filled, 10})) ||
            !fill(renderer, palette.foreground, {zeroX, y - 1, 1, 12}) ||
            !drawPadLevel(pad, y + 11) ||
            !font.draw(renderer, mixVolumeText(channel.volumeDb).data(), 178, y + 8,
                       fieldColor(MixField::Volume), 8) ||
            !font.draw(renderer, mixPanText(channel.pan).data(), 214, y + 8, fieldColor(MixField::Pan), 8) ||
            !font.draw(renderer, mixCutText(channel.lowCut).data(), 238, y + 8, fieldColor(MixField::Cut), 8) ||
            !font.draw(renderer, mixBusText(channel.bus), 274, y + 8, fieldColor(MixField::Bus), 8) ||
            !font.draw(renderer, "M", 288, y + 8, channel.mute ? palette.accent : palette.muted, 8) ||
            !font.draw(renderer, "S", 302, y + 8, channel.solo ? palette.accent : solos ? palette.foreground
                                                                               : palette.muted, 8)) {
            return false;
        }
    }
    return true;
}

bool drawFx(SDL_Renderer* renderer, const Palette& palette, const PerformFont& font, const FxView& fx) {
    constexpr int barX = 74;
    constexpr int barWidth = 195;
    for (std::size_t line = 0; line < fxVisibleRows; ++line) {
        const auto row = fx.cursor.firstRow + line;
        if (row >= fxRows.size()) {
            break;
        }
        const int y = 61 + static_cast<int>(line) * 18;
        const auto param = fxRows[row].param;
        const bool selected = row == fx.cursor.row;
        const auto color = selected ? palette.accent : palette.foreground;
        const int minimum = MasterFxSettings::minimum(param);
        const int span = MasterFxSettings::maximum(param) - minimum;
        const int value = fx.settings.get(param);
        const int filled = span > 0 ? barWidth * (value - minimum) / span : 0;
        if (!font.draw(renderer, fxRows[row].name, 9, y + 8, color, 8) ||
            !fill(renderer, palette.surface, {barX, y, barWidth, 10}) ||
            (filled > 0 && !fill(renderer, selected ? palette.accent : palette.muted, {barX, y, filled, 10})) ||
            !font.draw(renderer, fxValueText(param, value).data(), 277, y + 8, color, 8)) {
            return false;
        }
    }
    // Scroll position, then the chain order.
    std::array<char, 64> footer{};
    std::snprintf(footer.data(), footer.size(), "%02zu/%02zu  DJ>DLY>VERB>VNL>TAPE>WOW>BITS>FLT>ISO>GAIN",
                  fx.cursor.row + 1, fxRows.size());
    return font.draw(renderer, footer.data(), 9, 61 + static_cast<int>(fxVisibleRows) * 18 + 8, palette.muted, 7) &&
           drawMeter(renderer, palette, font, fx.meter, 9, 183, 150, 166);
}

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
        const auto pads = chop.assignCount();
        const auto last = padId(std::min<std::size_t>(chop.target() + pads - 1, performPadCount - 1));
        if (chop.keys() != ChopKeys::Off && !chop.targetsFit()) {
            std::snprintf(second.data(), second.size(), "16 KEYS DO NOT FIT FROM %s / PICK A01 B01 C01 D01",
                          target.data());
        } else if (chop.keys() != ChopKeys::Off && !chop.keysFit()) {
            std::snprintf(second.data(), second.size(), "KEYS OUT OF PITCH RANGE / LOWER PITCH");
        } else if (chop.keys() != ChopKeys::Off) {
            std::snprintf(second.data(), second.size(), "ASSIGN %s KEYS FROM %+d TO %s-%s",
                          chopKeysNames[static_cast<std::size_t>(chop.keys())].data(), chop.assignPitch(0),
                          target.data(), last.data());
        } else if (count > 1 && !chop.targetsFit()) {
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
    } else if (chop.parameter() == ChopParam::Slices || chop.parameter() == ChopParam::Mode ||
               chop.parameter() == ChopParam::Keys || chop.parameter() == ChopParam::Color) {
        // Slicing, keys and colour (ADR-038/039): SL counts only in EQUAL mode.
        std::array<char, 8> slices{};
        if (chop.mode() == ChopSliceMode::Equal) {
            std::snprintf(slices.data(), slices.size(), "%02d", chop.slices());
        } else {
            std::snprintf(slices.data(), slices.size(), "--");
        }
        std::array<char, 8> tag{};
        if (chop.color() == 0) {
            std::snprintf(tag.data(), tag.size(), "OFF");
        } else {
            std::snprintf(tag.data(), tag.size(), "%d", chop.color());
        }
        std::snprintf(second.data(), second.size(), "%s%cSL %s%cMODE %s%cKEYS %s%cTAG %s = %u PAD%s", source.data(),
                      mark(ChopParam::Slices), slices.data(), mark(ChopParam::Mode),
                      chopSliceModeNames[static_cast<std::size_t>(chop.mode())].data(), mark(ChopParam::Keys),
                      chopKeysNames[static_cast<std::size_t>(chop.keys())].data(), mark(ChopParam::Color), tag.data(),
                      static_cast<unsigned>(chop.assignCount()), chop.assignCount() == 1 ? "" : "S");
    } else {
        std::array<char, 8> choke{};
        if (chop.choke() == 0) {
            std::snprintf(choke.data(), choke.size(), "OFF");
        } else {
            std::snprintf(choke.data(), choke.size(), "%d", chop.choke());
        }
        // Profile shown by its first three letters: CLE, VIN, DIG, ANA (PR-01).
        const auto profile = soundProfileNames[static_cast<std::size_t>(chop.profile())].substr(0, 3);
        std::snprintf(second.data(), second.size(), "%s%cPITCH %+d%cREV %s%cLOOP %s%cGATE %s%cCHOKE %s%cPRF %.3s%cSL %02d",
                      source.data(), mark(ChopParam::Pitch), chop.pitch(),
                      mark(ChopParam::Reverse), chop.reverse() ? "ON" : "OFF",
                      mark(ChopParam::Loop), chop.loop() ? "ON" : "OFF",
                      mark(ChopParam::Gate), chop.gate() ? "ON" : "OFF", mark(ChopParam::Choke), choke.data(),
                      mark(ChopParam::Profile), profile.data(), mark(ChopParam::Slices), chop.slices());
    }
    return line(first.data(), 177, palette.foreground) && line(second.data(), 193, palette.accent);
}

bool drawWorkspacePreview(SDL_Renderer* renderer, const Palette& palette, WorkspacePage page,
                          const PerformFont& font, const PerformWavPaths& paths,
                          std::size_t selectedPad, const Waveform& waveform, const VirtualKeyboard& keyboard,
                          const BrowserState& browser, const ChopEditor& chop, const SeqView& seq,
                          const FxView& fx, const MixView& mix, const SettingsView& settings,
                          const PresetsView& presets, const RecordView& record, const GrooveView& groove) {
    const auto text = [&](std::string_view label, int x, int baseline, int size = 8) {
        return font.draw(renderer, label, x, baseline, palette.foreground, size);
    };
    if (page == WorkspacePage::Chop) {
        return drawChop(renderer, palette, font, waveform, chop, selectedPad, paths);
    }
    if (page == WorkspacePage::Seq) {
        return drawSeq(renderer, palette, font, paths, seq);
    }
    if (page == WorkspacePage::Fx) {
        return drawFx(renderer, palette, font, fx);
    }
    if (page == WorkspacePage::Mix) {
        return drawMix(renderer, palette, font, paths, mix);
    }
    if (page == WorkspacePage::Settings) {
        return drawSettings(renderer, palette, font, settings);
    }
    if (page == WorkspacePage::Presets) {
        return drawPresets(renderer, palette, font, presets);
    }

    if (page == WorkspacePage::Record) {
        return drawRecord(renderer, palette, font, record);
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
                !font.draw(renderer, file && entry.directory ? "DIR" : entry.package ? "PKG"
                                                                   : entry.recovery ? "AUTO" : "", 287, y + 12,
                           color, 7)) {
                return false;
            }
        }
        return true;
    }

    if (page == WorkspacePage::SoundProfile) {
        // PR-01: the four profiles of the pad open in Chop; PRF in Chop changes it.
        constexpr std::array<std::string_view, soundProfileCount> descriptions{
            "ORIGINAL SOUND", "12 BIT  26K HOLD  SOFT TOP", "8 BIT  22K  NEAREST  ALIASED", "SOFT DRIVE  WARM TOP"};
        for (std::size_t row = 0; row < soundProfileCount; ++row) {
            const int y = 46 + static_cast<int>(row) * 25;
            const bool current = chop.ready() && static_cast<std::size_t>(chop.profile()) == row;
            const auto color = current ? palette.background : palette.foreground;
            if (!fill(renderer, current ? palette.accent : palette.surface, {7, y, 306, 22}) ||
                !font.draw(renderer, soundProfileNames[row], 13, y + 14, color, 9) ||
                !font.draw(renderer, descriptions[row], 104, y + 14, color, 7)) {
                return false;
            }
        }
        std::array<char, 48> note{};
        if (chop.ready()) {
            std::snprintf(note.data(), note.size(), "PAD %s  %s  CHANGE WITH PRF IN CHOP",
                          padId(chop.sourcePad()).data(),
                          soundProfileNames[static_cast<std::size_t>(chop.profile())].data());
        } else {
            std::snprintf(note.data(), note.size(), "SELECT A PAD WITH A SAMPLE");
        }
        return font.draw(renderer, note.data(), 9, 46 + 4 * 25 + 14, palette.muted, 7);
    }
    // GROOVE (GR-01): swing templates for the pattern being edited in SEQ.
    if (page == WorkspacePage::Groove) {
        std::array<char, 48> head{};
        std::snprintf(head.data(), head.size(), "PTN%02zu  %d BPM  SWING %d%%", groove.patternIndex + 1,
                      groove.pattern.bpm, groove.pattern.swing);
        if (!font.draw(renderer, head.data(), 9, 55, palette.muted, 7)) {
            return false;
        }
        for (std::size_t row = 0; row < grooveTemplates.size(); ++row) {
            const int y = 62 + static_cast<int>(row) * 20;
            const bool selected = row == groove.row;
            const bool active = grooveTemplates[row].swing == groove.pattern.swing;
            const auto color = selected ? palette.background : palette.foreground;
            std::array<char, 16> value{};
            std::snprintf(value.data(), value.size(), "%d%%", grooveTemplates[row].swing);
            if (!fill(renderer, selected ? palette.accent : palette.surface, {7, y, 306, 17}) ||
                !font.draw(renderer, grooveTemplates[row].name, 13, y + 12, color, 8) ||
                !font.draw(renderer, value.data(), 150, y + 12, color, 8) ||
                !font.draw(renderer, active ? "ACTIVE" : "", 250, y + 12, color, 7)) {
                return false;
            }
        }
        return true;
    }
    // SYSTEM, POWER and MIDI (SY-01): live information, read-only.
    std::vector<std::pair<std::string, std::string>> info;
    const auto audioLine = settings.rate > 0 ? std::to_string(settings.rate) + " HZ  " + std::to_string(settings.frames) +
                                                   " FR"
                                             : std::string{"OFF"};
    const auto upper = [](std::string text) {
        std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) {
            return static_cast<char>(std::toupper(c));
        });
        return text;
    };
    if (page == WorkspacePage::System) {
        const char* audioDriver = SDL_GetCurrentAudioDriver();
        const char* videoDriver = SDL_GetCurrentVideoDriver();
        info = {{"VERSION", POCKET_LOFI_VERSION},
                {"PLATFORM", upper(SDL_GetPlatform())},
                {"CPU", std::to_string(SDL_GetCPUCount()) + " CORES  " + std::to_string(SDL_GetSystemRAM()) + " MB"},
                {"AUDIO", audioLine + "  " + upper(audioDriver != nullptr ? audioDriver : "-")},
                {"VIDEO", "640 X 480  " + upper(videoDriver != nullptr ? videoDriver : "-")},
                {"METER DROPS", std::to_string(settings.droppedMeterBlocks)},
                {"AUDIO LOAD", std::string{settings.loadText}},
                {"MEMORY", std::string{settings.memoryText}}};
    } else if (page == WorkspacePage::Power) {
        int seconds = -1;
        int percent = -1;
        const auto state = SDL_GetPowerInfo(&seconds, &percent);
        const char* stateName = state == SDL_POWERSTATE_ON_BATTERY ? "ON BATTERY"
                              : state == SDL_POWERSTATE_CHARGING   ? "CHARGING"
                              : state == SDL_POWERSTATE_CHARGED    ? "CHARGED"
                              : state == SDL_POWERSTATE_NO_BATTERY ? "NO BATTERY"
                                                                   : "UNKNOWN";
        info = {{"POWER", stateName},
                {"BATTERY", percent >= 0 ? std::to_string(percent) + "%" : std::string{"-"}},
                {"TIME LEFT", seconds >= 0 ? std::to_string(seconds / 60) + " MIN" : std::string{"-"}},
                {"AUDIO BLOCK", audioLine},
                {"TIP", "RAISE AUDIO FRAMES ON CRACKLES"}};
    } else if (page == WorkspacePage::Midi) {
        info = {{"MIDI", "NOT IN 1.0"},
                {"WHY", "NEEDS USB HOST TESTS ON THE CONSOLE"},
                {"CLOCK", "INTERNAL ONLY"},
                {"ROADMAP", "AFTER 1.0  SEE ROADMAP.MD"}};
    } else {
        return false;
    }
    // Eight rows (SYSTEM) are packed closer so they end above the status bar.
    const int pitch = info.size() > 6 ? 20 : 25;
    const int rowHeight = info.size() > 6 ? 18 : 22;
    for (std::size_t row = 0; row < info.size(); ++row) {
        const int y = 46 + static_cast<int>(row) * pitch;
        if (!fill(renderer, palette.surface, {7, y, 306, rowHeight}) ||
            !font.draw(renderer, info[row].first, 13, y + rowHeight - 8, palette.foreground, 8) ||
            !font.draw(renderer, std::string_view{info[row].second}.substr(0, 36), 98, y + rowHeight - 8,
                       palette.accent, 7)) {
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
                   const std::optional<audio::AudioOutput::ChainPlayback>& chainPlayback, const FxView& fx,
                   const MixView& mix, const SettingsView& settings, const PresetsView& presets,
                   const RecordView& record, const GrooveView& groove) {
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

    if (page == WorkspacePage::Perform && audioOutput.roll() != RollDivision::Off) {
        // Note repeat on (ADR-037).
        const auto roll = std::string{"ROLL "} + rollNames[static_cast<std::size_t>(audioOutput.roll())].data();
        if (!label(roll, 110, 37, palette.accent, 8)) {
            return false;
        }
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
    if (perform ? !drawPerform(renderer, palette, padInput, paths, waveform, font, kit)
                : page == WorkspacePage::Song ? !drawSong(renderer, palette, font, song, chainPlayback)
                : !drawWorkspacePreview(renderer, palette, page, font, paths, selected, waveform, keyboard,
                                        browser, chop, seq, fx, mix, settings, presets, record, groove)) {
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
        // Projects also exports the beat (EX-01): F3, or R1 on the controller.
        if (project && (!fill(renderer, palette.surface, {173, linkTop, linkWidth, 12}) ||
                        !label(browser.controller ? "R1 EXPORT" : "F3 EXPORT", 177, linkTop + 9, palette.accent, 7))) {
            return false;
        }
        if (project && !keyboard.confirmed().empty() &&
            !label(keyboard.confirmed().substr(0, 10), 256, 205, palette.foreground, 7)) {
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
    const auto hint = perform ? (browser.controller ? "DPAD PAD  SEL+L2 LOAD  SEL+UP SKIP-BACK  SEL+DOWN ROLL"
                                                   : "ARROWS PAD/BANK  SHIFT+2 LOAD  SHIFT+UP SKIP  SHIFT+DOWN ROLL")
        : page == WorkspacePage::Keyboard ? "ARROWS MOVE   L KEY   I DEL   J SPACE"
        : isWavBrowser(page) ? (browser.controller ? "DPAD BROWSE   A OPEN / ASSIGN   B BACK"
                                                          : "ARROWS BROWSE   ENTER ASSIGN   K BACK")
        : page == WorkspacePage::Projects
            ? (browser.controller ? "A OPEN/IMPORT  Y NAME  X SAVE  R1 EXPORT WAV  L1 PACKAGE"
                                  : "ENTER OPEN/IMPORT  F1 NAME  F2 SAVE  F3 WAV  F4 PACKAGE")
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
        : seqPage && seq.cursor.field == SeqField::Recall
            ? (browser.controller ? "A RECALL THE LAST PASS YOU PLAYED   X NEXT   B DONE"
                                  : "L RECALL THE LAST PASS YOU PLAYED   I NEXT   K DONE")
        : page == WorkspacePage::Seq && seq.cursor.field != SeqField::None
            ? (browser.controller ? "DPAD CHANGE   X NEXT   B DONE" : "ARROWS CHANGE   I NEXT   K DONE")
        : page == WorkspacePage::Seq
            ? (browser.controller ? "A STEP  B DEL  X EDIT  Y PREVIEW  START PLAY  SEL+START REC"
                                  : "L STEP  K DEL  I EDIT  J PREVIEW  SPACE PLAY  SHIFT+SPACE REC")
        : page == WorkspacePage::Groove
            ? (browser.controller ? "UP/DOWN TEMPLATE  A APPLY TO THE EDITED PATTERN  B BACK"
                                  : "UP/DOWN TEMPLATE  L APPLY TO THE EDITED PATTERN  ESC BACK")
        : page == WorkspacePage::Record
            ? (browser.controller ? "A REC 5 S  X SKIP-BACK 30 S  Y FLATTEN PAD  B BACK"
                                  : "L REC 5 S  I SKIP-BACK 30 S  J FLATTEN PAD  ESC BACK")
        : page == WorkspacePage::Presets
            ? (browser.controller ? "UP/DOWN SELECT  A LOAD  X SAVE TO USER SLOT  B BACK"
                                  : "UP/DOWN SELECT  L LOAD  I SAVE TO USER SLOT  ESC BACK")
        : page == WorkspacePage::Settings
            ? (browser.controller ? "UP/DOWN SETTING  LEFT/RIGHT CHANGE  L2/R2 -/+10 MS"
                                  : "UP/DOWN SETTING  LEFT/RIGHT CHANGE  2/4 -/+10 MS")
        : page == WorkspacePage::Mix
            ? (browser.controller ? "DPAD PAD/FINE  L2/R2 COARSE  Y FIELD  A MUTE  X SOLO  L1/R1 BANK"
                                  : "ARROWS PAD/FINE  2/4 COARSE  J FIELD  L MUTE  I SOLO  1/3 BANK")
        : page == WorkspacePage::Fx
            ? (browser.controller ? "UP/DOWN SELECT  LEFT/RIGHT -/+1  L2/R2 -/+10  Y OFF  X HOLD DJFX"
                                  : "UP/DOWN SELECT  LEFT/RIGHT -/+1  2/4 -/+10  J OFF  I HOLD DJFX")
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
              const char* startupKit, bool latencyProbe, int audioFrames, SessionReport* report,
              input::FaceButtons faceButtons) {
    SDL_SetMainReady();
    // The diagnostic should show controller activity even before the window has focus.
    SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1", SDL_HINT_DEFAULT);
    if (SDL_InitSubSystem(subsystems) != 0) {
        return reportError();
    }
    const SdlSession session;
    input::Diagnostics inputs{(anbernicDevelopment || performDevelopment) ? input::anbernicProfile
                                                                          : input::developmentProfile,
                              !performDevelopment, faceButtons};
    audio::AudioOutput audioOutput;
    const bool localWav = startupKit != nullptr ||
        std::any_of(padWavPaths.begin(), padWavPaths.end(), [](const char* path) { return path != nullptr; });
    const auto audioMode = performDevelopment ? audio::AudioOutput::Mode::Perform
                                              : audio::AudioOutput::Mode::Diagnostic;
    std::vector<Pattern> startupPatterns(maxPatterns); // From --kit (ADR-023, ADR-024).
    PatternChain startupSong{};                         // From --kit (ADR-028).
    MasterFxSettings startupFx{};                       // From --kit (ADR-029).
    MixerSettings startupMixer{};                       // From --kit (ADR-030).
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
        if (performDevelopment) {
            std::printf("INPUT face=%s\n", input::faceButtonsName(faceButtons));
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
                !storage::loadKitSong(startupKit, startupSong, error) ||
                !storage::loadKitFx(startupKit, startupFx, error) ||
                !storage::loadKitMixer(startupKit, startupMixer, error)) {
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
    // The active theme can change at run time from SETTINGS (ST-01).
    const Palette* currentPalette = &paletteFor(theme.empty() ? std::string_view{"amber"} : theme);
    const auto windowTitle = [&] {
        return std::string{"Pocket Lo-Fi | "} + (performDevelopment ? "Perform | " : "") +
               std::string{currentPalette->name};
    };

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
    // Saved settings (ST-01): the theme unless --theme was given, and the REC offset.
    AppSettings appSettings = dataFolders.root.empty() ? AppSettings{} : loadSettings(dataFolders.root);
    if (theme.empty()) {
        currentPalette = &paletteFor(appSettings.theme);
    } else {
        appSettings.theme = std::string{currentPalette->id};
    }
    if (audioOutput.available() && appSettings.recordingOffsetMs != 0) {
        static_cast<void>(audioOutput.setRecordingCompensation(static_cast<std::uint32_t>(appSettings.recordingOffsetMs)));
    }
    SettingsCursor settingsCursor;
    const std::string dataRootText = dataFolders.root.string();
    // FX presets (FX-06): user slots are read at start and after each save.
    PresetCursor presetCursor;
    std::array<std::optional<MasterFxSettings>, userPresetSlots> userPresets{};
    const auto reloadUserPresets = [&] {
        for (std::size_t slot = 0; slot < userPresetSlots; ++slot) {
            userPresets[slot] = loadUserPreset(dataFolders.root, slot);
        }
    };
    reloadUserPresets();
    // Resample (RS-01): main collects the captured master output, then the library
    // saves it as samples/REC-NNN.wav and assigns it to the selected pad.
    constexpr double recordSeconds = 5.0; // resample length (MIXER.md); ADR-035 left it unchanged
    bool captureActive = false;
    bool recordingPending = false;
    std::vector<float> captured;
    // Skip-back (ADR-036): requested, then copied once audio paused its ring, then
    // saved as samples/SKIP-NNN.wav to the pad selected at the request.
    bool skipBackWaiting = false;
    bool skipBackSaving = false;
    std::size_t skipBackPad = 0;
    std::vector<float> skipBackTake;
    // Retroactive recording (ADR-036): hits audio reported while the transport ran.
    HitHistory hitHistory;
    SystemMonitorState systemMonitor;
    std::size_t grooveRow = 0; // GROOVE page cursor (GR-01)
    Uint32 lastAutosave = SDL_GetTicks();
    std::string autosaveFingerprint;
    // Start with a free or the oldest slot, so the newest autosave of an earlier run
    // (the one to recover after a crash) is the last to be replaced.
    int autosaveSlot = 0;
    if (!dataFolders.recovery.empty()) {
        std::optional<std::filesystem::file_time_type> oldest;
        for (int slot = 0; slot < DesktopLibrary::autosaveSlots; ++slot) {
            std::error_code error;
            const auto marker = dataFolders.recovery / ("auto-" + std::to_string(slot + 1)) / "generation-1";
            const auto time = std::filesystem::last_write_time(marker, error);
            if (error) {
                autosaveSlot = slot; // free slot
                break;
            }
            if (!oldest || time < *oldest) {
                oldest = time;
                autosaveSlot = slot;
            }
        }
    }
    const auto placement = smokeTest ? WindowPosition{SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED}
                                     : initialPosition(placementFile);
    std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window{
        SDL_CreateWindow(windowTitle().c_str(), placement.x, placement.y,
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
    // Master FX (FX-01): main edits this copy and publishes it to audio. It starts
    // from --kit and travels with the kit in Projects (ADR-029).
    // Pad channels (MX-01): start from --kit and travel with the kit in Projects (ADR-030).
    MixerSettings mixer = startupMixer;
    MixCursor mixCursor;
    // Master meter (ME-01), fed from the audio queue on every loop iteration.
    LevelMeter levelMeter;
    levelMeter.configure(audioOutput.available() ? audioOutput.sampleRate() : 48'000);
    const LevelMeter* meterView = audioOutput.available() ? &levelMeter : nullptr;
    std::string drawnMeter;
    // F12 saves the next frame to DATA/screenshots/screen-NNN.bmp (QA aid; --perform-dev only).
    bool screenshotRequested = false;
    int screenshotNumber = 0;
    const auto saveScreenshot = [&]() {
        int width = 0;
        int height = 0;
        if (dataFolders.root.empty() || SDL_GetRendererOutputSize(renderer.get(), &width, &height) != 0) {
            return false;
        }
        std::error_code error;
        const auto folder = dataFolders.root / "screenshots";
        std::filesystem::create_directory(folder, error);
        std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> surface{
            SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_ARGB8888), &SDL_FreeSurface};
        if (error || !surface ||
            SDL_RenderReadPixels(renderer.get(), nullptr, SDL_PIXELFORMAT_ARGB8888, surface->pixels, surface->pitch) != 0) {
            return false;
        }
        // The next free number, so captures from earlier runs are never overwritten.
        std::array<char, 32> name{};
        do {
            std::snprintf(name.data(), name.size(), "screen-%03d.bmp", ++screenshotNumber);
        } while (screenshotNumber < 999 && std::filesystem::exists(folder / name.data(), error));
        return SDL_SaveBMP(surface.get(), (folder / name.data()).string().c_str()) == 0;
    };
    if (mixer != MixerSettings{} && !audioOutput.setMixer(mixer)) {
        mixer = {};
    }
    MasterFxSettings masterFx = startupFx;
    FxCursor fxCursor;
    if (masterFx != MasterFxSettings{} && !audioOutput.setMasterFx(masterFx)) {
        masterFx = {};
    }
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
        return performDevelopment ? drawWorkspace(renderer.get(), *currentPalette, page, padInput, audioOutput, fallback, *performFont, keyboard, browser, chop,
                                                  SeqView{patterns[seqCursor.pattern], seqCursor, padInput.bank(), audioOutput.playStep(),
                                                          audioOutput.playing(), audioOutput.recording() && !audioOutput.chainBusy(),
                                                          playback ? playback->slot : playingPattern,
                                                          playback ? playback->bpm : patterns[playingPattern].bpm},
                                                  song, playback, FxView{masterFx, fxCursor, meterView},
                                                  MixView{mixer, mixCursor, meterView},
                                                  SettingsView{appSettings, settingsCursor,
                                                               audioOutput.available() ? audioOutput.sampleRate() : 0,
                                                               audioOutput.available() ? audioOutput.blockFrames() : 0,
                                                               dataRootText, audioOutput.droppedMeterBlocks(),
                                                               systemMonitor.load, systemMonitor.memory},
                                                  PresetsView{presetCursor, userPresets, masterFx},
                                                  RecordView{captureActive, recordingPending,
                                                             static_cast<double>(captured.size() / 2) /
                                                                 std::max(audioOutput.available() ? audioOutput.sampleRate() : 48'000, 1),
                                                             recordSeconds, padInput.selectedPad(), meterView},
                                                  GrooveView{patterns[seqCursor.pattern], seqCursor.pattern, grooveRow}) :
                                    drawDiagnostics(renderer.get(), *currentPalette, inputs, audioOutput);
    };
    if (!renderer || SDL_RenderSetLogicalSize(renderer.get(), width, height) != 0 ||
        SDL_RenderSetIntegerScale(renderer.get(), SDL_TRUE) != 0 ||
        !drawFrame() ||
        (smokeTest && !verifyFrame(renderer.get(), *currentPalette, performDevelopment))) {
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
                if (!drawFrame() || !verifyFrame(renderer.get(), *currentPalette, true)) {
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
                    (color & 0xffffff) != currentPalette->accent) {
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
                           kitPad.reverse, kitPad.loop, kitPad.gate, kitPad.choke, kitPad.profile, kitPad.color)) {
                chopAsset = kitPad.asset.get();
            }
        }
    };
    const auto navigate = [&](WorkspacePage destination) {
        if (page != destination) {
            padInput.cancelHeld();
            audioOutput.setDjfxHeld(false); // a momentary effect never outlives its page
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
                library.save(std::string{keyboard.confirmed()}, audioOutput.kit(), patterns, song.chain, masterFx,
                             mixer);
                browser.status = "SAVING KIT";
            }
            return true;
        }
        if (!isFile && code == SDL_SCANCODE_F4) {
            // Kit package (PK-01): the selected kit into exports/NAME.plkit.
            if (panel.entries.empty() || panel.entries[panel.selected].package) {
                browser.status = "SELECT A KIT TO PACKAGE";
            } else {
                library.exportPackage(panel.entries[panel.selected].path);
                browser.status = "PACKAGING KIT";
            }
            return true;
        }
        if (!isFile && code == SDL_SCANCODE_F3) {
            // Offline render of the session snapshot on the library worker (EX-01).
            if (keyboard.confirmed().empty()) {
                browser.status = "SET A NAME WITH F1 TO EXPORT";
            } else if (!audioOutput.available()) {
                browser.status = "AUDIO UNAVAILABLE";
            } else {
                library.exportBeat(std::string{keyboard.confirmed()},
                                   audio::BeatExportRequest{audioOutput.kit(), patterns, song.chain, seqCursor.pattern,
                                                            masterFx, mixer, audioOutput.sampleRate()});
                browser.status = "EXPORTING WAV";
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
        } else if (entry.package) {
            library.importPackage(entry.path);
            browser.status = "IMPORTING PACKAGE";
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
            } else if (result->action == LibraryAction::Export || result->action == LibraryAction::Autosave) {
                // Status only: exports and autosaves do not change the session.
            } else if (result->success) {
                browser.pendingAudio = audioOutput.submitKit(std::move(result->assets));
                if (!browser.pendingAudio) {
                    browser.status = "AUDIO BUSY / KIT UNCHANGED";
                } else if (result->action == LibraryAction::Open) {
                    patterns = result->patterns;
                    ++patternGeneration;
                    song = {};
                    song.chain = result->song; // The kit's chain replaces the session's (ADR-028).
                    // So do its FX; a kit without FX turns them off (ADR-029).
                    masterFx = result->fx;
                    static_cast<void>(audioOutput.setMasterFx(masterFx));
                    // So do its channels; a kit without a mixer opens with neutral ones (ADR-030).
                    mixer = result->mixer;
                    static_cast<void>(audioOutput.setMixer(mixer));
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
    // Grid slices follow the tempo of the pattern edited in SEQ; HITS detects the
    // attacks of the region on main when the region or mode changed (ADR-038).
    const auto refreshChop = [&] {
        chop.setTempo(patterns[seqCursor.pattern].bpm);
        if (!chop.needsOnsets()) {
            return;
        }
        const auto& kitPad = audioOutput.kit()[chop.sourcePad()];
        if (!kitPad || kitPad.asset.get() != chopAsset) {
            chop.setOnsets(chop.region(), {});
            return;
        }
        const auto& clip = kitPad.asset->clip;
        const auto region = chop.region();
        std::array<std::uint32_t, maxOnsets> found{};
        std::size_t count = 0;
        if (const auto view = mapRegion(region, clip.sourceFrames(), clip.frames()); view && clip.frames() != 0) {
            const auto onsets = detectOnsets(clip.samples(), static_cast<std::uint32_t>(view->start),
                                             static_cast<std::uint32_t>(view->end),
                                             static_cast<std::uint32_t>(std::max(audioOutput.sampleRate(), 8'000)));
            for (std::size_t i = 0; i < onsets.count; ++i) {
                found[count++] = static_cast<std::uint32_t>(static_cast<std::uint64_t>(onsets.frames[i]) *
                                                            clip.sourceFrames() / clip.frames());
            }
        }
        chop.setOnsets(region, std::span<const std::uint32_t>{found.data(), count});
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
        // One slice (or key, ADR-038) per pad from the target on, all published in one kit change.
        const auto count = chop.assignCount();
        const bool keys = chop.keys() != ChopKeys::Off;
        if (!chop.targetsFit()) {
            browser.status = keys ? "16 KEYS DO NOT FIT / PADS UNCHANGED" : "SLICES DO NOT FIT / PADS UNCHANGED";
            return;
        }
        if (!chop.keysFit()) {
            browser.status = "KEYS OUT OF PITCH RANGE / PADS UNCHANGED";
            return;
        }
        try {
            const auto asset = updated[source].asset;
            for (std::uint32_t index = 0; index < count; ++index) {
                auto pad = audio::regionPad(asset, chop.assignRegion(index));
                if (!pad) {
                    browser.status = "INVALID REGION / PADS UNCHANGED";
                    return;
                }
                pad->pitch = static_cast<std::int8_t>(chop.assignPitch(index));
                pad->color = static_cast<std::uint8_t>(chop.color());
                pad->reverse = chop.reverse();
                pad->loop = chop.loop();
                pad->gate = chop.gate();
                pad->choke = static_cast<std::uint8_t>(chop.choke());
                pad->profile = chop.profile();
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
        if (keys) {
            browser.status = std::string{chopKeysNames[static_cast<std::size_t>(chop.keys())]} + " KEYS ON " +
                             padId(target).data() + "-" + padId(target + count - 1).data();
        } else if (count > 1) {
            browser.status = std::to_string(count) + " SLICES ASSIGNED TO " + padId(target).data() + "-" +
                             padId(target + count - 1).data();
        } else {
            browser.status = std::string{target == source ? "UPDATED " : "REGION ASSIGNED TO "} + padId(target).data();
        }
    };
    const auto handleChop = [&](const SDL_Event& event) {
        const auto outcome = handleChopEvent(chop, event);
        refreshChop();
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
                                                       chop.loop(), chop.profile())
                ? (chop.loop() ? "PREVIEW LOOP / B STOPS" : sliced ? "PREVIEW SLICE" : "PREVIEW REGION")
                : audioOutput.available() ? "AUDIO BUSY" : "AUDIO UNAVAILABLE";
        } else if (outcome.command == ChopCommand::Assign) {
            assignChop();
        }
        return true;
    };

    const auto startSkipBack = [&] {
        if (skipBackWaiting || skipBackSaving || recordingPending || captureActive) {
            browser.status = "STILL SAVING THE LAST RECORDING";
        } else if (!audioOutput.available()) {
            browser.status = "AUDIO UNAVAILABLE";
        } else if (!audioOutput.requestSkipBack()) {
            browser.status = "SKIP-BACK UNAVAILABLE";
        } else {
            skipBackWaiting = true;
            skipBackPad = padInput.selectedPad();
            browser.status = std::string{"SKIP-BACK TO "} + padId(skipBackPad).data();
        }
    };
    const auto flushReleases = [&] {
        padInput.takeReleases([&](std::size_t pad) {
            if (heldTriggers[pad] != 0) {
                audioOutput.releasePad(pad, heldTriggers[pad]);
                heldTriggers[pad] = 0;
            }
        });
    };

    // CON-06: the monitor and its closing summary outlive the probe, so the latency
    // lines come before the summary in the report.
    std::optional<SessionMonitor> monitor;
    struct MonitorSummary {
        std::optional<SessionMonitor>& monitor;
        const audio::AudioOutput& audio;
        ~MonitorSummary() {
            if (monitor) monitor->finish(audio.callbackLoad());
        }
    } monitorSummary{monitor, audioOutput};
    if (report != nullptr && report->isOpen()) {
        monitor.emplace(*report);
        SDL_version linked{};
        SDL_GetVersion(&linked);
        char text[256];
        std::snprintf(text, sizeof text, "pocket-lofi %s SDL compiled=%d.%d.%d linked=%d.%d.%d",
                      POCKET_LOFI_VERSION, SDL_MAJOR_VERSION, SDL_MINOR_VERSION, SDL_PATCHLEVEL,
                      linked.major, linked.minor, linked.patch);
        report->line("SYSTEM", text);
        report->line("SYSTEM", hostDescription());
        const char* videoDriver = SDL_GetCurrentVideoDriver();
        SDL_RendererInfo rendererInfo{};
        int outputWidth = 0;
        int outputHeight = 0;
        SDL_GetRendererOutputSize(renderer.get(), &outputWidth, &outputHeight);
        std::snprintf(text, sizeof text, "driver=%s renderer=%s output=%dx%d", videoDriver ? videoDriver : "none",
                      SDL_GetRendererInfo(renderer.get(), &rendererInfo) == 0 ? rendererInfo.name : "unknown",
                      outputWidth, outputHeight);
        report->line("VIDEO", text);
        const char* audioDriver = SDL_GetCurrentAudioDriver();
        std::snprintf(text, sizeof text, "driver=%s %s counter_hz=%llu", audioDriver ? audioDriver : "none",
                      audioOutput.status(), static_cast<unsigned long long>(SDL_GetPerformanceFrequency()));
        report->line("AUDIO", text);
        std::snprintf(text, sizeof text, "controller=%s mapped=%s", std::string{inputs.name()}.c_str(),
                      inputs.mapped() ? "yes" : "no");
        report->line("INPUT", text);
        report->line("DATA", dataRootText);
        report->line("LEGEND", "SEC: per second; audio pNN/max in % of the block deadline (1 % bins, "
                               "p50=4% means 4-5 %), over = blocks past the deadline, late = block starts "
                               "more than 1.5 periods apart; draw = main-thread frame cost");
    }
    auto probe = latencyProbe ? std::make_unique<LatencyProbe>(audioOutput, report) : nullptr;
    SDL_Event event{};
    while (true) {
        // A held Start needs a wake-up to fire the panic before it is released; a
        // pending pattern needs retries, and playback redraws the playhead.
        // The meter pages poll at ~60 Hz so the bars move without input events.
        const bool meterPage = meterView != nullptr && (page == WorkspacePage::Mix || page == WorkspacePage::Fx ||
                                                        page == WorkspacePage::Record);
        const bool waitingForWork = library.busy() || browser.pendingAudio || startHold.down() || patternDirty ||
                                    playRequested || awaitingSwitch || audioOutput.playing() || audioOutput.chainBusy() ||
                                    meterPage || captureActive || recordingPending;
        const bool probeWaiting = probe && probe->waiting();
        const int received = probeWaiting ? SDL_WaitEventTimeout(&event, 1)
                           : waitingForWork ? SDL_WaitEventTimeout(&event, 16)
                           : performDevelopment ? SDL_WaitEventTimeout(&event, monitor ? 250 : 5'000) // autosave (RC-01), report (CON-06)
                                                : SDL_WaitEvent(&event);
        const auto inputCounter = probe && received == 1 && page == WorkspacePage::Perform
            ? SDL_GetPerformanceCounter() : 0;
        if (probe) {
            probe->collect();
        }
        if (received != 1 && !waitingForWork && !probeWaiting && !performDevelopment) {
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
                } else if (outcome.command == SeqCommand::Recall) {
                    // RECALL (ADR-036): the last pass played against this pattern, quantized.
                    auto& target = patterns[seqCursor.pattern];
                    bool full = false;
                    const auto rate = static_cast<std::uint32_t>(audioOutput.available() ? audioOutput.sampleRate() : 48'000);
                    const auto added = hitHistory.recall(editedPatternIdentity(), patternPassFrames(target, rate), target,
                                                         seqCursor.quantize, &full);
                    std::array<char, 48> message{};
                    if (added != 0) {
                        std::snprintf(message.data(), message.size(), "RECALLED %zu HITS TO PTN%02zu%s", added,
                                      seqCursor.pattern + 1, full ? " / PATTERN FULL" : "");
                        patternDirty = true;
                    } else {
                        std::snprintf(message.data(), message.size(), "%s",
                                      full ? "PATTERN FULL" : "NOTHING TO RECALL / PLAY PADS WITH PLAY ON");
                    }
                    browser.status = message.data();
                } else if (outcome.command == SeqCommand::Preview && audioOutput.triggerPad(outcome.pad) == 0) {
                    browser.status = audioOutput.available() ? "AUDIO QUEUE FULL / PAD SKIPPED" : "AUDIO UNAVAILABLE";
                }
            } else if (page == WorkspacePage::Record && key && event.key.keysym.scancode == SDL_SCANCODE_L &&
                       (event.key.keysym.mod & KMOD_SHIFT) == 0) {
                if (captureActive) {
                    audioOutput.stopCapture();
                } else if (recordingPending || library.busy()) {
                    browser.status = "STILL SAVING THE LAST RECORDING";
                } else if (audioOutput.startCapture()) {
                    captured.clear();
                    captured.reserve(static_cast<std::size_t>(recordSeconds * audioOutput.sampleRate()) * 2);
                    captureActive = true;
                    browser.status = "RECORDING MASTER OUT";
                } else {
                    browser.status = "CAPTURE UNAVAILABLE";
                }
                redraw = true;
            } else if (page == WorkspacePage::Record && key && (event.key.keysym.mod & KMOD_SHIFT) == 0 &&
                       event.key.keysym.scancode == SDL_SCANCODE_I) {
                startSkipBack();
                redraw = true;
            } else if (page == WorkspacePage::Record && key && (event.key.keysym.mod & KMOD_SHIFT) == 0 &&
                       event.key.keysym.scancode == SDL_SCANCODE_J) {
                // Flatten (ADR-038) the selected pad on the library worker.
                const auto pad = padInput.selectedPad();
                if (library.busy() || browser.pendingAudio || recordingPending || skipBackSaving) {
                    browser.status = "STILL SAVING / TRY AGAIN";
                } else if (!audioOutput.available()) {
                    browser.status = "AUDIO UNAVAILABLE";
                } else if (!audioOutput.kit()[pad]) {
                    browser.status = std::string{"NO WAV ON PAD "} + padId(pad).data();
                } else {
                    library.flattenPad(pad, audioOutput.sampleRate(), audioOutput.kit());
                    browser.status = std::string{"FLATTENING "} + padId(pad).data();
                }
                redraw = true;
            } else if (page == WorkspacePage::Groove && key && (event.key.keysym.mod & KMOD_SHIFT) == 0 &&
                       (event.key.keysym.scancode == SDL_SCANCODE_UP || event.key.keysym.scancode == SDL_SCANCODE_DOWN ||
                        event.key.keysym.scancode == SDL_SCANCODE_L)) {
                if (event.key.keysym.scancode == SDL_SCANCODE_L) {
                    // Apply the template's swing to the pattern edited in SEQ.
                    patterns[seqCursor.pattern].swing = grooveTemplates[grooveRow].swing;
                    patternDirty = true;
                    std::array<char, 40> message{};
                    std::snprintf(message.data(), message.size(), "SWING %d%% ON PTN%02zu",
                                  grooveTemplates[grooveRow].swing, seqCursor.pattern + 1);
                    browser.status = message.data();
                } else {
                    grooveRow = (grooveRow + (event.key.keysym.scancode == SDL_SCANCODE_UP ? grooveTemplates.size() - 1 : 1)) %
                                grooveTemplates.size();
                }
                redraw = true;
            } else if (page == WorkspacePage::Presets) {
                const auto outcome = handlePresetsEvent(presetCursor, event);
                const bool builtIn = presetCursor.row < builtInPresets().size();
                const auto slot = presetCursor.row - builtInPresets().size();
                if (outcome == PresetCommand::Load) {
                    const auto chosen = builtIn ? std::optional{builtInPresets()[presetCursor.row].settings}
                                                : userPresets[slot];
                    if (!chosen) {
                        browser.status = "EMPTY SLOT";
                    } else {
                        masterFx = *chosen;
                        browser.status = audioOutput.setMasterFx(masterFx) ? "PRESET LOADED" : "FX REJECTED";
                    }
                } else if (outcome == PresetCommand::Save) {
                    if (builtIn) {
                        browser.status = "BUILT-IN PRESETS ARE READ ONLY";
                    } else {
                        browser.status = saveUserPreset(dataFolders.root, slot, masterFx) ? "PRESET SAVED"
                                                                                          : "PRESET NOT SAVED";
                        reloadUserPresets();
                    }
                }
                redraw = redraw || outcome != PresetCommand::None;
            } else if (page == WorkspacePage::Settings) {
                const auto outcome = handleSettingsEvent(settingsCursor, appSettings, event);
                if (outcome == SettingsCommand::Theme) {
                    currentPalette = &paletteFor(appSettings.theme);
                    SDL_SetWindowTitle(window.get(), windowTitle().c_str());
                } else if (outcome == SettingsCommand::RecordingOffset) {
                    static_cast<void>(audioOutput.setRecordingCompensation(
                        static_cast<std::uint32_t>(appSettings.recordingOffsetMs)));
                }
                if (outcome == SettingsCommand::Theme || outcome == SettingsCommand::RecordingOffset) {
                    browser.status = dataFolders.root.empty() || saveSettings(dataFolders.root, appSettings)
                        ? "SETTINGS SAVED" : "SETTINGS NOT SAVED";
                }
                redraw = redraw || outcome != SettingsCommand::None;
            } else if (page == WorkspacePage::Mix) {
                const auto outcome = handleMixEvent(mixCursor, mixer, event);
                if (outcome == MixCommand::Changed) {
                    browser.status = audioOutput.setMixer(mixer) ? "" : "MIX REJECTED";
                }
                redraw = redraw || outcome != MixCommand::None;
            } else if (page == WorkspacePage::Fx && (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP) &&
                       event.key.keysym.scancode == SDL_SCANCODE_I && (event.key.keysym.mod & KMOD_SHIFT) == 0) {
                // X [I] holds the DJFX momentary effect (FX-05, INPUT_UI "X momentáneo").
                if (event.key.repeat == 0) {
                    const bool held = event.type == SDL_KEYDOWN;
                    audioOutput.setDjfxHeld(held);
                    browser.status = held ? (masterFx.djfx == 0 ? "CHOOSE A DJFX MODE" : "DJFX ON") : "";
                    redraw = true;
                }
            } else if (page == WorkspacePage::Fx) {
                const auto outcome = handleFxEvent(fxCursor, masterFx, event);
                if (outcome == FxCommand::Changed) {
                    browser.status = audioOutput.setMasterFx(masterFx) ? "" : "FX REJECTED";
                }
                redraw = redraw || outcome != FxCommand::None;
            } else if (page == WorkspacePage::Perform && key && (event.key.keysym.mod & KMOD_SHIFT) != 0 &&
                       (event.key.keysym.scancode == SDL_SCANCODE_UP ||
                        event.key.keysym.scancode == SDL_SCANCODE_DOWN)) {
                // Select+Up: skip-back to the selected pad (ADR-036). Select+Down: ROLL
                // OFF, 1/8, 1/16, 1/32 (ADR-037). Banks stay on Select+Left/Right.
                if (event.key.keysym.scancode == SDL_SCANCODE_UP) {
                    startSkipBack();
                } else {
                    const auto roll = nextRoll(audioOutput.roll());
                    audioOutput.setRoll(roll);
                    browser.status = roll == RollDivision::Off
                        ? std::string{"ROLL OFF"}
                        : std::string{"ROLL "} + rollNames[static_cast<std::size_t>(roll)].data() + " / HOLD A PAD";
                }
                redraw = true;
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
            // Retroactive history (ADR-036): only hits of this project generation.
            for (HistoryHit item; audioOutput.popHistory(item);) {
                if (item.patternIdentity / maxPatterns == patternGeneration) {
                    hitHistory.add(item);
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
            if (received == 1 && event.type == SDL_KEYDOWN && event.key.repeat == 0 &&
                event.key.keysym.scancode == SDL_SCANCODE_F12) {
                screenshotRequested = true;
                redraw = true;
            }
            // Recovery (RC-01): every 30 s, if the session changed since the last autosave,
            // save it to the next recovery slot on the library worker.
            if (SDL_GetTicks() - lastAutosave >= 30'000U) {
                lastAutosave = SDL_GetTicks();
                std::string fingerprint = storage::formatFx(masterFx) + storage::formatMixer(mixer) +
                                          storage::formatSong(song.chain);
                for (const auto& pattern : patterns) {
                    fingerprint += storage::formatPattern(pattern);
                }
                bool anyPad = false;
                for (const auto& pad : audioOutput.kit()) {
                    anyPad = anyPad || static_cast<bool>(pad);
                    std::array<char, 96> item{};
                    std::snprintf(item.data(), item.size(), "%p %u %u %d %d%d%d %u %u %u|",
                                  static_cast<const void*>(pad.asset.get()), pad.region.start, pad.region.end, pad.pitch,
                                  pad.reverse, pad.loop, pad.gate, pad.choke, static_cast<unsigned>(pad.profile),
                                  static_cast<unsigned>(pad.color));
                    fingerprint += item.data();
                }
                if (anyPad && fingerprint != autosaveFingerprint && !dataFolders.root.empty() && !library.busy() &&
                    !browser.pendingAudio) {
                    library.autosave(autosaveSlot, audioOutput.kit(), patterns, song.chain, masterFx, mixer);
                    autosaveFingerprint = std::move(fingerprint);
                    autosaveSlot = (autosaveSlot + 1) % DesktopLibrary::autosaveSlots;
                }
            }
            // Resample: drain the capture ring, stop at the limit, then hand it to the library.
            if (captureActive) {
                const auto limit = static_cast<std::size_t>(recordSeconds * audioOutput.sampleRate()) * 2;
                std::array<float, 4096> chunk{};
                for (std::size_t n; (n = audioOutput.popCapture(chunk)) != 0;) {
                    captured.insert(captured.end(), chunk.begin(),
                                    chunk.begin() + static_cast<std::ptrdiff_t>(std::min(n, limit - captured.size())));
                    if (captured.size() >= limit) {
                        audioOutput.stopCapture();
                        break;
                    }
                }
                if (!audioOutput.capturing()) {
                    captureActive = false;
                    recordingPending = !captured.empty();
                    browser.status = audioOutput.captureOverflowed() ? "CAPTURE OVERFLOW / SAVING WHAT WAS CAPTURED"
                                   : captured.empty() ? "NOTHING RECORDED" : "SAVING RECORDING";
                }
                redraw = redraw || page == WorkspacePage::Record;
            }
            if (recordingPending && !library.busy() && !browser.pendingAudio) {
                recordingPending = false;
                library.saveRecording(std::move(captured), audioOutput.sampleRate(), padInput.selectedPad(),
                                      audioOutput.kit());
                captured.clear();
            }
            // Skip-back: copy once audio has paused its ring, then save like a recording.
            if (skipBackWaiting) {
                if (audioOutput.takeSkipBack(skipBackTake)) {
                    skipBackWaiting = false;
                    skipBackSaving = !skipBackTake.empty();
                    browser.status = skipBackTake.empty() ? "NOTHING PLAYED IN THE LAST 30 S" : "SAVING SKIP-BACK";
                    redraw = true;
                } else if (!audioOutput.skipBackPending()) {
                    skipBackWaiting = false;
                }
            }
            if (skipBackSaving && !library.busy() && !browser.pendingAudio) {
                skipBackSaving = false;
                library.saveRecording(std::move(skipBackTake), audioOutput.sampleRate(), skipBackPad,
                                      audioOutput.kit(), "SKIP");
                skipBackTake.clear();
            }
            // Meter: drain every block audio produced; redraw when the shown values change.
            for (MeterBlock block; audioOutput.popMeterBlock(block);) {
                levelMeter.add(block);
            }
            if (meterPage) {
                int padActivity = 0;
                for (std::size_t pad = 0; pad < performPadCount; ++pad) {
                    padActivity += static_cast<int>(levelMeter.padPeak(pad) * 100.0F);
                }
                const auto bars = std::to_string(padActivity) + ' ' +
                                  std::to_string(static_cast<int>(levelMeter.peak(0) * 200.0F)) + ' ' +
                                  std::to_string(static_cast<int>(levelMeter.peak(1) * 200.0F)) + ' ' +
                                  std::to_string(static_cast<int>(levelMeter.peakHold() * 200.0F)) + ' ' +
                                  meterText(&levelMeter);
                if (bars != drawnMeter) {
                    drawnMeter = bars;
                    redraw = true;
                }
            }
            // SYSTEM monitor: once per second while the page is shown.
            if (page == WorkspacePage::System && SDL_GetTicks() - systemMonitor.at >= 1000U) {
                systemMonitor.at = SDL_GetTicks();
                updateSystemMonitor(systemMonitor, audioOutput.callbackLoad(), audio::kitBytes(audioOutput.kit()),
                                    audioOutput.skipBackBytes());
                redraw = true;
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
            const auto frameStart = monitor ? SDL_GetPerformanceCounter() : 0;
            if (!drawFrame()) {
                return reportError();
            }
            if (screenshotRequested) {
                screenshotRequested = false;
                browser.status = saveScreenshot() ? "SCREENSHOT SAVED" : "SCREENSHOT FAILED";
            }
            SDL_RenderPresent(renderer.get());
            if (monitor) {
                monitor->frame(1000.0 * static_cast<double>(SDL_GetPerformanceCounter() - frameStart) /
                               static_cast<double>(SDL_GetPerformanceFrequency()));
            }
        }
        if (monitor) {
            monitor->page(workspaceTitles[static_cast<std::size_t>(page)]);
            monitor->status(browser.status);
            monitor->tick(SDL_GetTicks(), [&] { return audioOutput.callbackLoad(); });
        }
    }
    return reportError();
}
}
