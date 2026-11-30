#pragma once

#include <SDL.h>

#include <array>
#include <optional>
#include <string_view>

namespace pocket_lofi::ui {
enum class WorkspacePage { Perform, Chop, Seq, Fx, Mix, File, Projects, Settings,
                           Record, Song, Presets, System, Groove, Midi, Power, SoundProfile, Keyboard, WavPicker };

inline constexpr std::array workspaceTabs{
    WorkspacePage::Perform, WorkspacePage::Chop, WorkspacePage::Seq, WorkspacePage::Fx,
    WorkspacePage::Mix, WorkspacePage::File, WorkspacePage::Projects, WorkspacePage::Settings
};
inline constexpr std::array<std::string_view, 18> workspaceTitles{
    "PERFORM", "CHOP", "SEQ", "FX", "MIX", "FILE", "PROJECTS", "SETTINGS",
    "RECORD", "SONG", "PRESETS", "SYSTEM", "GROOVE", "MIDI", "POWER", "SOUND PROFILE", "KEYBOARD", "SELECT WAV"
};
inline constexpr std::array<std::string_view, 8> workspaceLabels{
    "PERF", "CHOP", "SEQ", "FX", "MIX", "FILE", "PRJ", "SET"
};
inline constexpr int tabWidth = 40;
inline constexpr int tabTop = 225;

struct PageLink {
    WorkspacePage source;
    WorkspacePage destination;
    std::string_view label;
    SDL_Scancode shortcut;
    int x;
};

inline constexpr int linkTop = 196;
inline constexpr int linkWidth = 79;
inline constexpr std::array pageLinks{
    PageLink{WorkspacePage::Chop, WorkspacePage::SoundProfile, "F1 PROFILE", SDL_SCANCODE_F1, 7},
    PageLink{WorkspacePage::Seq, WorkspacePage::Song, "F1 SONG", SDL_SCANCODE_F1, 7},
    PageLink{WorkspacePage::Seq, WorkspacePage::Groove, "F2 GROOVE", SDL_SCANCODE_F2, 90},
    PageLink{WorkspacePage::Fx, WorkspacePage::Presets, "F1 PRESETS", SDL_SCANCODE_F1, 7},
    PageLink{WorkspacePage::File, WorkspacePage::Record, "F1 RECORD", SDL_SCANCODE_F1, 7},
    PageLink{WorkspacePage::Projects, WorkspacePage::Keyboard, "F1 NAME", SDL_SCANCODE_F1, 7},
    PageLink{WorkspacePage::Settings, WorkspacePage::System, "F1 SYSTEM", SDL_SCANCODE_F1, 7},
    PageLink{WorkspacePage::Settings, WorkspacePage::Midi, "F2 MIDI", SDL_SCANCODE_F2, 90},
    PageLink{WorkspacePage::Settings, WorkspacePage::Power, "F3 POWER", SDL_SCANCODE_F3, 173}
};

[[nodiscard]] constexpr WorkspacePage workspaceParent(WorkspacePage page) noexcept {
    if (page == WorkspacePage::WavPicker) {
        return WorkspacePage::Perform;
    }
    for (const auto& link : pageLinks) {
        if (link.destination == page) {
            return link.source;
        }
    }
    return page;
}

[[nodiscard]] constexpr bool isWavBrowser(WorkspacePage page) noexcept {
    return page == WorkspacePage::File || page == WorkspacePage::WavPicker;
}

[[nodiscard]] inline std::optional<WorkspacePage> workspaceDestination(
    const SDL_Event& event, WorkspacePage current) noexcept {
    if (current == WorkspacePage::WavPicker) {
        const bool escape = event.type == SDL_KEYDOWN && event.key.repeat == 0 &&
                            event.key.keysym.scancode == SDL_SCANCODE_ESCAPE;
        const bool cancel = event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT &&
                            event.button.y >= tabTop && event.button.y < 240 &&
                            event.button.x >= 0 && event.button.x < 96;
        return escape || cancel ? std::optional{WorkspacePage::Perform} : std::nullopt;
    }
    if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT &&
        event.button.y >= tabTop && event.button.y < 240 &&
        event.button.x >= 0 && event.button.x < tabWidth * static_cast<int>(workspaceTabs.size())) {
        return workspaceTabs[static_cast<std::size_t>(event.button.x / tabWidth)];
    }
    for (const auto& link : pageLinks) {
        if (link.source != current) {
            continue;
        }
        const bool clicked = event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT &&
            event.button.y >= linkTop && event.button.y < linkTop + 12 &&
            event.button.x >= link.x && event.button.x < link.x + linkWidth;
        const bool shortcut = event.type == SDL_KEYDOWN && event.key.repeat == 0 &&
            event.key.keysym.scancode == link.shortcut;
        if (clicked || shortcut) {
            return link.destination;
        }
    }
    if (event.type != SDL_KEYDOWN || event.key.repeat != 0) {
        return std::nullopt;
    }
    const bool shift = (event.key.keysym.mod & KMOD_SHIFT) != 0;
    if (event.key.keysym.scancode == SDL_SCANCODE_TAB) {
        const auto count = workspaceTabs.size();
        const auto index = static_cast<std::size_t>(workspaceParent(current));
        return workspaceTabs[(index + (shift ? count - 1 : 1)) % count];
    }
    if (event.key.keysym.scancode == SDL_SCANCODE_ESCAPE && current != WorkspacePage::Perform) {
        const auto parent = workspaceParent(current);
        return parent == current ? WorkspacePage::Perform : parent;
    }
    if (shift) {
        constexpr std::array chords{SDL_SCANCODE_J, SDL_SCANCODE_I, SDL_SCANCODE_K, SDL_SCANCODE_L,
                                    SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3, SDL_SCANCODE_4};
        for (std::size_t i = 0; i < chords.size(); ++i) {
            if (event.key.keysym.scancode == chords[i]) {
                // FILE stays the global destination. From Perform the same chord
                // opens its single-purpose WAV picker for the selected pad.
                if (current == WorkspacePage::Perform && workspaceTabs[i] == WorkspacePage::File) {
                    return WorkspacePage::WavPicker;
                }
                return workspaceTabs[i];
            }
        }
    }
    return std::nullopt;
}
}
