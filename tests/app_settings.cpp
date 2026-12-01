#include "ui/app_settings.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>

namespace {
using namespace pocket_lofi::ui;
namespace fs = std::filesystem;

#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition); \
            return false;                                                                \
        }                                                                                \
    } while (false)

SDL_Event key(SDL_Scancode code, Uint8 repeat = 0, bool shift = false) {
    SDL_Event event{};
    event.type = SDL_KEYDOWN;
    event.key.keysym.scancode = code;
    event.key.keysym.mod = shift ? KMOD_SHIFT : KMOD_NONE;
    event.key.repeat = repeat;
    return event;
}

bool textFormat() {
    const AppSettings settings{"vaporwave", 12};
    CHECK(formatSettings(settings) == "pocket-lofi-settings 1\ntheme vaporwave\nrec-offset 12\n");
    CHECK(parseSettings(formatSettings(settings)) == settings);
    CHECK(parseSettings(formatSettings(AppSettings{})) == AppSettings{});
    for (const char* bad : {"pocket-lofi-settings 2\ntheme amber\nrec-offset 0\n",
                            "pocket-lofi-settings 1\ntheme nope\nrec-offset 0\n",
                            "pocket-lofi-settings 1\ntheme amber\nrec-offset 51\n",
                            "pocket-lofi-settings 1\ntheme amber\nrec-offset 05\n",
                            "pocket-lofi-settings 1\ntheme amber\nrec-offset -1\n",
                            "pocket-lofi-settings 1\ntheme amber\nrec-offset 5",
                            "pocket-lofi-settings 1\nrec-offset 5\ntheme amber\n",
                            "pocket-lofi-settings 1\ntheme amber\nrec-offset 5\nextra 1\n",
                            "pocket-lofi-settings 1\ntheme  amber\nrec-offset 5\n"}) {
        CHECK(!parseSettings(bad));
    }
    return true;
}

bool files() {
    const fs::path root{"app-settings-test-work"};
    std::error_code ignored;
    fs::remove_all(root, ignored);
    fs::create_directory(root);
    struct Cleanup {
        fs::path path;
        ~Cleanup() {
            std::error_code error;
            fs::remove_all(path, error);
        }
    } cleanup{root};
    CHECK(loadSettings(root) == AppSettings{}); // missing file: defaults
    const AppSettings saved{"game-boy", 23};
    CHECK(saveSettings(root, saved) && loadSettings(root) == saved);
    CHECK(!fs::exists(root / "config" / ".settings.tmp"));
    std::ofstream{root / "config" / "settings", std::ios::trunc} << "garbage";
    CHECK(loadSettings(root) == AppSettings{}); // invalid file: defaults, app keeps working
    fs::remove(root / "config" / "settings");
    std::error_code link;
    std::ofstream{root / "elsewhere"} << formatSettings(saved);
    fs::create_symlink(fs::absolute(root / "elsewhere"), root / "config" / "settings", link);
    CHECK(link || loadSettings(root) == AppSettings{}); // symlinks are not followed
    return true;
}

bool page() {
    SettingsCursor cursor;
    AppSettings settings;
    const auto themes = static_cast<int>(std::size(palettes));
    // THEME: left/right cycle through every palette and wrap; a held key does not repeat.
    std::string first = settings.theme;
    for (int i = 0; i < themes; ++i) {
        CHECK(handleSettingsEvent(cursor, settings, key(SDL_SCANCODE_RIGHT)) == SettingsCommand::Theme);
        CHECK(knownTheme(settings.theme));
    }
    CHECK(settings.theme == first);
    CHECK(handleSettingsEvent(cursor, settings, key(SDL_SCANCODE_LEFT)) == SettingsCommand::Theme &&
          settings.theme != first);
    CHECK(handleSettingsEvent(cursor, settings, key(SDL_SCANCODE_RIGHT, 1)) == SettingsCommand::None);
    CHECK(handleSettingsEvent(cursor, settings, key(SDL_SCANCODE_2)) == SettingsCommand::None); // only for REC
    // REC OFFSET: +-1 and +-10, clamped to 0..50.
    CHECK(handleSettingsEvent(cursor, settings, key(SDL_SCANCODE_DOWN)) == SettingsCommand::Redraw &&
          cursor.row == SettingsRow::RecordingOffset);
    CHECK(handleSettingsEvent(cursor, settings, key(SDL_SCANCODE_LEFT)) == SettingsCommand::Redraw &&
          settings.recordingOffsetMs == 0);
    CHECK(handleSettingsEvent(cursor, settings, key(SDL_SCANCODE_4)) == SettingsCommand::RecordingOffset &&
          settings.recordingOffsetMs == 10);
    CHECK(handleSettingsEvent(cursor, settings, key(SDL_SCANCODE_RIGHT, 1)) == SettingsCommand::RecordingOffset &&
          settings.recordingOffsetMs == 11);
    for (int i = 0; i < 10; ++i) {
        static_cast<void>(handleSettingsEvent(cursor, settings, key(SDL_SCANCODE_4)));
    }
    CHECK(settings.recordingOffsetMs == maxRecordingOffsetMs);
    CHECK(handleSettingsEvent(cursor, settings, key(SDL_SCANCODE_RIGHT, 0, true)) == SettingsCommand::None);
    CHECK(handleSettingsEvent(cursor, settings, key(SDL_SCANCODE_J)) == SettingsCommand::None);
    return true;
}
}

int main() {
    return textFormat() && files() && page() ? 0 : 1;
}
