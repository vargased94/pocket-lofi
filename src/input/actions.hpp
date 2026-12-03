#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace pocket_lofi::input {
// Positions and control roles shared by keyboards and controllers.
// The app calls East "A" and South "B" (ADR-040).
enum class Action : std::size_t {
    North, West, South, East, L1, L2, R1, R2,
    Up, Down, Left, Right, Select, Start, Menu, LeftStick, RightStick, Count
};

enum class Release { Short, Long, Cancelled };

constexpr Release classifyRelease(std::uint32_t elapsed, std::uint32_t holdMilliseconds) {
    return elapsed >= holdMilliseconds ? Release::Long : Release::Short;
}

// Face buttons by their SDL GameController name, without SDL.
enum class SdlFace { A, B, X, Y };

// How the controller mapping names the face buttons (ADR-040).
// Positions: SDL's convention, A is the bottom button and B the right one.
// Labels: the mapping follows the printed letters of a Nintendo-style layout
// (RG35XX Pro on muOS), so SDL A is the right button and SDL B the bottom one.
enum class FaceButtons { Positions, Labels };

constexpr Action faceAction(SdlFace button, FaceButtons mode) {
    switch (button) {
    case SdlFace::A: return mode == FaceButtons::Labels ? Action::East : Action::South;
    case SdlFace::B: return mode == FaceButtons::Labels ? Action::South : Action::East;
    case SdlFace::X: return Action::West;
    case SdlFace::Y: return Action::North;
    }
    return Action::Count;
}

// Inverse of faceAction for the four face actions; nullopt for any other action.
constexpr std::optional<SdlFace> faceButton(Action action, FaceButtons mode) {
    for (const auto button : {SdlFace::A, SdlFace::B, SdlFace::X, SdlFace::Y}) {
        if (faceAction(button, mode) == action) {
            return button;
        }
    }
    return std::nullopt;
}

constexpr std::optional<FaceButtons> parseFaceButtons(std::string_view value) {
    if (value == "positions") return FaceButtons::Positions;
    if (value == "labels") return FaceButtons::Labels;
    return std::nullopt;
}

constexpr const char* faceButtonsName(FaceButtons mode) {
    return mode == FaceButtons::Labels ? "labels" : "positions";
}
}
