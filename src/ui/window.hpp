#pragma once

#include "core/perform_bank.hpp"
#include "input/actions.hpp"

#include <string_view>

namespace pocket_lofi::ui {
class SessionReport;

// report (CON-06): optional session report; with it the window logs pages, status
// messages and once per second the audio callback load, frame cost and memory.
// faceButtons (ADR-040): how the controller mapping names A and B.
int runWindow(std::string_view theme, bool smokeTest = false, bool anbernicDevelopment = false,
              bool performDevelopment = false, const PerformWavPaths& padWavPaths = {},
              const PerformWavPaths& padLabels = {}, const char* dataRoot = nullptr,
              const char* startupKit = nullptr, bool latencyProbe = false, int audioFrames = 0,
              SessionReport* report = nullptr, input::FaceButtons faceButtons = input::FaceButtons::Positions);
}
