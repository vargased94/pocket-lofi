#pragma once

#include "core/perform_bank.hpp"

#include <string_view>

namespace pocket_lofi::ui {
int runWindow(std::string_view theme, bool smokeTest = false, bool anbernicDevelopment = false,
              bool performDevelopment = false, const PerformWavPaths& padWavPaths = {},
              const PerformWavPaths& padLabels = {}, const char* dataRoot = nullptr,
              const char* startupKit = nullptr, bool latencyProbe = false, int audioFrames = 0);
}
