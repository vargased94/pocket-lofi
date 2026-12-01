#include "desktop_library.hpp"

#include "storage/perform_kit.hpp"

#include <algorithm>
#include <chrono>

namespace pocket_lofi::ui {
namespace {
namespace fs = std::filesystem;
constexpr std::size_t maxBrowseEntries = 2048;

void collectEntries(LibraryResult& result, bool kits) {
    std::error_code scanError;
    auto iterator = fs::directory_iterator(result.directory, scanError);
    if (scanError == std::errc::no_such_file_or_directory && kits) {
        return;
    }
    for (; !scanError && iterator != fs::directory_iterator{}; iterator.increment(scanError)) {
        const auto& path = iterator->path();
        const auto name = path.filename().string();
        if (name.empty() || name.front() == '.') {
            continue;
        }
        std::error_code statusError;
        const auto status = iterator->symlink_status(statusError);
        if (statusError || fs::is_symlink(status)) {
            continue;
        }
        const auto directory = fs::is_directory(status);
        if (kits) {
            if (!directory || !fs::is_regular_file(path / "generation-1" / "pads", statusError)) {
                continue;
            }
        } else if (!directory) {
            auto extension = path.extension().string();
            for (char& ch : extension) {
                if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
            }
            if (!fs::is_regular_file(status) || extension != ".wav") {
                continue;
            }
        }
        result.entries.push_back({path, name, directory});
        if (result.entries.size() == maxBrowseEntries) {
            result.message = "LIST LIMITED TO 2048 ENTRIES";
            break;
        }
    }
    if (scanError) {
        result.message = "CANNOT READ FOLDER";
        result.success = false;
        return;
    }
    std::sort(result.entries.begin(), result.entries.end(), [](const auto& left, const auto& right) {
        return left.directory != right.directory ? left.directory : left.name < right.name;
    });
}
}

bool validKitName(std::string_view name) noexcept {
    if (name.empty() || name.size() > 32 || name.front() == ' ' || name.back() == ' ') {
        return false;
    }
    return std::all_of(name.begin(), name.end(), [](char ch) {
        return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') ||
               (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' || ch == ' ';
    });
}

std::optional<fs::path> resolveInside(const fs::path& root, const fs::path& path) {
    if (root.empty() || path.empty()) {
        return std::nullopt;
    }
    std::error_code error;
    const auto canonicalRoot = fs::canonical(root, error);
    if (error || canonicalRoot != root) {
        return std::nullopt;
    }
    auto target = fs::canonical(path, error);
    if (error) {
        return std::nullopt;
    }
    const auto relative = target.lexically_relative(root);
    if (relative.empty() || relative.is_absolute() || *relative.begin() == "..") {
        return std::nullopt;
    }
    return target;
}

std::optional<DataFolders> prepareDataFolders(const fs::path& root, std::string& message) {
    std::error_code error;
    fs::create_directories(root, error);
    if (error) {
        message = "CANNOT CREATE DATA FOLDER";
        return std::nullopt;
    }
    const auto canonicalRoot = fs::canonical(root, error);
    if (error) {
        message = "CANNOT OPEN DATA FOLDER";
        return std::nullopt;
    }
    DataFolders folders{canonicalRoot, canonicalRoot / "samples", canonicalRoot / "kits"};
    for (const auto& folder : {folders.samples, folders.kits}) {
        fs::create_directory(folder, error);
        if (error || resolveInside(canonicalRoot, folder) != folder || !fs::is_directory(folder, error)) {
            message = "SAMPLES AND KITS MUST BE LOCAL FOLDERS IN DATA ROOT";
            return std::nullopt;
        }
    }
    return folders;
}

void DesktopLibrary::list(fs::path directory, bool kits) {
    work_ = std::async(std::launch::async, [directory = std::move(directory), root = kits ? folders_.kits : folders_.samples, kits] {
        LibraryResult result;
        result.action = kits ? LibraryAction::Kits : LibraryAction::Files;
        const auto resolved = resolveInside(root, directory);
        if (!resolved) {
            result.message = "FOLDER OUTSIDE DATA LIBRARY OR UNAVAILABLE";
            return result;
        }
        result.directory = *resolved;
        result.success = true;
        collectEntries(result, kits);
        return result;
    });
}

void DesktopLibrary::import(fs::path path, std::size_t pad, int rate, audio::KitAssets assets) {
    work_ = std::async(std::launch::async,
        [path = std::move(path), root = folders_.samples, pad, rate, assets = std::move(assets)]() mutable {
            LibraryResult result;
            result.action = LibraryAction::Import;
            if (pad >= assets.size()) {
                result.message = "INVALID PAD";
                return result;
            }
            const auto resolved = resolveInside(root, path);
            if (!resolved || *resolved == root) {
                result.message = "ADD WAV TO SAMPLES FOLDER / PAD UNCHANGED";
                return result;
            }
            auto asset = audio::preparePerformAsset(resolved->string().c_str(), rate, path.filename().string());
            if (!asset) {
                result.message = "WAV REJECTED / PAD UNCHANGED";
                return result;
            }
            assets[pad] = audio::wholePad(std::move(asset));
            if (audio::kitBytes(assets) > audio::maxPerformKitBytes) {
                result.message = "KIT MEMORY LIMIT / PAD UNCHANGED";
                return result;
            }
            result.assets = std::move(assets);
            result.success = true;
            result.message = std::string{"LOADED "} + padId(pad).data();
            return result;
        });
}

void DesktopLibrary::open(fs::path directory, int rate) {
    work_ = std::async(std::launch::async, [directory = std::move(directory), root = folders_.kits, rate] {
        LibraryResult result;
        result.action = LibraryAction::Open;
        const auto resolved = resolveInside(root, directory);
        if (!resolved || resolved->parent_path() != root) {
            result.message = "KIT OUTSIDE DATA LIBRARY OR UNAVAILABLE";
            return result;
        }
        storage::KitLayout layout;
        if (!storage::loadKitLayout(resolved->string().c_str(), layout, result.message) ||
            (result.patterns.resize(maxPatterns),
             !storage::loadKitPatterns(resolved->string().c_str(), result.patterns, result.message) ||
             !storage::loadKitSong(resolved->string().c_str(), result.song, result.message))) {
            return result;
        }
        if (storage::prepareKitLayout(layout, rate, result.assets, result.message)) {
            result.success = true;
            result.message = "KIT OPENED";
        }
        return result;
    });
}

void DesktopLibrary::save(std::string name, audio::KitAssets assets, std::vector<Pattern> patterns,
                          PatternChain song) {
    work_ = std::async(std::launch::async,
        [root = folders_.kits, name = std::move(name), assets = std::move(assets), patterns = std::move(patterns), song] {
            LibraryResult result;
            result.action = LibraryAction::Save;
            if (!validKitName(name)) {
                result.message = "NAME: LETTERS NUMBERS SPACE - _";
                return result;
            }
            if (!resolveInside(root, root)) {
                result.message = "KIT FOLDER UNAVAILABLE";
                return result;
            }
            if (storage::savePerformAssets((root / name).string().c_str(), assets, result.message, patterns, song)) {
                result.success = true;
                result.directory = root;
                collectEntries(result, true);
                result.success = true; // Publication succeeded even if listing failed.
                result.message = "KIT SAVED";
            }
            return result;
        });
}

std::optional<LibraryResult> DesktopLibrary::poll() {
    if (!busy() || work_.wait_for(std::chrono::seconds{0}) != std::future_status::ready) {
        return std::nullopt;
    }
    try {
        return work_.get();
    } catch (const std::exception&) {
        LibraryResult result;
        result.message = "CANNOT COMPLETE FILE OPERATION";
        return result;
    }
}
}
