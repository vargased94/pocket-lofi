#pragma once

#include <SDL.h>

#include <array>
#include <string_view>

namespace pocket_lofi::ui {
// Original 3×5 diagnostic glyphs. Each hexadecimal digit is one row.
inline bool drawDiagnosticText(SDL_Renderer* renderer, std::string_view text, int x, int y) {
    constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-+:./%?|";
    constexpr std::array glyphs{
        0x25755, 0x65656, 0x34443, 0x65556, 0x74647, 0x74644, 0x34553,
        0x55755, 0x72227, 0x11152, 0x55655, 0x44447, 0x77555, 0x57775,
        0x25552, 0x65644, 0x25571, 0x65655, 0x34216, 0x72222, 0x55557,
        0x55552, 0x55577, 0x55255, 0x55222, 0x71247,
        0x25752, 0x26227, 0x61247, 0x61216, 0x55711, 0x74616, 0x34652,
        0x71222, 0x25252, 0x25316, 0x00700, 0x02720, 0x02020, 0x00002,
        0x11244, 0x51245, 0x61202, 0x22222
    };
    static_assert(alphabet.size() == glyphs.size());
    for (char ch : text) {
        if (x > 300) {
            break;
        }
        if (ch >= 'a' && ch <= 'z') {
            ch -= 'a' - 'A';
        }
        if (ch != ' ') {
            const auto found = alphabet.find(ch);
            const int glyph = glyphs[found == alphabet.npos ? alphabet.find('?') : found];
            for (int row = 0; row < 5; ++row) {
                for (int column = 0; column < 3; ++column) {
                    if ((glyph >> ((4 - row) * 4 + 2 - column)) & 1) {
                        if (SDL_RenderDrawPoint(renderer, x + column, y + row) != 0) {
                            return false;
                        }
                    }
                }
            }
        }
        x += 4;
    }
    return true;
}
}
