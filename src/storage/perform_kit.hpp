#pragma once

#include "audio/wav_clip.hpp"

#include "core/sample_region.hpp"
#include "core/sequencer.hpp"

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace pocket_lofi::storage {
using KitNames = std::array<std::string, performPadCount>;
using KitPaths = std::array<std::string, performPadCount>;

// Format markers: v2 (ADR-019) for Chop pads, v3 (ADR-020) when a pad has pitch,
// v4 (ADR-021) when a pad plays reversed or looped, v5 (ADR-022) for gate or choke.
inline constexpr std::string_view kitFormatV2 = "pocket-lofi-kit 2\n";
inline constexpr std::string_view kitFormatV3 = "pocket-lofi-kit 3\n";
inline constexpr std::string_view kitFormatV4 = "pocket-lofi-kit 4\n";
inline constexpr std::string_view kitFormatV5 = "pocket-lofi-kit 5\n";

struct KitPadEntry {
    std::size_t sample = 0;
    std::optional<SampleRegion> region; // Source frames; empty means the whole WAV.
    int pitch = 0;                      // Semitones, minPadPitch..maxPadPitch.
    bool reverse = false;
    bool loop = false;
    bool gate = false;
    int choke = 0;                      // 0 = off, 1..16
    bool assigned = false;
};

// Validated kit contents before decoding: each WAV is listed once.
struct KitLayout {
    std::vector<std::string> samples;
    std::vector<std::string> names;
    std::array<KitPadEntry, performPadCount> pads{};
};

// Reads generation-1 kits in either format. Regions are checked against the WAV in prepareKitLayout.
[[nodiscard]] bool loadKitLayout(const char* directory, KitLayout& layout, std::string& error);
// Decodes each listed WAV once; pads that share a sample share the prepared asset.
[[nodiscard]] bool prepareKitLayout(const KitLayout& layout, int rate, audio::KitAssets& assets,
                                    std::string& error);

[[nodiscard]] bool loadPerformKit(const char* directory, KitPaths& paths, std::string& error, KitNames* names = nullptr);
[[nodiscard]] bool savePerformKit(const char* directory, const PerformWavPaths& paths,
                                  std::string& error);
// True when every pad plays its own whole WAV, so the original one-WAV-per-pad
// layout can be written. Kits with Chop pads are saved as kit v2, and kits with
// pitch as kit v3.
[[nodiscard]] bool wholeClipKit(const audio::KitAssets& assets) noexcept;
// Optional step pattern in the kit generation (ADR-023). A kit without the file
// opens with an empty default pattern; an invalid file is rejected.
inline constexpr std::string_view patternHeader = "pocket-lofi-pattern 1\n";
// Version 2 adds a microtiming field to every hit (ADR-024); written only when needed.
inline constexpr std::string_view patternHeaderV2 = "pocket-lofi-pattern 2\n";
[[nodiscard]] bool loadKitPattern(const char* directory, Pattern& pattern, std::string& error);
// All patterns (ADR-024): PTN01 from `pattern`, PTN02..PTN16 from `pattern-02`..`pattern-16`.
// Missing files give empty default patterns; patterns.size() must be maxPatterns.
[[nodiscard]] bool loadKitPatterns(const char* directory, std::span<Pattern> patterns, std::string& error);
[[nodiscard]] bool parsePattern(std::string_view text, Pattern& pattern, std::string& error);
[[nodiscard]] std::string formatPattern(const Pattern& pattern);

// Optional song chain in the kit generation (ADR-028): one PTN01..PTN16 reference
// per line, 1..16 entries. A kit without the file opens with an empty chain.
inline constexpr std::string_view songHeader = "pocket-lofi-song 1\n";
[[nodiscard]] bool parseSong(std::string_view text, PatternChain& chain, std::string& error);
[[nodiscard]] std::string formatSong(const PatternChain& chain);
[[nodiscard]] bool loadKitSong(const char* directory, PatternChain& chain, std::string& error);

// Writes one pattern file per pattern with events: index 0 as `pattern`, index i
// as `pattern-NN` (ADR-024), and `song` when the chain has entries (ADR-028).
[[nodiscard]] bool savePerformAssets(const char* directory, const audio::KitAssets& assets,
                                     std::string& error, std::span<const Pattern> patterns = {},
                                     const PatternChain& song = {});
[[nodiscard]] bool preparePerformKit(const PerformWavPaths& paths, int rate, audio::KitAssets& assets,
                                     std::string& error, const KitNames* names = nullptr);
}
