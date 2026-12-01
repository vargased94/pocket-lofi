#include "package.hpp"

#include "perform_kit.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <map>
#include <set>
#include <system_error>

namespace pocket_lofi::storage {
namespace {
namespace fs = std::filesystem;

constexpr std::uint32_t localSignature = 0x04034b50U;
constexpr std::uint32_t centralSignature = 0x02014b50U;
constexpr std::uint32_t endSignature = 0x06054b50U;
constexpr std::uint16_t version = 20;
constexpr std::uint16_t dosDate = 0x21; // 1980-01-01: archives are reproducible
constexpr std::size_t localHeaderBytes = 30;
constexpr std::size_t centralHeaderBytes = 46;
constexpr std::size_t endBytes = 22;
constexpr std::string_view manifestName = "manifest";
constexpr std::string_view manifestHeader = "pocket-lofi-package 1\n";

void put16(std::vector<std::uint8_t>& out, std::uint16_t value) {
    out.push_back(static_cast<std::uint8_t>(value));
    out.push_back(static_cast<std::uint8_t>(value >> 8));
}
void put32(std::vector<std::uint8_t>& out, std::uint32_t value) {
    for (int i = 0; i < 4; ++i) {
        out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
    }
}
std::uint16_t get16(std::span<const std::uint8_t> bytes, std::size_t at) {
    return static_cast<std::uint16_t>(bytes[at] | (bytes[at + 1] << 8));
}
std::uint32_t get32(std::span<const std::uint8_t> bytes, std::size_t at) {
    return static_cast<std::uint32_t>(bytes[at]) | static_cast<std::uint32_t>(bytes[at + 1]) << 8 |
           static_cast<std::uint32_t>(bytes[at + 2]) << 16 | static_cast<std::uint32_t>(bytes[at + 3]) << 24;
}

bool readFile(const fs::path& file, std::uint64_t limit, std::vector<std::uint8_t>& out) {
    std::error_code error;
    if (!fs::is_regular_file(fs::symlink_status(file, error))) {
        return false;
    }
    const auto size = fs::file_size(file, error);
    if (error || size > limit) {
        return false;
    }
    out.resize(static_cast<std::size_t>(size));
    std::ifstream input{file, std::ios::binary};
    input.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size()));
    return static_cast<std::uint64_t>(input.gcount()) == size;
}

// Kit names from package file names: the kit-name alphabet, otherwise "PACKAGE".
std::string kitNameFrom(const fs::path& file) {
    auto name = file.stem().string();
    const bool valid = !name.empty() && name.size() <= 32 && std::all_of(name.begin(), name.end(), [](char c) {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == ' ' || c == '-' ||
               c == '_';
    });
    return valid ? name : std::string{"PACKAGE"};
}
}

std::uint32_t crc32(std::span<const std::uint8_t> bytes) noexcept {
    static const auto table = [] {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k) {
                c = (c & 1U) != 0 ? 0xEDB88320U ^ (c >> 1) : c >> 1;
            }
            t[i] = c;
        }
        return t;
    }();
    std::uint32_t crc = 0xFFFFFFFFU;
    for (const auto byte : bytes) {
        crc = table[(crc ^ byte) & 0xFFU] ^ (crc >> 8);
    }
    return crc ^ 0xFFFFFFFFU;
}

bool validPackageName(std::string_view name) noexcept {
    if (name.empty() || name.size() > 120 || name.front() == '/' || name.back() == '/') {
        return false;
    }
    std::size_t start = 0;
    while (start <= name.size()) {
        const auto slash = name.find('/', start);
        const auto segment = name.substr(start, slash == std::string_view::npos ? std::string_view::npos : slash - start);
        if (segment.empty() || segment == "." || segment == ".." ||
            !std::all_of(segment.begin(), segment.end(), [](char c) {
                return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' ||
                       c == '_' || c == '-' || c == ' ';
            })) {
            return false;
        }
        if (slash == std::string_view::npos) {
            break;
        }
        start = slash + 1;
    }
    return true;
}

bool writeZip(std::span<const PackageEntry> entries, std::vector<std::uint8_t>& out, std::string& error) {
    error = "Invalid package";
    if (entries.size() > maxPackageEntries) {
        return false;
    }
    std::set<std::string_view> names;
    std::uint64_t total = 0;
    for (const auto& entry : entries) {
        total += entry.data.size();
        if (!validPackageName(entry.name) || !names.insert(entry.name).second || total > maxPackageBytes) {
            return false;
        }
    }
    std::vector<std::uint8_t> zip;
    std::vector<std::uint8_t> central;
    for (const auto& entry : entries) {
        const auto offset = static_cast<std::uint32_t>(zip.size());
        const auto crc = crc32(entry.data);
        const auto size = static_cast<std::uint32_t>(entry.data.size());
        put32(zip, localSignature);
        put16(zip, version);
        put16(zip, 0); // flags
        put16(zip, 0); // stored
        put16(zip, 0); // time
        put16(zip, dosDate);
        put32(zip, crc);
        put32(zip, size);
        put32(zip, size);
        put16(zip, static_cast<std::uint16_t>(entry.name.size()));
        put16(zip, 0); // extra
        zip.insert(zip.end(), entry.name.begin(), entry.name.end());
        zip.insert(zip.end(), entry.data.begin(), entry.data.end());

        put32(central, centralSignature);
        put16(central, version);
        put16(central, version);
        put16(central, 0);
        put16(central, 0);
        put16(central, 0);
        put16(central, dosDate);
        put32(central, crc);
        put32(central, size);
        put32(central, size);
        put16(central, static_cast<std::uint16_t>(entry.name.size()));
        put16(central, 0); // extra
        put16(central, 0); // comment
        put16(central, 0); // disk
        put16(central, 0); // internal attributes
        put32(central, 0); // external attributes
        put32(central, offset);
        central.insert(central.end(), entry.name.begin(), entry.name.end());
    }
    const auto centralOffset = static_cast<std::uint32_t>(zip.size());
    zip.insert(zip.end(), central.begin(), central.end());
    put32(zip, endSignature);
    put16(zip, 0);
    put16(zip, 0);
    put16(zip, static_cast<std::uint16_t>(entries.size()));
    put16(zip, static_cast<std::uint16_t>(entries.size()));
    put32(zip, static_cast<std::uint32_t>(central.size()));
    put32(zip, centralOffset);
    put16(zip, 0); // comment
    out = std::move(zip);
    error.clear();
    return true;
}

bool readZip(std::span<const std::uint8_t> bytes, std::vector<PackageEntry>& entries, std::string& error) {
    error = "Invalid package";
    if (bytes.size() < endBytes || bytes.size() > maxPackageBytes + 1024 * 1024) {
        return false;
    }
    const auto end = bytes.size() - endBytes; // no archive comment
    if (get32(bytes, end) != endSignature || get16(bytes, end + 4) != 0 || get16(bytes, end + 6) != 0 ||
        get16(bytes, end + 8) != get16(bytes, end + 10) || get16(bytes, end + 20) != 0) {
        return false;
    }
    const std::size_t count = get16(bytes, end + 10);
    const std::size_t centralSize = get32(bytes, end + 12);
    const std::size_t centralOffset = get32(bytes, end + 16);
    if (count > maxPackageEntries || centralOffset > end || centralSize != end - centralOffset) {
        return false;
    }
    std::vector<PackageEntry> parsed;
    std::set<std::string> names;
    std::size_t at = centralOffset;
    std::size_t expectedLocal = 0; // entries are contiguous, in order
    std::uint64_t total = 0;
    for (std::size_t i = 0; i < count; ++i) {
        if (at + centralHeaderBytes > end || get32(bytes, at) != centralSignature || get16(bytes, at + 8) != 0 ||
            get16(bytes, at + 10) != 0 || get16(bytes, at + 30) != 0 || get16(bytes, at + 32) != 0 ||
            get16(bytes, at + 34) != 0) {
            return false;
        }
        const auto crc = get32(bytes, at + 16);
        const std::size_t size = get32(bytes, at + 20);
        const std::size_t nameLength = get16(bytes, at + 28);
        const std::size_t local = get32(bytes, at + 42);
        if (get32(bytes, at + 24) != size || at + centralHeaderBytes + nameLength > end || local != expectedLocal) {
            return false;
        }
        std::string name{reinterpret_cast<const char*>(bytes.data() + at + centralHeaderBytes), nameLength};
        at += centralHeaderBytes + nameLength;
        // The local header must repeat the central one exactly.
        if (local + localHeaderBytes + nameLength + size > centralOffset || get32(bytes, local) != localSignature ||
            get16(bytes, local + 6) != 0 || get16(bytes, local + 8) != 0 || get32(bytes, local + 14) != crc ||
            get32(bytes, local + 18) != size || get32(bytes, local + 22) != size ||
            get16(bytes, local + 26) != nameLength || get16(bytes, local + 28) != 0 ||
            std::string_view{reinterpret_cast<const char*>(bytes.data() + local + localHeaderBytes), nameLength} !=
                name) {
            return false;
        }
        const auto dataStart = local + localHeaderBytes + nameLength;
        const auto data = bytes.subspan(dataStart, size);
        total += size;
        if (!validPackageName(name) || !names.insert(name).second || total > maxPackageBytes || crc32(data) != crc) {
            return false;
        }
        parsed.push_back({std::move(name), std::vector<std::uint8_t>(data.begin(), data.end())});
        expectedLocal = dataStart + size;
    }
    if (expectedLocal != centralOffset || at != end) {
        return false; // no gaps or hidden data
    }
    entries = std::move(parsed);
    error.clear();
    return true;
}

bool exportKitPackage(const fs::path& kitDirectory, const fs::path& file, std::string& error) {
    try {
        const auto generation = kitDirectory / "generation-1";
        if (!fs::is_directory(fs::symlink_status(generation))) {
            error = "No complete kit generation";
            return false;
        }
        std::vector<PackageEntry> entries;
        const std::string manifest = std::string{manifestHeader} + "kit " + kitDirectory.filename().string() + "\n";
        entries.push_back({std::string{manifestName}, std::vector<std::uint8_t>(manifest.begin(), manifest.end())});
        std::vector<fs::path> files;
        for (const auto& item : fs::recursive_directory_iterator(generation)) {
            const auto status = fs::symlink_status(item.path());
            if (fs::is_symlink(status)) {
                error = "Kit contains a symbolic link";
                return false;
            }
            if (fs::is_regular_file(status)) {
                files.push_back(item.path());
            }
        }
        std::sort(files.begin(), files.end()); // reproducible order
        for (const auto& path : files) {
            PackageEntry entry;
            entry.name = "generation-1/" + fs::relative(path, generation).generic_string();
            if (!readFile(path, maxPackageBytes, entry.data)) {
                error = "Could not read " + path.filename().string();
                return false;
            }
            entries.push_back(std::move(entry));
        }
        std::vector<std::uint8_t> zip;
        if (!writeZip(entries, zip, error)) {
            return false;
        }
        if (fs::exists(fs::symlink_status(file))) {
            error = "Package already exists";
            return false;
        }
        const auto temporary = file.parent_path() / ("." + file.filename().string() + ".tmp");
        {
            std::ofstream output{temporary, std::ios::binary | std::ios::trunc};
            output.write(reinterpret_cast<const char*>(zip.data()), static_cast<std::streamsize>(zip.size()));
            if (!output) {
                error = "Could not write the package";
                return false;
            }
        }
        fs::rename(temporary, file);
        return true;
    } catch (const std::exception& ex) {
        error = ex.what();
        return false;
    }
}

bool importKitPackage(const fs::path& file, const fs::path& kitsRoot, std::string& kitName, std::string& error) {
    const auto staging = kitsRoot / ".import-staging";
    std::error_code ignored;
    try {
        std::vector<std::uint8_t> bytes;
        std::vector<PackageEntry> entries;
        if (!readFile(file, maxPackageBytes + 1024 * 1024, bytes) || !readZip(bytes, entries, error)) {
            error = error.empty() ? "Unreadable package" : error;
            return false;
        }
        bytes.clear();
        // Manifest first, then only files under generation-1/.
        if (entries.empty() || entries.front().name != manifestName ||
            std::string_view{reinterpret_cast<const char*>(entries.front().data.data()), entries.front().data.size()}
                    .substr(0, manifestHeader.size()) != manifestHeader) {
            error = "Not a Pocket Lo-Fi kit package";
            return false;
        }
        for (std::size_t i = 1; i < entries.size(); ++i) {
            if (entries[i].name.rfind("generation-1/", 0) != 0) {
                error = "Unexpected package entry";
                return false;
            }
        }
        fs::remove_all(staging, ignored); // only this importer's own leftover
        fs::create_directory(staging);
        for (std::size_t i = 1; i < entries.size(); ++i) {
            const auto target = staging / fs::path{entries[i].name};
            fs::create_directories(target.parent_path());
            std::ofstream output{target, std::ios::binary | std::ios::trunc};
            output.write(reinterpret_cast<const char*>(entries[i].data.data()),
                         static_cast<std::streamsize>(entries[i].data.size()));
            if (!output) {
                error = "Could not extract the package";
                fs::remove_all(staging, ignored);
                return false;
            }
        }
        // The whole kit must open before it is published.
        const auto stagingName = staging.string();
        KitLayout layout;
        audio::KitAssets assets;
        std::vector<Pattern> patterns(maxPatterns);
        PatternChain song;
        MasterFxSettings fx;
        MixerSettings mixer;
        if (!loadKitLayout(stagingName.c_str(), layout, error) || !prepareKitLayout(layout, 48'000, assets, error) ||
            !loadKitPatterns(stagingName.c_str(), patterns, error) || !loadKitSong(stagingName.c_str(), song, error) ||
            !loadKitFx(stagingName.c_str(), fx, error) || !loadKitMixer(stagingName.c_str(), mixer, error)) {
            fs::remove_all(staging, ignored);
            return false;
        }
        const auto base = kitNameFrom(file);
        for (int number = 1; number <= 99; ++number) {
            const auto name = number == 1 ? base : base + "-" + std::to_string(number);
            if (!fs::exists(fs::symlink_status(kitsRoot / name))) {
                fs::rename(staging, kitsRoot / name);
                kitName = name;
                error.clear();
                return true;
            }
        }
        error = "Too many kits with this name";
        fs::remove_all(staging, ignored);
        return false;
    } catch (const std::exception& ex) {
        fs::remove_all(staging, ignored);
        error = ex.what();
        return false;
    }
}

} // namespace pocket_lofi::storage
