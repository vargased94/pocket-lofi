#pragma once

#include "core/perform_bank.hpp"

#include <SDL.h>

#include <array>
#include <cstddef>
#include <optional>

namespace pocket_lofi::ui {
struct PadKeyEvent {
    std::size_t pad;
    bool pressed;
};

[[nodiscard]] inline std::optional<PadKeyEvent> performPadKeyEvent(const SDL_Event& event) noexcept {
    if (event.type != SDL_KEYDOWN && event.type != SDL_KEYUP) {
        return std::nullopt;
    }
    if (event.type == SDL_KEYDOWN && event.key.repeat != 0) {
        return std::nullopt;
    }

    constexpr std::array keys{
        SDL_SCANCODE_J, SDL_SCANCODE_I, SDL_SCANCODE_K, SDL_SCANCODE_L
    };
    for (std::size_t pad = 0; pad < keys.size(); ++pad) {
        if (event.key.keysym.scancode == keys[pad]) {
            return PadKeyEvent{pad, event.type == SDL_KEYDOWN};
        }
    }
    return std::nullopt;
}

class PerformPadInput final {
public:
    explicit PerformPadInput(Uint32 holdMilliseconds) noexcept : holdMilliseconds_{holdMilliseconds} {
        heldPads_.fill(performPadCount);
    }

    bool handle(const SDL_Event& event, std::optional<std::size_t>& trigger, bool controller = false) noexcept {
        trigger.reset();
        if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
            cancelHeld();
            return true;
        }
        if (const auto pad = performPadKeyEvent(event)) {
            auto& heldPad = heldPads_[pad->pad];
            if (!pad->pressed) {
                const bool wasHeld = heldPad != performPadCount;
                if (wasHeld) {
                    noteRelease(heldPad);
                }
                heldPad = performPadCount;
                return wasHeld;
            }
            if (heldPad != performPadCount) {
                return false;
            }
            for (std::size_t i = 0; i < heldGroupCount_; ++i) {
                heldGroups_[i].used = true;
            }
            heldPad = bank_ * performBankSize + group() * performGroupSize + pad->pad;
            selectedPad_ = heldPad;
            trigger = heldPad;
            return true;
        }

        if (event.type != SDL_KEYUP && (event.type != SDL_KEYDOWN || event.key.repeat != 0)) {
            return false;
        }
        const auto key = event.key.keysym.scancode;
        if (event.type == SDL_KEYDOWN) {
            const bool shift = (event.key.keysym.mod & KMOD_SHIFT) != 0;
            const auto selected = selectedPad();
            switch (key) {
                case SDL_SCANCODE_UP:
                    if (controller && !shift) {
                        if (group() > 0) selectPad(selected - performGroupSize);
                    } else if (bank_ > 0) {
                        --bank_;
                    }
                    return true;
                case SDL_SCANCODE_DOWN:
                    if (controller && !shift) {
                        if (group() + 1 < performGroupCount) selectPad(selected + performGroupSize);
                    } else if (bank_ + 1 < performBankCount) {
                        ++bank_;
                    }
                    return true;
                case SDL_SCANCODE_LEFT:
                    if (shift) {
                        if (bank_ > 0) --bank_;
                    } else if (selected % performGroupSize > 0) {
                        selectedPad_ = selected - 1;
                    }
                    return true;
                case SDL_SCANCODE_RIGHT:
                    if (shift) {
                        if (bank_ + 1 < performBankCount) ++bank_;
                    } else if (selected % performGroupSize + 1 < performGroupSize) {
                        selectedPad_ = selected + 1;
                    }
                    return true;
                default:
                    break;
            }
        }
        if (key < SDL_SCANCODE_1 || key > SDL_SCANCODE_4) {
            return false;
        }
        const auto index = static_cast<std::size_t>(key - SDL_SCANCODE_1);
        std::size_t position = 0;
        while (position < heldGroupCount_ && heldGroups_[position].group != index) {
            ++position;
        }
        if (event.type == SDL_KEYDOWN) {
            if (position != heldGroupCount_) {
                return false;
            }
            for (std::size_t i = 0; i < heldGroupCount_; ++i) {
                heldGroups_[i].used = true;
            }
            heldGroups_[heldGroupCount_] = {index, event.key.timestamp, heldGroupCount_ != 0};
            ++heldGroupCount_;
        } else {
            if (position == heldGroupCount_) {
                return false;
            }
            const auto gesture = heldGroups_[position];
            if (!gesture.used && event.key.timestamp - gesture.pressedAt < holdMilliseconds_) {
                latchedGroup_ = index;
            }
            --heldGroupCount_;
            for (std::size_t i = position; i < heldGroupCount_; ++i) {
                heldGroups_[i] = heldGroups_[i + 1];
            }
        }
        return true;
    }

    // Releases every held pad, as focus loss, navigation or disconnection require.
    void cancelHeld() noexcept {
        for (auto& pad : heldPads_) {
            if (pad != performPadCount) {
                noteRelease(pad);
            }
            pad = performPadCount;
        }
        heldGroupCount_ = 0;
    }

    // Reports each pad released since the last call, with the pad it was pressed
    // on even if the bank or group changed meanwhile.
    template <typename Callback>
    void takeReleases(Callback&& callback) {
        for (std::size_t i = 0; i < releaseCount_; ++i) {
            callback(releases_[i]);
        }
        releaseCount_ = 0;
    }

    [[nodiscard]] std::size_t group() const noexcept {
        return heldGroupCount_ == 0 ? latchedGroup_ : heldGroups_[heldGroupCount_ - 1].group;
    }

    void selectBank(std::size_t bank) noexcept {
        if (bank < performBankCount) {
            bank_ = bank;
        }
    }

    void selectPad(std::size_t pad) noexcept {
        if (pad < performPadCount) {
            bank_ = pad / performBankSize;
            latchedGroup_ = pad % performBankSize / performGroupSize;
            heldGroupCount_ = 0;
            selectedPad_ = pad;
        }
    }

    [[nodiscard]] std::size_t bank() const noexcept { return bank_; }

    [[nodiscard]] std::size_t selectedPad() const noexcept {
        const auto first = bank_ * performBankSize + group() * performGroupSize;
        return selectedPad_ >= first && selectedPad_ < first + performGroupSize ? selectedPad_ : first;
    }

    [[nodiscard]] bool held(std::size_t pad) const noexcept {
        return heldPads_[pad % performGroupSize] == pad;
    }

    [[nodiscard]] bool highlighted(std::size_t pad) const noexcept {
        return pad == selectedPad() || held(pad);
    }

private:
    struct GroupGesture {
        std::size_t group;
        Uint32 pressedAt;
        bool used;
    };

    Uint32 holdMilliseconds_;
    std::array<GroupGesture, performGroupCount> heldGroups_{};
    std::size_t heldGroupCount_ = 0;
    std::size_t latchedGroup_ = 0;
    std::size_t bank_ = 0;
    void noteRelease(std::size_t pad) noexcept {
        // At most one release per held slot can be pending, so this never overflows
        // when releases are taken after each event.
        if (releaseCount_ < releases_.size()) {
            releases_[releaseCount_++] = pad;
        }
    }

    std::array<std::size_t, performGroupSize> heldPads_{};
    std::array<std::size_t, performGroupSize * 2> releases_{};
    std::size_t releaseCount_ = 0;
    std::size_t selectedPad_ = performPadCount;
};
}
