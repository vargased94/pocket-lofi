#include "ui/window.hpp"
#include "ui/desktop_library.hpp"
#include "storage/perform_kit.hpp"

#include <cstdio>
#include <optional>
#include <string_view>
#include <vector>

int main(int argc, char* argv[]) {
    if (argc == 1) {
        return pocket_lofi::ui::runWindow("amber");
    }
    if (argc == 2 && std::string_view{argv[1]} == "--version") {
        std::puts("Pocket Lo-Fi " POCKET_LOFI_VERSION);
        return 0;
    }
    if (std::string_view{argv[1]} == "--perform-dev") {
        pocket_lofi::PerformWavPaths paths{};
        std::string_view theme = "amber";
        bool hasTheme = false;
        const char* loadKit = nullptr;
        const char* saveKit = nullptr;
        const char* dataRoot = nullptr;
        bool smokeTest = false;
        bool latencyProbe = false;
        int audioFrames = 0;
        std::optional<pocket_lofi::input::FaceButtons> faceButtons;
        bool valid = true;
        int arg = 2;
        while (arg < argc) {
            const std::string_view option{argv[arg++]};
            if (option == "--smoke-test" && arg == argc) {
                smokeTest = true;
                break;
            }

            if (option == "--latency-probe" && !latencyProbe) {
                latencyProbe = true;
                continue;
            }

            // Preferred audio block for Perform; other sizes stay as fallbacks.
            if (option == "--audio-frames" && arg < argc && audioFrames == 0) {
                const std::string_view value{argv[arg++]};
                audioFrames = value == "128" ? 128 : value == "256" ? 256 : value == "512" ? 512
                            : value == "1024" ? 1024 : -1;
                if (audioFrames < 0) {
                    valid = false;
                    break;
                }
                continue;
            }

            // How the controller mapping names A and B (ADR-040).
            if (option == "--face-buttons" && arg < argc && !faceButtons) {
                faceButtons = pocket_lofi::input::parseFaceButtons(argv[arg++]);
                if (!faceButtons) {
                    valid = false;
                    break;
                }
                continue;
            }

            if (option == "--theme" && arg < argc && !hasTheme) {
                theme = argv[arg++];
                hasTheme = true;
                continue;
            }

            if (option == "--kit" && arg < argc && loadKit == nullptr) {
                loadKit = argv[arg++];
                continue;
            }
            if (option == "--save-kit" && arg < argc && saveKit == nullptr) {
                saveKit = argv[arg++];
                continue;
            }

            if (option == "--data-root" && arg < argc && dataRoot == nullptr) {
                dataRoot = argv[arg++];
                continue;
            }

            std::optional<std::size_t> pad = 0;
            if (option == "--pad" && arg < argc) {
                pad = pocket_lofi::parsePadId(argv[arg++]);
            } else if (option != "--wav") {
                valid = false;
                break;
            }
            if (!pad || arg == argc) {
                valid = false;
                break;
            }
            const auto index = *pad;
            if (paths[index] != nullptr) {
                valid = false;
                break;
            }
            paths[index] = argv[arg++];
        }
        if (valid && !(latencyProbe && (smokeTest || saveKit != nullptr)) &&
            !(saveKit != nullptr && (smokeTest || hasTheme || dataRoot != nullptr || audioFrames != 0 || faceButtons))) {
            std::string error;
            if (dataRoot != nullptr) {
                const auto folders = pocket_lofi::ui::prepareDataFolders(dataRoot, error);
                if (!folders) {
                    std::fprintf(stderr, "%s\n", error.c_str());
                    return 1;
                }
                for (const auto* path : paths) {
                    if (path != nullptr && !pocket_lofi::ui::resolveInside(folders->samples, path)) {
                        std::fputs("Startup WAV must be inside the data samples folder\n", stderr);
                        return 1;
                    }
                }
                if (loadKit != nullptr) {
                    const auto kit = pocket_lofi::ui::resolveInside(folders->kits, loadKit);
                    if (!kit || kit->parent_path() != folders->kits) {
                        std::fputs("Startup kit must be inside the data kits folder\n", stderr);
                        return 1;
                    }
                }
            }
            // Kit pads, including Chop regions, are prepared with the audio rate.
            // Each --pad replaces the kit pad with the same ID for this session.
            pocket_lofi::storage::KitLayout layout;
            std::vector<pocket_lofi::Pattern> patterns(pocket_lofi::maxPatterns);
            pocket_lofi::PatternChain song{};
            pocket_lofi::MasterFxSettings fx{};
            pocket_lofi::MixerSettings mixer{};
            if (loadKit != nullptr && (!pocket_lofi::storage::loadKitLayout(loadKit, layout, error) ||
                                       !pocket_lofi::storage::loadKitPatterns(loadKit, patterns, error) ||
                                       !pocket_lofi::storage::loadKitSong(loadKit, song, error) ||
                                       !pocket_lofi::storage::loadKitFx(loadKit, fx, error) ||
                                       !pocket_lofi::storage::loadKitMixer(loadKit, mixer, error))) {
                std::fprintf(stderr, "%s\n", error.c_str());
                return 1;
            }
            if (saveKit != nullptr) {
                pocket_lofi::audio::KitAssets assets;
                pocket_lofi::audio::KitAssets replacements;
                if ((loadKit != nullptr && !pocket_lofi::storage::prepareKitLayout(layout, 48000, assets, error)) ||
                    !pocket_lofi::storage::preparePerformKit(paths, 48000, replacements, error)) {
                    std::fprintf(stderr, "%s\n", error.c_str());
                    return 1;
                }
                for (std::size_t pad = 0; pad < assets.size(); ++pad) {
                    if (replacements[pad]) {
                        assets[pad] = std::move(replacements[pad]);
                    }
                }
                if (pocket_lofi::audio::kitBytes(assets) > pocket_lofi::audio::maxPerformKitBytes) {
                    std::fputs("Kit exceeds the audio memory limit\n", stderr);
                    return 1;
                }
                if (!pocket_lofi::storage::savePerformAssets(saveKit, assets, error, patterns, song, fx, mixer)) {
                    std::fprintf(stderr, "%s\n", error.c_str());
                    return 1;
                }
                std::printf("Saved Perform kit: %s\n", saveKit);
                return 0;
            }
            // Without --theme the saved setting (or Amber) is used (ST-01).
            return pocket_lofi::ui::runWindow(hasTheme ? theme : std::string_view{}, smokeTest, false, true, paths, {},
                                              dataRoot, loadKit, latencyProbe, audioFrames, nullptr,
                                              faceButtons.value_or(pocket_lofi::input::FaceButtons::Positions));
        }
    }
    if (argc == 2 && std::string_view{argv[1]} == "--smoke-test") {
        return pocket_lofi::ui::runWindow("amber", true);
    }
    if (argc == 3 && std::string_view{argv[1]} == "--theme") {
        return pocket_lofi::ui::runWindow(argv[2]);
    }

    if ((argc == 2 || (argc == 3 && std::string_view{argv[2]} == "--smoke-test")) &&
        std::string_view{argv[1]} == "--anbernic-dev") {
        return pocket_lofi::ui::runWindow("amber", argc == 3, true);
    }

    std::fputs("Usage: pocket-lofi [--version | --theme ID | --smoke-test | --anbernic-dev | --perform-dev [--wav FILE] [--pad ID FILE]... [--theme ID] [--kit DIR] [--save-kit DIR] [--data-root DIR] [--latency-probe] [--audio-frames 128|256|512|1024] [--face-buttons positions|labels]]\n", stderr);
    return 2;
}
