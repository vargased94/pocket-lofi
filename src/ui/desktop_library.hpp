#pragma once

#include "audio/wav_clip.hpp"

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
};

enum class LibraryAction { Files, Kits, Import, Open, Save };

struct LibraryResult {
    LibraryAction action = LibraryAction::Files;
    std::filesystem::path directory;
    std::vector<LibraryEntry> entries;
    audio::KitAssets assets{};
    std::vector<Pattern> patterns; // PTN01..PTN16 opened with the kit (ADR-024).
    PatternChain song{};           // SONG chain opened with the kit (ADR-028).
    std::string message;
    bool success = false;
};

[[nodiscard]] bool validKitName(std::string_view name) noexcept;
struct DataFolders {
    std::filesystem::path root;
    std::filesystem::path samples;
    std::filesystem::path kits;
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
              PatternChain song = {});
    [[nodiscard]] std::optional<LibraryResult> poll();

private:
    DataFolders folders_;
    std::future<LibraryResult> work_;
};
}
