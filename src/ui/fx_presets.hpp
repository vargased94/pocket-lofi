#pragma once

#include "core/master_fx.hpp"
#include "storage/perform_kit.hpp"

#include <SDL.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

// FX presets (FX-06): five built-in sets (Design Kit names, original values) and four
// user slots in DATA/presets/user-N.fx, written in the kit `fx` format.
namespace pocket_lofi::ui {

struct BuiltInPreset {
    std::string_view name;
    MasterFxSettings settings;
};

[[nodiscard]] inline MasterFxSettings presetSettings(std::initializer_list<std::pair<MasterFxParam, int>> values) {
    MasterFxSettings settings;
    for (const auto& [param, value] : values) {
        static_cast<void>(settings.set(param, value));
    }
    return settings;
}

[[nodiscard]] inline const std::array<BuiltInPreset, 5>& builtInPresets() {
    using P = MasterFxParam;
    static const std::array<BuiltInPreset, 5> presets{{
        {"DUSTY SOUL", presetSettings({{P::Vinyl, 40}, {P::Crackle, 25}, {P::Tape, 20}, {P::Wow, 15},
                                       {P::Reverb, 15}, {P::ReverbSize, 45}, {P::Cutoff, 90}})},
        {"CLEAN PRESSING", MasterFxSettings{}},
        {"BEDROOM TAPE", presetSettings({{P::Tape, 45}, {P::Hiss, 20}, {P::Wow, 30}, {P::Cutoff, 80},
                                         {P::Reverb, 10}})},
        {"BOOM BAP PUNCH", presetSettings({{P::Vinyl, 25}, {P::CrushBits, 12}, {P::IsoLow, 3}, {P::IsoHigh, -3},
                                           {P::GainDb, 3}})},
        {"JAZZ ECHO", presetSettings({{P::Delay, 30}, {P::DelaySync, 8}, {P::Feedback, 40}, {P::Reverb, 25},
                                      {P::ReverbSize, 60}, {P::Vinyl, 20}})},
    }};
    return presets;
}

inline constexpr std::size_t userPresetSlots = 4;
inline constexpr std::size_t presetRows = 5 + userPresetSlots;

[[nodiscard]] inline std::filesystem::path userPresetPath(const std::filesystem::path& root, std::size_t slot) {
    return root / "presets" / ("user-" + std::to_string(slot + 1) + ".fx");
}

// Missing, invalid or symlinked files read as an empty slot.
[[nodiscard]] inline std::optional<MasterFxSettings> loadUserPreset(const std::filesystem::path& root,
                                                                   std::size_t slot) {
    std::error_code error;
    const auto file = userPresetPath(root, slot);
    if (root.empty() || slot >= userPresetSlots ||
        !std::filesystem::is_regular_file(std::filesystem::symlink_status(file, error))) {
        return std::nullopt;
    }
    std::ifstream input{file, std::ios::binary};
    std::string text(1024, '\0');
    input.read(text.data(), static_cast<std::streamsize>(text.size()));
    text.resize(static_cast<std::size_t>(input.gcount()));
    MasterFxSettings settings;
    std::string message;
    return storage::parseFx(text, settings, message) ? std::optional{settings} : std::nullopt;
}

[[nodiscard]] inline bool saveUserPreset(const std::filesystem::path& root, std::size_t slot,
                                         const MasterFxSettings& settings) {
    if (root.empty() || slot >= userPresetSlots || !settings.valid()) {
        return false;
    }
    std::error_code error;
    const auto folder = root / "presets";
    std::filesystem::create_directory(folder, error);
    const auto temporary = folder / ".preset.tmp";
    {
        std::ofstream output{temporary, std::ios::binary | std::ios::trunc};
        output << storage::formatFx(settings);
        if (!output) {
            return false;
        }
    }
    std::filesystem::rename(temporary, userPresetPath(root, slot), error);
    return !error;
}

struct PresetCursor {
    std::size_t row = 0; // 0..4 built-in, 5..8 user slots
};
enum class PresetCommand : std::uint8_t { None, Redraw, Load, Save };

//   D-pad up/down  select        A [L]  load the preset        X [I]  save the FX into a user slot
[[nodiscard]] inline PresetCommand handlePresetsEvent(PresetCursor& cursor, const SDL_Event& event) noexcept {
    if (event.type != SDL_KEYDOWN || (event.key.keysym.mod & KMOD_SHIFT) != 0) {
        return PresetCommand::None;
    }
    switch (event.key.keysym.scancode) {
    case SDL_SCANCODE_UP:
        cursor.row = cursor.row == 0 ? presetRows - 1 : cursor.row - 1;
        return PresetCommand::Redraw;
    case SDL_SCANCODE_DOWN:
        cursor.row = cursor.row + 1 == presetRows ? 0 : cursor.row + 1;
        return PresetCommand::Redraw;
    case SDL_SCANCODE_L: return event.key.repeat == 0 ? PresetCommand::Load : PresetCommand::None;
    case SDL_SCANCODE_I: return event.key.repeat == 0 ? PresetCommand::Save : PresetCommand::None;
    default: return PresetCommand::None;
    }
}

} // namespace pocket_lofi::ui
