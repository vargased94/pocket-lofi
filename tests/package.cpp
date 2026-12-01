#include "storage/package.hpp"
#include "storage/perform_kit.hpp"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

namespace {
using namespace pocket_lofi;
using namespace pocket_lofi::storage;
namespace fs = std::filesystem;

#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition); \
            return false;                                                                \
        }                                                                                \
    } while (false)

std::vector<std::uint8_t> bytesOf(std::string_view text) { return {text.begin(), text.end()}; }

std::vector<std::uint8_t> sample() {
    std::vector<PackageEntry> entries{{"manifest", bytesOf("pocket-lofi-package 1\nkit X\n")},
                                      {"generation-1/pads", bytesOf("hello")},
                                      {"generation-1/samples/S01.wav", bytesOf(std::string(1000, 'x'))}};
    std::vector<std::uint8_t> zip;
    std::string error;
    return writeZip(entries, zip, error) ? zip : std::vector<std::uint8_t>{};
}

bool zipFormat() {
    const std::string check = "123456789";
    CHECK(crc32(std::span{reinterpret_cast<const std::uint8_t*>(check.data()), check.size()}) == 0xCBF43926U);
    const auto zip = sample();
    std::vector<PackageEntry> entries;
    std::string error;
    CHECK(!zip.empty() && readZip(zip, entries, error) && entries.size() == 3 &&
          entries[1].name == "generation-1/pads" && entries[1].data == bytesOf("hello") &&
          entries[2].data.size() == 1000);
    // The archive is reproducible.
    CHECK(sample() == zip);
    // Names: no traversal, absolute paths, backslashes, colons or empty segments.
    for (const char* bad : {"../x", "a/../b", "/abs", "a\\b", "c:x", "a//b", "a/", "", ".", "a/./b"}) {
        CHECK(!validPackageName(bad));
        std::vector<std::uint8_t> out;
        const std::vector<PackageEntry> one{{bad, {}}};
        CHECK(!writeZip(one, out, error));
    }
    const std::vector<PackageEntry> twice{{"a", {}}, {"a", {}}};
    std::vector<std::uint8_t> out;
    CHECK(!writeZip(twice, out, error));
    // Any tampering is rejected and leaves the output untouched.
    const auto rejects = [&](std::vector<std::uint8_t> bad) {
        std::vector<PackageEntry> result{{"keep", {}}};
        return !readZip(bad, result, error) && result.size() == 1 && result[0].name == "keep";
    };
    auto bad = zip;
    bad[30 + 8] ^= 0x01; // a data byte of the first entry: CRC mismatch
    CHECK(rejects(bad));
    bad = zip;
    bad[8] = 8; // deflate in the local header
    CHECK(rejects(bad));
    bad = zip;
    bad.push_back(0); // trailing byte: the end record is no longer last
    CHECK(rejects(bad));
    bad = zip;
    bad[bad.size() - 2] = 1; // archive comment length
    CHECK(rejects(bad));
    CHECK(rejects({zip.begin(), zip.begin() + static_cast<std::ptrdiff_t>(zip.size() / 2)}));
    CHECK(rejects({}));
    // A name rewritten to traverse in both headers is still refused.
    bad = zip;
    const std::string pads = "generation-1/pads";
    for (std::size_t i = 0; i + pads.size() <= bad.size(); ++i) {
        if (std::memcmp(bad.data() + i, pads.data(), pads.size()) == 0) {
            std::memcpy(bad.data() + i, "generation-1/../p", pads.size());
        }
    }
    CHECK(rejects(bad));
    return true;
}

bool kitPackages() {
    const fs::path root{"package-test-work"};
    std::error_code ignored;
    fs::remove_all(root, ignored);
    fs::create_directories(root / "kits");
    struct Cleanup {
        fs::path path;
        ~Cleanup() {
            std::error_code error;
            fs::remove_all(path, error);
        }
    } cleanup{root};
    // A kit with FX and mixer channels (v7) from the synthetic WAV.
    const auto wav = audio::makeSyntheticPcm16Wav();
    const auto wavFile = root / "test.wav";
    std::ofstream{wavFile, std::ios::binary}.write(reinterpret_cast<const char*>(wav.data()),
                                                   static_cast<std::streamsize>(wav.size()));
    PerformWavPaths paths{};
    const auto wavPath = wavFile.string();
    paths[0] = wavPath.c_str();
    audio::KitAssets assets;
    std::string error;
    CHECK(preparePerformKit(paths, 48'000, assets, error));
    MasterFxSettings fx;
    fx.vinyl = 30;
    MixerSettings mixer;
    mixer.pads[0].volumeDb = -6;
    const auto kit = root / "kits" / "Dusty";
    CHECK(savePerformAssets(kit.string().c_str(), assets, error, {}, {}, fx, mixer));
    const auto package = root / "Dusty.plkit";
    CHECK(exportKitPackage(kit, package, error) && fs::exists(package));
    CHECK(!exportKitPackage(kit, package, error)); // never overwrites
    // Import twice: the second gets a numbered name. Files are identical.
    std::string name;
    fs::create_directory(root / "other");
    CHECK(importKitPackage(package, root / "other", name, error) && name == "Dusty");
    CHECK(importKitPackage(package, root / "other", name, error) && name == "Dusty-2");
    for (const auto& item : fs::recursive_directory_iterator(kit / "generation-1")) {
        if (item.is_regular_file()) {
            const auto relative = fs::relative(item.path(), kit);
            std::ifstream a{item.path(), std::ios::binary};
            std::ifstream b{root / "other" / "Dusty" / relative, std::ios::binary};
            CHECK(std::string(std::istreambuf_iterator<char>{a}, {}) == std::string(std::istreambuf_iterator<char>{b}, {}));
        }
    }
    MasterFxSettings openedFx;
    MixerSettings openedMixer;
    CHECK(loadKitFx((root / "other" / "Dusty").string().c_str(), openedFx, error) && openedFx == fx);
    CHECK(loadKitMixer((root / "other" / "Dusty").string().c_str(), openedMixer, error) && openedMixer == mixer);
    CHECK(!fs::exists(root / "other" / ".import-staging"));
    // A package whose kit does not validate is refused: nothing published, no staging left.
    std::vector<PackageEntry> broken{{"manifest", bytesOf("pocket-lofi-package 1\nkit B\n")},
                                     {"generation-1/format", bytesOf("pocket-lofi-kit 9\n")}};
    std::vector<std::uint8_t> zip;
    CHECK(writeZip(broken, zip, error));
    const auto brokenFile = root / "Broken.plkit";
    std::ofstream{brokenFile, std::ios::binary}.write(reinterpret_cast<const char*>(zip.data()),
                                                      static_cast<std::streamsize>(zip.size()));
    CHECK(!importKitPackage(brokenFile, root / "other", name, error));
    CHECK(!fs::exists(root / "other" / "Broken") && !fs::exists(root / "other" / ".import-staging"));
    // Wrong manifest or files outside generation-1 are refused before extracting.
    const std::vector<PackageEntry> foreign{{"manifest", bytesOf("other\n")}};
    CHECK(writeZip(foreign, zip, error));
    std::ofstream{brokenFile, std::ios::binary | std::ios::trunc}.write(reinterpret_cast<const char*>(zip.data()),
                                                                        static_cast<std::streamsize>(zip.size()));
    CHECK(!importKitPackage(brokenFile, root / "other", name, error));
    const std::vector<PackageEntry> outside{{"manifest", bytesOf("pocket-lofi-package 1\n")}, {"evil", {}}};
    CHECK(writeZip(outside, zip, error));
    std::ofstream{brokenFile, std::ios::binary | std::ios::trunc}.write(reinterpret_cast<const char*>(zip.data()),
                                                                        static_cast<std::streamsize>(zip.size()));
    CHECK(!importKitPackage(brokenFile, root / "other", name, error) && !fs::exists(root / "other" / "evil"));
    return true;
}
}

int main() {
    return zipFormat() && kitPackages() ? 0 : 1;
}
