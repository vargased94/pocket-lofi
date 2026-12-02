#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

namespace pocket_lofi {
inline constexpr std::size_t performGroupCount = 4;
inline constexpr std::size_t performGroupSize = 4;
inline constexpr std::size_t performBankSize = performGroupCount * performGroupSize;
inline constexpr std::size_t performBankCount = 4;
inline constexpr std::size_t performPadCount = performBankCount * performBankSize;
using PerformWavPaths = std::array<const char*, performPadCount>;
// Pad colour tags in Perform (ADR-039): 0 none, 1..6 drawn from the theme palette.
inline constexpr int maxPadColor = 6;

[[nodiscard]] constexpr auto padId(std::size_t pad) {
    const auto number = pad % performBankSize + 1;
    return std::array{static_cast<char>('A' + pad / performBankSize),
                      static_cast<char>('0' + number / 10),
                      static_cast<char>('0' + number % 10), '\0'};
}

[[nodiscard]] constexpr std::optional<std::size_t> parsePadId(std::string_view id) {
    if (id.size() != 3 || id[0] < 'A' || id[0] > 'D' ||
        (id[1] != '0' && id[1] != '1') || id[2] < '0' || id[2] > '9') {
        return std::nullopt;
    }
    const int number = (id[1] - '0') * 10 + (id[2] - '0');
    if (number < 1 || number > static_cast<int>(performBankSize)) {
        return std::nullopt;
    }
    return (id[0] - 'A') * performBankSize + static_cast<std::size_t>(number - 1);
}
}
