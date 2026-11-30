#pragma once

#include <cstddef>
#include <cstdint>

namespace pocket_lofi::input {
// Positions and control roles shared by keyboards and controllers.
enum class Action : std::size_t {
    North, West, South, East, L1, L2, R1, R2,
    Up, Down, Left, Right, Select, Start, Menu, LeftStick, RightStick, Count
};

enum class Release { Short, Long, Cancelled };

constexpr Release classifyRelease(std::uint32_t elapsed, std::uint32_t holdMilliseconds) {
    return elapsed >= holdMilliseconds ? Release::Long : Release::Short;
}
}
