#include "ui/fx_presets.hpp"

#include <cstdio>
#include <set>

namespace {
using namespace pocket_lofi;
using namespace pocket_lofi::ui;
namespace fs = std::filesystem;

#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition); \
            return false;                                                                \
        }                                                                                \
    } while (false)

SDL_Event key(SDL_Scancode code, Uint8 repeat = 0) {
    SDL_Event event{};
    event.type = SDL_KEYDOWN;
    event.key.keysym.scancode = code;
    event.key.repeat = repeat;
    return event;
}

bool builtIns() {
    std::set<std::string_view> names;
    std::set<std::uint64_t> words;
    for (const auto& preset : builtInPresets()) {
        CHECK(preset.settings.valid() && !preset.name.empty());
        names.insert(preset.name);
        words.insert(preset.settings.pack().first ^ (preset.settings.pack().second * 31));
    }
    CHECK(names.size() == 5 && words.size() == 5); // all different
    CHECK(builtInPresets()[1].name == "CLEAN PRESSING" && builtInPresets()[1].settings == MasterFxSettings{});
    CHECK(builtInPresets()[4].settings.delaySync == 8); // JAZZ ECHO uses a synced 1/8 dotted delay
    return true;
}

bool userSlots() {
    const fs::path root{"fx-presets-test-work"};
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
    for (std::size_t slot = 0; slot < userPresetSlots; ++slot) {
        CHECK(!loadUserPreset(root, slot));
    }
    auto custom = builtInPresets()[0].settings;
    custom.isoLow = -24;
    custom.djfx = 3;
    CHECK(saveUserPreset(root, 2, custom) && loadUserPreset(root, 2) == custom && !loadUserPreset(root, 1));
    CHECK(!fs::exists(root / "presets" / ".preset.tmp"));
    CHECK(!saveUserPreset(root, userPresetSlots, custom) && !saveUserPreset({}, 0, custom));
    MasterFxSettings invalid;
    invalid.feedback = 99;
    CHECK(!saveUserPreset(root, 0, invalid));
    std::ofstream{userPresetPath(root, 0), std::ios::trunc} << "pocket-lofi-fx 9\n";
    CHECK(!loadUserPreset(root, 0)); // invalid content reads as empty
    std::error_code link;
    fs::create_symlink(fs::absolute(userPresetPath(root, 2)), userPresetPath(root, 3), link);
    CHECK(link || !loadUserPreset(root, 3)); // symlinks are not followed
    return true;
}

bool controls() {
    PresetCursor cursor;
    CHECK(handlePresetsEvent(cursor, key(SDL_SCANCODE_UP)) == PresetCommand::Redraw && cursor.row == presetRows - 1);
    CHECK(handlePresetsEvent(cursor, key(SDL_SCANCODE_DOWN)) == PresetCommand::Redraw && cursor.row == 0);
    CHECK(handlePresetsEvent(cursor, key(SDL_SCANCODE_L)) == PresetCommand::Load);
    CHECK(handlePresetsEvent(cursor, key(SDL_SCANCODE_I)) == PresetCommand::Save);
    CHECK(handlePresetsEvent(cursor, key(SDL_SCANCODE_L, 1)) == PresetCommand::None);
    CHECK(handlePresetsEvent(cursor, key(SDL_SCANCODE_J)) == PresetCommand::None);
    return true;
}
}

int main() {
    SDL_SetMainReady();
    return builtIns() && userSlots() && controls() ? 0 : 1;
}
