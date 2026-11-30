#pragma once

#include "core/sequencer.hpp"

#include <SDL.h>

namespace pocket_lofi::ui {

struct SongEditor {
    PatternChain chain;
    std::size_t selected = 0;
    bool confirmingDelete = false;
};

enum class SongInput { None, Redraw, Back, Full };

[[nodiscard]] inline SongInput handleSongEvent(SongEditor& song, const SDL_Event& event) noexcept {
    if (event.type != SDL_KEYDOWN || (event.key.keysym.mod & KMOD_SHIFT) != 0) {
        return SongInput::None;
    }
    const auto key = event.key.keysym.scancode;
    const bool repeated = event.key.repeat != 0;
    if (!repeated && key == SDL_SCANCODE_K) {
        if (song.confirmingDelete) {
            song.confirmingDelete = false;
            return SongInput::Redraw;
        }
        return SongInput::Back;
    }
    auto& chain = song.chain;
    if (song.confirmingDelete) {
        if (!repeated && key == SDL_SCANCODE_L) {
            for (std::size_t i = song.selected + 1; i < chain.count; ++i) {
                chain.slots[i - 1] = chain.slots[i];
            }
            --chain.count;
            if (song.selected > 0 && song.selected == chain.count) {
                --song.selected;
            }
            song.confirmingDelete = false;
            return SongInput::Redraw;
        }
        return SongInput::None;
    }
    if (!repeated && key == SDL_SCANCODE_L) {
        if (chain.count == chain.slots.size()) {
            return SongInput::Full;
        }
        const auto insert = chain.count == 0 ? 0 : song.selected + 1;
        const auto slot = chain.count == 0 ? std::uint8_t{0} : chain.slots[song.selected];
        for (std::size_t i = chain.count; i > insert; --i) {
            chain.slots[i] = chain.slots[i - 1];
        }
        chain.slots[insert] = slot;
        ++chain.count;
        song.selected = insert;
        return SongInput::Redraw;
    }
    if (chain.count == 0) {
        return SongInput::None;
    }
    auto& slot = chain.slots[song.selected];
    switch (key) {
        case SDL_SCANCODE_UP:
            if (song.selected > 0) --song.selected;
            break;
        case SDL_SCANCODE_DOWN:
            if (song.selected + 1 < chain.count) ++song.selected;
            break;
        case SDL_SCANCODE_LEFT:
            if (slot > 0) --slot;
            break;
        case SDL_SCANCODE_RIGHT:
            if (slot + 1U < maxPatterns) ++slot;
            break;
        case SDL_SCANCODE_I:
            if (repeated) return SongInput::None;
            song.confirmingDelete = true;
            break;
        default: return SongInput::None;
    }
    return SongInput::Redraw;
}

} // namespace pocket_lofi::ui
