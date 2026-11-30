#pragma once

#include "workspace_navigation.hpp"

#include <string>
#include <string_view>

namespace pocket_lofi::ui {
inline constexpr std::string_view virtualKeys = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-./+?_&!@#%=";
inline constexpr int keyColumns = 8;
inline constexpr int keyRows = 6;
inline constexpr int keyLeft = 8;
inline constexpr int keyTop = 74;
inline constexpr int keyPitchX = 38;
inline constexpr int keyPitchY = 20;
inline constexpr int keyWidth = 34;
inline constexpr int keyHeight = 16;
static_assert(virtualKeys.size() == keyColumns * keyRows);

class VirtualKeyboard final {
public:
    void begin() {
        draft_ = confirmed_;
        selected_ = 0;
    }

    [[nodiscard]] std::string_view draft() const noexcept { return draft_; }
    [[nodiscard]] std::string_view confirmed() const noexcept { return confirmed_; }
    [[nodiscard]] int selected() const noexcept { return selected_; }
    void confirm() { confirmed_ = draft_; }

    bool handle(const SDL_Event& event) {
        if (event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
            const int x = event.button.x - keyLeft;
            const int y = event.button.y - keyTop;
            if (x >= 0 && y >= 0 && x < keyColumns * keyPitchX && y < keyRows * keyPitchY &&
                x % keyPitchX < keyWidth && y % keyPitchY < keyHeight) {
                selected_ = y / keyPitchY * keyColumns + x / keyPitchX;
                append(virtualKeys[static_cast<std::size_t>(selected_)]);
                return true;
            }
        }
        if (event.type != SDL_KEYDOWN || event.key.repeat != 0) {
            return false;
        }
        switch (event.key.keysym.scancode) {
            case SDL_SCANCODE_LEFT:
                if (selected_ % keyColumns != 0) --selected_;
                break;
            case SDL_SCANCODE_RIGHT:
                if (selected_ % keyColumns != keyColumns - 1) ++selected_;
                break;
            case SDL_SCANCODE_UP:
                if (selected_ >= keyColumns) selected_ -= keyColumns;
                break;
            case SDL_SCANCODE_DOWN:
                if (selected_ < (keyRows - 1) * keyColumns) selected_ += keyColumns;
                break;
            case SDL_SCANCODE_L:
                append(virtualKeys[static_cast<std::size_t>(selected_)]);
                break;
            case SDL_SCANCODE_I:
            case SDL_SCANCODE_BACKSPACE:
                if (!draft_.empty()) draft_.pop_back();
                break;
            case SDL_SCANCODE_J:
            case SDL_SCANCODE_SPACE:
                append(' ');
                break;
            default:
                return false;
        }
        return true;
    }

private:
    void append(char ch) {
        if (draft_.size() < 32) {
            draft_.push_back(ch);
        }
    }

    std::string draft_;
    std::string confirmed_;
    int selected_ = 0;
};
}
