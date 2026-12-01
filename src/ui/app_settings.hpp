#pragma once

#include "theme_palettes.hpp"

#include <SDL.h>

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

// Persistent app settings (ST-01): theme and recording compensation, in
// DATA/config/settings as validated text written through a temporary file.
namespace pocket_lofi::ui {

inline constexpr int maxRecordingOffsetMs = 50;
inline constexpr std::string_view settingsHeader = "pocket-lofi-settings 1\n";
inline constexpr std::size_t maxSettingsBytes = 256;

struct AppSettings {
    std::string theme = "amber";
    int recordingOffsetMs = 0; // DESK-35: 0 until measured on the device
    friend bool operator==(const AppSettings&, const AppSettings&) = default;
};

[[nodiscard]] inline bool knownTheme(std::string_view id) noexcept {
    return std::any_of(std::begin(palettes), std::end(palettes), [id](const Palette& p) { return p.id == id; });
}

[[nodiscard]] inline std::string formatSettings(const AppSettings& settings) {
    return std::string{settingsHeader} + "theme " + settings.theme + "\nrec-offset " +
           std::to_string(settings.recordingOffsetMs) + "\n";
}

// Exact header, then "theme ID" and "rec-offset N" lines in that order.
[[nodiscard]] inline std::optional<AppSettings> parseSettings(std::string_view text) {
    if (text.size() > maxSettingsBytes || text.substr(0, settingsHeader.size()) != settingsHeader) {
        return std::nullopt;
    }
    text.remove_prefix(settingsHeader.size());
    const auto line = [&text](std::string_view key) -> std::optional<std::string_view> {
        const auto newline = text.find('\n');
        if (newline == std::string_view::npos || text.substr(0, key.size()) != key || newline <= key.size() ||
            text[key.size()] != ' ') {
            return std::nullopt;
        }
        const auto value = text.substr(key.size() + 1, newline - key.size() - 1);
        text.remove_prefix(newline + 1);
        return value;
    };
    const auto theme = line("theme");
    const auto offset = theme ? line("rec-offset") : std::nullopt;
    if (!offset || !text.empty() || !knownTheme(*theme) || offset->empty() || offset->size() > 2 ||
        (offset->size() > 1 && offset->front() == '0')) {
        return std::nullopt;
    }
    int value = -1;
    const auto [end, error] = std::from_chars(offset->data(), offset->data() + offset->size(), value);
    if (error != std::errc{} || end != offset->data() + offset->size() || value < 0 ||
        value > maxRecordingOffsetMs) {
        return std::nullopt;
    }
    return AppSettings{std::string{*theme}, value};
}

// Missing or invalid files give the defaults; the caller keeps working.
[[nodiscard]] inline AppSettings loadSettings(const std::filesystem::path& root) {
    std::error_code error;
    const auto file = root / "config" / "settings";
    if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(file, error))) {
        return {};
    }
    std::ifstream input{file, std::ios::binary};
    std::string text(maxSettingsBytes + 1, '\0');
    input.read(text.data(), static_cast<std::streamsize>(text.size()));
    text.resize(static_cast<std::size_t>(input.gcount()));
    return parseSettings(text).value_or(AppSettings{});
}

[[nodiscard]] inline bool saveSettings(const std::filesystem::path& root, const AppSettings& settings) {
    std::error_code error;
    const auto folder = root / "config";
    std::filesystem::create_directory(folder, error);
    if (error && !std::filesystem::is_directory(folder)) {
        return false;
    }
    const auto temporary = folder / ".settings.tmp";
    {
        std::ofstream output{temporary, std::ios::binary | std::ios::trunc};
        output << formatSettings(settings);
        if (!output) {
            return false;
        }
    }
    std::filesystem::rename(temporary, folder / "settings", error);
    return !error;
}

// SETTINGS page: THEME and REC OFFSET are editable; the other rows are information.
enum class SettingsRow : std::uint8_t { Theme, RecordingOffset, Count };
struct SettingsCursor {
    SettingsRow row = SettingsRow::Theme;
};
enum class SettingsCommand : std::uint8_t { None, Redraw, Theme, RecordingOffset };

//   D-pad up/down   select THEME or REC OFFSET     left/right  previous / next value
//   L2/R2 [2/4]     REC OFFSET -/+ 10 ms
[[nodiscard]] inline SettingsCommand handleSettingsEvent(SettingsCursor& cursor, AppSettings& settings,
                                                         const SDL_Event& event) noexcept {
    if (event.type != SDL_KEYDOWN || (event.key.keysym.mod & KMOD_SHIFT) != 0) {
        return SettingsCommand::None;
    }
    const auto code = event.key.keysym.scancode;
    if (code == SDL_SCANCODE_UP || code == SDL_SCANCODE_DOWN) {
        cursor.row = cursor.row == SettingsRow::Theme ? SettingsRow::RecordingOffset : SettingsRow::Theme;
        return SettingsCommand::Redraw;
    }
    int delta = code == SDL_SCANCODE_LEFT ? -1 : code == SDL_SCANCODE_RIGHT ? 1 : 0;
    if (cursor.row == SettingsRow::RecordingOffset && (code == SDL_SCANCODE_2 || code == SDL_SCANCODE_4)) {
        delta = code == SDL_SCANCODE_2 ? -10 : 10;
    }
    if (delta == 0) {
        return SettingsCommand::None;
    }
    if (cursor.row == SettingsRow::Theme) {
        if (event.key.repeat != 0) {
            return SettingsCommand::None;
        }
        const auto count = static_cast<int>(std::size(palettes));
        int index = 0;
        for (int i = 0; i < count; ++i) {
            if (palettes[i].id == settings.theme) {
                index = i;
            }
        }
        settings.theme = std::string{palettes[((index + delta) % count + count) % count].id};
        return SettingsCommand::Theme;
    }
    const int next = std::clamp(settings.recordingOffsetMs + delta, 0, maxRecordingOffsetMs);
    if (next == settings.recordingOffsetMs) {
        return SettingsCommand::Redraw;
    }
    settings.recordingOffsetMs = next;
    return SettingsCommand::RecordingOffset;
}

} // namespace pocket_lofi::ui
