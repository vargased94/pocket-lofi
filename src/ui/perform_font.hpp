#pragma once

#include "perform_font_data.hpp"

#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string_view>

namespace pocket_lofi::ui {

class PerformFont final {
public:
    explicit PerformFont(SDL_Renderer* renderer) {
        using namespace perform_font_data;
        constexpr int atlasWidth = cellWidth * static_cast<int>(alphabet.size());
        constexpr int atlasHeight = cellHeight * static_cast<int>(faces.size());
        const std::unique_ptr<SDL_Surface, decltype(&SDL_FreeSurface)> surface{
            SDL_CreateRGBSurfaceWithFormat(0, atlasWidth, atlasHeight, 32, SDL_PIXELFORMAT_RGBA32),
            SDL_FreeSurface
        };
        if (!surface) {
            return;
        }
        auto* pixels = static_cast<Uint8*>(surface->pixels);
        for (std::size_t size = 0; size < faces.size(); ++size) {
            for (std::size_t glyph = 0; glyph < alphabet.size(); ++glyph) {
                const auto coverage = faces[size].glyphs[glyph].coverage;
                for (int y = 0; y < cellHeight; ++y) {
                    for (int x = 0; x < cellWidth; ++x) {
                        const int row = static_cast<int>(size) * cellHeight + y;
                        const int column = static_cast<int>(glyph) * cellWidth + x;
                        auto* pixel = pixels + row * surface->pitch + column * 4;
                        const int digit = (y * cellWidth + x) * 2;
                        pixel[0] = pixel[1] = pixel[2] = 255;
                        pixel[3] = static_cast<Uint8>(16 * hex(coverage[digit]) + hex(coverage[digit + 1]));
                    }
                }
            }
        }
        texture_.reset(SDL_CreateTextureFromSurface(renderer, surface.get()));
        if (texture_ && SDL_SetTextureBlendMode(texture_.get(), SDL_BLENDMODE_BLEND) != 0) {
            texture_.reset();
        }
    }

    [[nodiscard]] bool ready() const noexcept { return texture_ != nullptr; }

    static float inkWidth(std::string_view text, int size) {
        const auto& face = perform_font_data::faces[size - 6];
        int left = 0;
        int right = 0;
        int pen = 0;
        bool hasInk = false;
        for (const char ch : text) {
            const auto& glyph = face.glyphs[glyphIndex(ch)];
            if (glyph.width > 0) {
                left = hasInk ? std::min(left, pen + glyph.bearing) : pen + glyph.bearing;
                right = std::max(right, pen + glyph.bearing + glyph.width);
                hasInk = true;
            }
            pen += face.advance;
        }
        return (right - left) * 0.5F;
    }

    bool draw(SDL_Renderer* renderer, std::string_view text, float x, int baselineY,
              std::uint32_t rgb, int size) const {
        using namespace perform_font_data;
        // Atlas coordinates are native 640 × 480 pixels. A logical unit spans two pixels.
        auto pen = static_cast<int>(std::lround(x * 2.0F));
        if (SDL_SetTextureColorMod(texture_.get(), static_cast<Uint8>(rgb >> 16),
                                   static_cast<Uint8>(rgb >> 8), static_cast<Uint8>(rgb)) != 0) {
            return false;
        }
        for (char ch : text) {
            if (ch != ' ') {
                const auto glyph = glyphIndex(ch);
                const SDL_Rect source{static_cast<int>(glyph) * cellWidth, (size - 6) * cellHeight,
                                      cellWidth, cellHeight};
                const SDL_FRect destination{pen * 0.5F, baselineY - baseline * 0.5F,
                                            cellWidth * 0.5F, cellHeight * 0.5F};
                if (SDL_RenderCopyF(renderer, texture_.get(), &source, &destination) != 0) {
                    return false;
                }
            }
            pen += faces[size - 6].advance;
        }
        return true;
    }

private:
    static std::size_t glyphIndex(char ch) {
        using perform_font_data::alphabet;
        if (ch >= 'a' && ch <= 'z') {
            ch -= 'a' - 'A';
        }
        const auto index = alphabet.find(ch);
        return index == alphabet.npos ? alphabet.find('?') : index;
    }

    static int hex(char digit) { return digit <= '9' ? digit - '0' : digit - 'a' + 10; }

    std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> texture_{nullptr, SDL_DestroyTexture};
};
}
