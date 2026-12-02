#pragma once

#include "core/perform_bank.hpp"

#include <string_view>

namespace pocket_lofi::ui {
class SessionReport;

// report (CON-06): optional session report; with it the window logs pages, status
// messages and once per second the audio callback load, frame cost and memory.
int runWindow(std::string_view theme, bool smokeTest = false, bool anbernicDevelopment = false,
              bool performDevelopment = false, const PerformWavPaths& padWavPaths = {},
              const PerformWavPaths& padLabels = {}, const char* dataRoot = nullptr,
              const char* startupKit = nullptr, bool latencyProbe = false, int audioFrames = 0,
              SessionReport* report = nullptr);
}
