#include "desktop_library.hpp"

#include "storage/package.hpp"
#include "storage/perform_kit.hpp"

#include <algorithm>
#include <fstream>
#include <array>
#include <cctype>
#include <cstdio>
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
    DataFolders folders{canonicalRoot, canonicalRoot / "samples", canonicalRoot / "kits", canonicalRoot / "exports",
                        canonicalRoot / "imports", canonicalRoot / "recovery"};
    for (const auto& folder : {folders.samples, folders.kits, folders.exports, folders.imports, folders.recovery}) {
        fs::create_directory(folder, error);
        if (error || resolveInside(canonicalRoot, folder) != folder || !fs::is_directory(folder, error)) {
            message = "SAMPLES, KITS AND EXPORTS MUST BE LOCAL FOLDERS IN DATA ROOT";
            return std::nullopt;
        }
    }
    return folders;
}

// Packages waiting in imports/ are listed after the kits (PK-01).
void collectPackages(LibraryResult& result, const fs::path& imports) {
    std::error_code error;
    for (auto it = fs::directory_iterator(imports, error); !error && it != fs::directory_iterator{};
         it.increment(error)) {
        const auto& path = it->path();
        auto extension = path.extension().string();
        for (char& ch : extension) {
            if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
        }
        std::error_code statusError;
        if (path.filename().string().front() == '.' || extension != ".plkit" ||
            !fs::is_regular_file(it->symlink_status(statusError)) || result.entries.size() >= maxBrowseEntries) {
            continue;
        }
        result.entries.push_back({path, path.filename().string(), false, true});
    }
}

// Autosaves (RC-01), newest first, after the kits and packages.
void collectRecovery(LibraryResult& result, const fs::path& recovery) {
    std::vector<std::pair<fs::file_time_type, fs::path>> found;
    std::error_code error;
    for (auto it = fs::directory_iterator(recovery, error); !error && it != fs::directory_iterator{};
         it.increment(error)) {
        std::error_code statusError;
        const auto& path = it->path();
        if (path.filename().string().rfind("auto-", 0) != 0 || !fs::is_directory(it->symlink_status(statusError)) ||
            !fs::is_regular_file(path / "generation-1" / "pads", statusError)) {
            continue;
        }
        found.emplace_back(fs::last_write_time(path / "generation-1", statusError), path);
    }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    for (const auto& [time, path] : found) {
        auto name = "AUTOSAVE " + path.filename().string().substr(5);
        result.entries.push_back({path, std::move(name), true, false, true});
    }
}

void DesktopLibrary::list(fs::path directory, bool kits) {
    work_ = std::async(std::launch::async, [directory = std::move(directory), root = kits ? folders_.kits : folders_.samples, kits,
                                            imports = folders_.imports, recovery = folders_.recovery] {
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
        if (kits) {
            collectPackages(result, imports);
            collectRecovery(result, recovery);
        }
        return result;
    });
}

void DesktopLibrary::autosave(int slot, audio::KitAssets assets, std::vector<Pattern> patterns, PatternChain song,
                              MasterFxSettings fx, MixerSettings mixer) {
    work_ = std::async(std::launch::async, [recovery = folders_.recovery, slot, assets = std::move(assets),
                                            patterns = std::move(patterns), song, fx, mixer] {
        LibraryResult result;
        result.action = LibraryAction::Autosave;
        if (slot < 0 || slot >= autosaveSlots) {
            result.message = "AUTOSAVE FAILED";
            return result;
        }
        // Only this slot's own previous autosave is replaced; the other slots stay.
        const auto target = recovery / ("auto-" + std::to_string(slot + 1));
        std::error_code error;
        fs::remove_all(target, error);
        std::string message;
        result.success = !error && storage::savePerformAssets(target.string().c_str(), assets, message, patterns, song,
                                                              fx, mixer);
        result.message = result.success ? "AUTOSAVED" : "AUTOSAVE FAILED";
        return result;
    });
}

void DesktopLibrary::exportPackage(fs::path kitDirectory) {
    work_ = std::async(std::launch::async, [kitDirectory = std::move(kitDirectory), kits = folders_.kits,
                                            exports = folders_.exports] {
        LibraryResult result;
        result.action = LibraryAction::Export;
        const auto resolved = resolveInside(kits, kitDirectory);
        if (!resolved || resolved->parent_path() != kits) {
            result.message = "KIT OUTSIDE DATA LIBRARY";
            return result;
        }
        const auto base = resolved->filename().string();
        for (int number = 1; number <= 99; ++number) {
            const auto name = (number == 1 ? base : base + "-" + std::to_string(number)) + ".plkit";
            if (fs::exists(fs::symlink_status(exports / name))) {
                continue;
            }
            std::string error;
            if (storage::exportKitPackage(*resolved, exports / name, error)) {
                result.success = true;
                result.message = "PACKAGED EXPORTS/" + name;
            } else {
                result.message = "PACKAGE FAILED / " + error;
            }
            std::transform(result.message.begin(), result.message.end(), result.message.begin(),
                           [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
            return result;
        }
        result.message = "TOO MANY PACKAGES WITH THIS NAME";
        return result;
    });
}

void DesktopLibrary::importPackage(fs::path file) {
    work_ = std::async(std::launch::async, [file = std::move(file), kits = folders_.kits, imports = folders_.imports] {
        LibraryResult result;
        result.action = LibraryAction::Kits;
        result.directory = kits;
        const auto resolved = resolveInside(imports, file);
        std::string name;
        std::string error;
        if (!resolved || resolved->parent_path() != imports) {
            result.message = "PACKAGE OUTSIDE IMPORTS FOLDER";
        } else if (storage::importKitPackage(*resolved, kits, name, error)) {
            result.message = "IMPORTED KIT " + name;
        } else {
            result.message = "PACKAGE REJECTED / " + error;
        }
        std::transform(result.message.begin(), result.message.end(), result.message.begin(),
                       [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        // List the kits again so the new one appears.
        result.success = true;
        const auto message = result.message;
        collectEntries(result, true);
        collectPackages(result, imports);
        result.message = message;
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

namespace {
// Writes interleaved stereo float samples as samples/PREFIX-NNN.wav (PCM16, never
// overwriting: a temporary name, then the first free number) and assigns it to pad
// as a whole clip. keep, if given, carries the pad's loop, gate, choke and colour.
LibraryResult storeTake(const std::vector<float>& samples, int rate, std::size_t pad, audio::KitAssets assets,
                        const fs::path& root, std::string_view prefix, const audio::KitPad* keep) {
    LibraryResult result;
    result.action = LibraryAction::Import;
    if (pad >= assets.size() || samples.empty() || samples.size() % 2 != 0) {
        result.message = "NOTHING TO SAVE";
        return result;
    }
    try {
        std::vector<std::uint8_t> bytes;
        audio::Pcm16Encoder encoder;
        encoder.encode(samples, bytes);
        auto wav = audio::pcm16StereoHeader(rate, static_cast<std::uint32_t>(bytes.size()));
        wav.insert(wav.end(), bytes.begin(), bytes.end());
        // First free PREFIX-001 .. PREFIX-999; written to a temporary name, then renamed.
        fs::path target;
        for (int number = 1; number <= 999 && target.empty(); ++number) {
            std::array<char, 24> name{};
            std::snprintf(name.data(), name.size(), "%.*s-%03d.wav", static_cast<int>(prefix.size()), prefix.data(),
                          number);
            if (fs::symlink_status(root / name.data()).type() == fs::file_type::not_found) {
                target = root / name.data();
            }
        }
        if (target.empty()) {
            result.message = "TOO MANY RECORDINGS";
            return result;
        }
        const auto temporary = root / ".recording.tmp";
        {
            std::ofstream output{temporary, std::ios::binary | std::ios::trunc};
            output.write(reinterpret_cast<const char*>(wav.data()), static_cast<std::streamsize>(wav.size()));
            if (!output) {
                result.message = "RECORDING NOT SAVED";
                return result;
            }
        }
        fs::rename(temporary, target);
        auto asset = audio::preparePerformAsset(target.string().c_str(), rate, target.filename().string());
        if (!asset) {
            result.message = "RECORDING SAVED / PAD UNCHANGED";
            return result;
        }
        auto updated = audio::wholePad(std::move(asset));
        if (keep != nullptr) {
            updated.loop = keep->loop;
            updated.gate = keep->gate;
            updated.choke = keep->choke;
            updated.color = keep->color;
        }
        assets[pad] = std::move(updated);
        if (audio::kitBytes(assets) > audio::maxPerformKitBytes) {
            result.message = "KIT MEMORY LIMIT / PAD UNCHANGED";
            return result;
        }
        result.assets = std::move(assets);
        result.success = true;
        result.message = (keep != nullptr ? "FLATTENED " : "RECORDED ") + target.filename().string() + " TO " +
                         padId(pad).data();
        std::transform(result.message.begin(), result.message.end(), result.message.begin(),
                       [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    } catch (const std::exception&) {
        result.message = "RECORDING NOT SAVED";
    }
    return result;
}
}

void DesktopLibrary::saveRecording(std::vector<float> samples, int rate, std::size_t pad, audio::KitAssets assets,
                                   std::string prefix) {
    work_ = std::async(std::launch::async, [samples = std::move(samples), root = folders_.samples, rate, pad,
                                            assets = std::move(assets), prefix = std::move(prefix)]() mutable {
        return storeTake(samples, rate, pad, std::move(assets), root, prefix, nullptr);
    });
}

void DesktopLibrary::flattenPad(std::size_t pad, int rate, audio::KitAssets assets) {
    work_ = std::async(std::launch::async, [root = folders_.samples, rate, pad, assets = std::move(assets)]() mutable {
        LibraryResult result;
        result.action = LibraryAction::Import;
        std::vector<float> samples;
        bool cut = false;
        std::string error;
        try {
            if (!audio::renderPadOffline(assets, pad, rate, samples, cut, error)) {
                result.message = error;
                return result;
            }
        } catch (const std::exception&) {
            result.message = "NO MEMORY / PAD UNCHANGED";
            return result;
        }
        const auto keep = assets[pad];
        result = storeTake(samples, rate, pad, std::move(assets), root, "FLAT", &keep);
        if (result.success && cut) {
            result.message += " / CUT AT 30 S";
        }
        return result;
    });
}

void DesktopLibrary::open(fs::path directory, int rate) {
    work_ = std::async(std::launch::async, [directory = std::move(directory), root = folders_.kits,
                                            recovery = folders_.recovery, rate] {
        LibraryResult result;
        result.action = LibraryAction::Open;
        // Kits, or an autosave (RC-01).
        auto resolved = resolveInside(root, directory);
        if (!resolved || resolved->parent_path() != root) {
            resolved = resolveInside(recovery, directory);
            if (resolved && resolved->parent_path() != recovery) {
                resolved.reset();
            }
        }
        if (!resolved) {
            result.message = "KIT OUTSIDE DATA LIBRARY OR UNAVAILABLE";
            return result;
        }
        storage::KitLayout layout;
        if (!storage::loadKitLayout(resolved->string().c_str(), layout, result.message) ||
            (result.patterns.resize(maxPatterns),
             !storage::loadKitPatterns(resolved->string().c_str(), result.patterns, result.message) ||
             !storage::loadKitSong(resolved->string().c_str(), result.song, result.message) ||
             !storage::loadKitFx(resolved->string().c_str(), result.fx, result.message) ||
             !storage::loadKitMixer(resolved->string().c_str(), result.mixer, result.message))) {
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
                          PatternChain song, MasterFxSettings fx, MixerSettings mixer) {
    work_ = std::async(std::launch::async,
        [root = folders_.kits, name = std::move(name), assets = std::move(assets), patterns = std::move(patterns), song,
         fx, mixer] {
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
            if (storage::savePerformAssets((root / name).string().c_str(), assets, result.message, patterns, song,
                                           fx, mixer)) {
                result.success = true;
                result.directory = root;
                collectEntries(result, true);
                result.success = true; // Publication succeeded even if listing failed.
                result.message = "KIT SAVED";
            }
            return result;
        });
}

void DesktopLibrary::exportBeat(std::string name, audio::BeatExportRequest request) {
    work_ = std::async(std::launch::async,
        [folder = folders_.exports, name = std::move(name), request = std::move(request)] {
            LibraryResult result;
            result.action = LibraryAction::Export;
            if (!validKitName(name)) {
                result.message = "NAME: LETTERS NUMBERS SPACE - _";
                return result;
            }
            std::string written;
            audio::BeatExportResult stats;
            if (!audio::exportBeatWav(folder, name, request, written, stats, result.message)) {
                return result;
            }
            const auto seconds = static_cast<double>(stats.passFrames + stats.tailFrames) / request.sampleRate;
            std::array<char, 80> text{};
            if (stats.integratedLufs > -70.0) {
                std::snprintf(text.data(), text.size(), "EXPORTED %s %.1fS %.1f LUFS", written.c_str(), seconds,
                              stats.integratedLufs);
            } else {
                std::snprintf(text.data(), text.size(), "EXPORTED %s %.1fS SILENT", written.c_str(), seconds);
            }
            result.message = text.data();
            std::transform(result.message.begin(), result.message.end(), result.message.begin(),
                           [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
            result.success = true;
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
