#include "perform_kit.hpp"

#include "audio/wav_clip.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>

namespace pocket_lofi::storage {
namespace {
namespace fs = std::filesystem;
constexpr auto generationName = "generation-1";
constexpr auto stagingName = ".staging-kit";
constexpr auto layoutName = "pads";
using Layout = std::array<char, performPadCount>;

std::string padFilename(std::size_t pad) {
    return std::string{padId(pad).data()} + ".wav";
}

// The root is reserved by create_directory. Only files staged by this save
// belong to this cleanup, and the generation is published by one rename.
struct NewKit {
    const fs::path& root;
    const fs::path& staging;
    bool stagingOwned = false;
    bool published = false;

    ~NewKit() {
        if (!published) {
            std::error_code error;
            if (stagingOwned) {
                fs::remove_all(staging, error);
            }
            fs::remove(root, error);
        }
    }
};
}

bool loadPerformKit(const char* directory, KitPaths& paths, std::string& error, KitNames* names) {
    try {
        const fs::path generation = fs::path{directory} / generationName;
        if (!fs::is_directory(fs::symlink_status(generation))) {
            error = "No complete Perform kit generation";
            return false;
        }

        const auto layoutFile = generation / layoutName;
        if (!fs::is_regular_file(fs::symlink_status(layoutFile))) {
            error = "Missing kit pad layout";
            return false;
        }
        Layout layout{};
        std::ifstream input{layoutFile, std::ios::binary};
        input.read(layout.data(), static_cast<std::streamsize>(layout.size()));
        const auto entries = input.gcount();
        if ((entries != static_cast<std::streamsize>(layout.size()) &&
             entries != static_cast<std::streamsize>(performBankSize)) ||
            input.bad() || input.peek() != std::char_traits<char>::eof()) {
            error = "Invalid kit pad layout";
            return false;
        }

        KitPaths loaded;
        KitNames labels;
        bool hasPads = false;
        for (std::size_t pad = 0; pad < static_cast<std::size_t>(entries); ++pad) {
            if (layout[pad] == '0') {
                continue;
            }
            const auto file = generation / padFilename(pad);
            if (layout[pad] != '1' || !fs::is_regular_file(fs::symlink_status(file))) {
                error = "Invalid or missing kit entry: " + file.filename().string();
                return false;
            }
            hasPads = true;
            loaded[pad] = file.string();
            if (names != nullptr) {
                const auto labelFile = generation / (padFilename(pad) + ".name");
                if (fs::is_regular_file(fs::symlink_status(labelFile))) {
                    std::array<char, 97> label{};
                    std::ifstream labelInput{labelFile, std::ios::binary};
                    labelInput.read(label.data(), static_cast<std::streamsize>(label.size()));
                    const auto size = labelInput.gcount();
                    if (size > 0 && size < static_cast<std::streamsize>(label.size())) {
                        labels[pad].assign(label.data(), static_cast<std::size_t>(size));
                    }
                }
            }
        }
        if (!hasPads) {
            error = "Perform kit has no samples";
            return false;
        }
        paths = std::move(loaded);
        if (names != nullptr) {
            *names = std::move(labels);
        }
        return true;
    } catch (const std::exception& ex) {
        error = ex.what();
        return false;
    }
}

bool savePerformAssets(const char* directory, const audio::KitAssets& assets, std::string& error) {
    try {
        Layout layout{};
        bool hasPads = false;
        for (std::size_t pad = 0; pad < assets.size(); ++pad) {
            layout[pad] = assets[pad] == nullptr ? '0' : '1';
            hasPads |= assets[pad] != nullptr;
        }
        if (!hasPads) {
            error = "Assign at least one WAV before saving a kit";
            return false;
        }
        const fs::path root{directory};
        const auto staging = root / stagingName;
        if (!fs::create_directory(root)) {
            error = "Kit destination already exists";
            return false;
        }
        NewKit kit{root, staging};
        if (!fs::create_directory(staging)) {
            error = "Could not create kit staging directory";
            return false;
        }
        kit.stagingOwned = true;
        for (std::size_t pad = 0; pad < assets.size(); ++pad) {
            if (assets[pad] == nullptr) {
                continue;
            }
            const auto name = padFilename(pad);
            const auto& asset = *assets[pad];
            const auto& bytes = asset.wav;
            std::ofstream output{staging / name, std::ios::binary};
            output.write(reinterpret_cast<const char*>(bytes.data()),
                         static_cast<std::streamsize>(bytes.size()));
            output.close();
            if (!output) {
                error = "Could not write " + name;
                return false;
            }
            if (!asset.name.empty()) {
                std::ofstream label{staging / (name + ".name"), std::ios::binary};
                label.write(asset.name.data(), static_cast<std::streamsize>(asset.name.size()));
                label.close();
                if (!label) {
                    error = "Could not write label for " + name;
                    return false;
                }
            }
        }
        std::ofstream layoutOutput{staging / layoutName, std::ios::binary};
        layoutOutput.write(layout.data(), static_cast<std::streamsize>(layout.size()));
        layoutOutput.close();
        if (!layoutOutput) {
            error = "Could not write kit pad layout";
            return false;
        }

        fs::rename(staging, root / generationName);
        kit.published = true;
        return true;
    } catch (const std::exception& ex) {
        error = ex.what();
        return false;
    }
}

bool preparePerformKit(const PerformWavPaths& paths, int rate, audio::KitAssets& assets,
                       std::string& error, const KitNames* names) {
    try {
        audio::KitAssets prepared;
        std::size_t bytes = 0;
        for (std::size_t pad = 0; pad < paths.size(); ++pad) {
            if (paths[pad] == nullptr) {
                continue;
            }
            auto asset = audio::preparePerformAsset(paths[pad], rate,
                names == nullptr ? std::string_view{} : std::string_view{(*names)[pad]});
            if (!asset) {
                error = "Rejected WAV for " + padFilename(pad);
                return false;
            }
            bytes += asset->wav.size() + asset->clip.bytes();
            if (bytes > audio::maxPerformKitBytes) {
                error = "Kit exceeds the audio memory limit";
                return false;
            }
            prepared[pad] = std::move(asset);
        }
        assets = std::move(prepared);
        return true;
    } catch (const std::exception& ex) {
        error = ex.what();
        return false;
    }
}

bool savePerformKit(const char* directory, const PerformWavPaths& paths, std::string& error) {
    audio::KitAssets assets;
    return preparePerformKit(paths, 48000, assets, error) && savePerformAssets(directory, assets, error);
}

}
