#pragma once

#include "audio/wav_clip.hpp"

#include <string>

namespace pocket_lofi::storage {
using KitNames = std::array<std::string, performPadCount>;
using KitPaths = std::array<std::string, performPadCount>;

[[nodiscard]] bool loadPerformKit(const char* directory, KitPaths& paths, std::string& error, KitNames* names = nullptr);
[[nodiscard]] bool savePerformKit(const char* directory, const PerformWavPaths& paths,
                                  std::string& error);
[[nodiscard]] bool savePerformAssets(const char* directory, const audio::KitAssets& assets,
                                     std::string& error);
[[nodiscard]] bool preparePerformKit(const PerformWavPaths& paths, int rate, audio::KitAssets& assets,
                                     std::string& error, const KitNames* names = nullptr);
}
