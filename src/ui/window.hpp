#pragma once

#include <string_view>

namespace pocket_lofi::ui {
int runWindow(std::string_view theme, bool smokeTest = false, bool anbernicDevelopment = false,
              bool performDevelopment = false);
}
