#pragma once

#include "audio/beat_export.hpp"
#include "audio/wav_clip.hpp"
#include "core/master_fx.hpp"
#include "core/mixer.hpp"

#include <filesystem>
#include <future>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace pocket_lofi::ui {
struct LibraryEntry {
    std::filesystem::path path;
    std::string name;
    bool directory;
    bool package = false;  // a .plkit in imports/, listed with the kits (PK-01)
    bool recovery = false; // an autosave in recovery/, listed with the kits (RC-01)
};

enum class LibraryAction { Files, Kits, Import, Open, Save, Export, Autosave };

struct LibraryResult {
    LibraryAction action = LibraryAction::Files;
    std::filesystem::path directory;
    std::vector<LibraryEntry> entries;
    audio::KitAssets assets{};
    std::vector<Pattern> patterns; // PTN01..PTN16 opened with the kit (ADR-024).
    PatternChain song{};           // SONG chain opened with the kit (ADR-028).
    MasterFxSettings fx{};         // Master FX opened with the kit (ADR-029).
    MixerSettings mixer{};         // Pad channels opened with the kit (ADR-030).
    std::string message;
    bool success = false;
};

[[nodiscard]] bool validKitName(std::string_view name) noexcept;
struct DataFolders {
    std::filesystem::path root;
    std::filesystem::path samples;
    std::filesystem::path kits;
    std::filesystem::path exports; // rendered beats (EX-01) and kit packages (PK-01)
    std::filesystem::path imports; // kit packages to import (PK-01)
    std::filesystem::path recovery; // autosaves (RC-01)
};

[[nodiscard]] std::optional<DataFolders> prepareDataFolders(const std::filesystem::path& root,
                                                            std::string& error);
[[nodiscard]] std::optional<std::filesystem::path> resolveInside(
    const std::filesystem::path& root, const std::filesystem::path& path);

class DesktopLibrary final {
public:
    explicit DesktopLibrary(DataFolders folders) : folders_{std::move(folders)} {}
    [[nodiscard]] bool busy() const noexcept { return work_.valid(); }
    void list(std::filesystem::path directory, bool kits);
    void import(std::filesystem::path path, std::size_t pad, int rate, audio::KitAssets assets);
    void open(std::filesystem::path directory, int rate);
    void save(std::string name, audio::KitAssets assets, std::vector<Pattern> patterns = {},
              PatternChain song = {}, MasterFxSettings fx = {}, MixerSettings mixer = {});
    // Resample (RS-01): writes interleaved stereo float samples as samples/REC-NNN.wav
    // (PCM16, never overwriting) and assigns it to pad, like an import. Skip-back
    // (ADR-036) uses the prefix SKIP.
    void saveRecording(std::vector<float> samples, int rate, std::size_t pad, audio::KitAssets assets,
                       std::string prefix = "REC");
    // Flatten (ADR-038): renders the pad as it plays into samples/FLAT-NNN.wav and
    // puts it on the same pad, keeping loop, gate, choke and colour; pitch, reverse,
    // region and sound profile are baked in. The old WAV stays where it is used.
    void flattenPad(std::size_t pad, int rate, audio::KitAssets assets);
    // Recovery (RC-01): the whole session into recovery/auto-<slot + 1> (replacing that
    // slot's previous autosave). Opening a listed autosave works like opening a kit.
    static constexpr int autosaveSlots = 3;
    void autosave(int slot, audio::KitAssets assets, std::vector<Pattern> patterns, PatternChain song,
                  MasterFxSettings fx, MixerSettings mixer);
    // Kit packages (PK-01): exports/NAME.plkit from a kit; a package into kits/ (listed again).
    void exportPackage(std::filesystem::path kitDirectory);
    void importPackage(std::filesystem::path file);
    // Renders the session snapshot offline and writes exports/NAME.wav (never overwriting).
    void exportBeat(std::string name, audio::BeatExportRequest request);
    [[nodiscard]] std::optional<LibraryResult> poll();

private:
    DataFolders folders_;
    std::future<LibraryResult> work_;
};
}
