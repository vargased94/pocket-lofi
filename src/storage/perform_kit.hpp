#pragma once

#include "audio/wav_clip.hpp"

#include "core/master_fx.hpp"
#include "core/mixer.hpp"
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
// v4 (ADR-021) when a pad plays reversed or looped, v5 (ADR-022) for gate or choke,
// v6 (ADR-029) when the kit carries master FX, v7 (ADR-030) when it carries mixer
// channels (with or without FX). v6 and v7 pad lines are those of v5.
inline constexpr std::string_view kitFormatV2 = "pocket-lofi-kit 2\n";
inline constexpr std::string_view kitFormatV3 = "pocket-lofi-kit 3\n";
inline constexpr std::string_view kitFormatV4 = "pocket-lofi-kit 4\n";
inline constexpr std::string_view kitFormatV5 = "pocket-lofi-kit 5\n";
inline constexpr std::string_view kitFormatV6 = "pocket-lofi-kit 6\n";
inline constexpr std::string_view kitFormatV7 = "pocket-lofi-kit 7\n";
inline constexpr std::string_view kitFormatV8 = "pocket-lofi-kit 8\n"; // ADR-032: pad sound profiles
inline constexpr std::string_view kitFormatV9 = "pocket-lofi-kit 9\n"; // ADR-039: pad colour tags

struct KitPadEntry {
    std::size_t sample = 0;
    std::optional<SampleRegion> region; // Source frames; empty means the whole WAV.
    int pitch = 0;                      // Semitones, minPadPitch..maxPadPitch.
    bool reverse = false;
    bool loop = false;
    bool gate = false;
    int choke = 0;                      // 0 = off, 1..16
    bool assigned = false;
    SoundProfile profile = SoundProfile::Clean; // v8 (ADR-032)
    int color = 0;                              // v9 (ADR-039): 0 none, 1..6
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

// Master FX in the kit generation (ADR-029): the fifteen settings, one
// "key value" line each in chain order. Only written when they differ from the
// defaults, and then the kit is v6. A kit without the file opens with FX off.
inline constexpr std::string_view fxHeader = "pocket-lofi-fx 1\n";
// Version 2 (FX-05) appends delay-sync, iso-low, iso-mid, iso-high and djfx.
inline constexpr std::string_view fxHeaderV2 = "pocket-lofi-fx 2\n";
[[nodiscard]] bool parseFx(std::string_view text, MasterFxSettings& settings, std::string& error);
[[nodiscard]] std::string formatFx(const MasterFxSettings& settings);
// Also checks the ADR-029/030 rules: `fx` needs format 6 or 7, and format 6 needs `fx`.
[[nodiscard]] bool loadKitFx(const char* directory, MasterFxSettings& settings, std::string& error);

// Mixer channels in the kit generation (ADR-030): one "PAD VOLUME PAN STATE" line
// per channel that differs from neutral, in pad order. `mixer` and format 7 come
// together. A kit without the file opens with neutral channels.
inline constexpr std::string_view mixerHeader = "pocket-lofi-mixer 1\n";
// Version 2 (ADR-031) adds the low cut: "PAD VOLUME PAN CUT STATE". Written only
// when a pad uses it; version 1 files still open (cut off).
inline constexpr std::string_view mixerHeaderV2 = "pocket-lofi-mixer 2\n";
// Version 3 (ADR-033) adds the BUS column (-, A, B, C) and BUSA..BUSC lines after the pads.
inline constexpr std::string_view mixerHeaderV3 = "pocket-lofi-mixer 3\n";
// Version 4 (ADR-039) is version 3 plus a last line "DUCK KEY RELEASE A B C": the key
// pad (or -), the release in ms and the depth of each bus in percent.
inline constexpr std::string_view mixerHeaderV4 = "pocket-lofi-mixer 4\n";
[[nodiscard]] bool parseMixer(std::string_view text, MixerSettings& settings, std::string& error);
[[nodiscard]] std::string formatMixer(const MixerSettings& settings);
[[nodiscard]] bool loadKitMixer(const char* directory, MixerSettings& settings, std::string& error);

// Writes one pattern file per pattern with events: index 0 as `pattern`, index i
// as `pattern-NN` (ADR-024), `song` when the chain has entries (ADR-028), `fx`
// when the master FX differ from the defaults (ADR-029, format 6) and `mixer` when
// a channel differs from neutral (ADR-030, format 7).
[[nodiscard]] bool savePerformAssets(const char* directory, const audio::KitAssets& assets,
                                     std::string& error, std::span<const Pattern> patterns = {},
                                     const PatternChain& song = {}, const MasterFxSettings& fx = {},
                                     const MixerSettings& mixer = {});
[[nodiscard]] bool preparePerformKit(const PerformWavPaths& paths, int rate, audio::KitAssets& assets,
                                     std::string& error, const KitNames* names = nullptr);
}
