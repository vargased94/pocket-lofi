#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Portable kit packages (PK-01, STORAGE.md ".plkit"): a kit generation stored in a
// ZIP archive without compression (method 0), written and read by this code alone
// (no new dependency). The reader is strict: it accepts only what the writer makes.
namespace pocket_lofi::storage {

inline constexpr std::size_t maxPackageEntries = 256;
inline constexpr std::uint64_t maxPackageBytes = 130ULL * 1024ULL * 1024ULL; // kit limit plus metadata

struct PackageEntry {
    std::string name;               // relative, '/'-separated, e.g. "generation-1/pads"
    std::vector<std::uint8_t> data;
};

[[nodiscard]] std::uint32_t crc32(std::span<const std::uint8_t> bytes) noexcept;

// Entry names: 1..120 bytes of [A-Za-z0-9._ -] and '/', no leading '/', no empty,
// "." or ".." segment, no backslash or colon.
[[nodiscard]] bool validPackageName(std::string_view name) noexcept;

// Builds a stored ZIP. Fails on an invalid or duplicate name, too many entries or bytes.
[[nodiscard]] bool writeZip(std::span<const PackageEntry> entries, std::vector<std::uint8_t>& out, std::string& error);

// Parses a stored ZIP made by writeZip: method 0, no encryption, no data descriptor,
// no ZIP64, matching local and central headers, CRC32 checked, names validated,
// limits enforced. Fails without partial output.
[[nodiscard]] bool readZip(std::span<const std::uint8_t> bytes, std::vector<PackageEntry>& entries,
                           std::string& error);

// Kit package: every regular file of DIR/generation-1 (no symlinks), plus a
// "pocket-lofi-package 1" manifest. Written to a temporary name and renamed.
[[nodiscard]] bool exportKitPackage(const std::filesystem::path& kitDirectory, const std::filesystem::path& file,
                                    std::string& error);

// Imports a package into kitsRoot/NAME (NAME from the package file name, numbered
// when taken): entries are extracted to a staging directory, the kit is validated
// (layout, patterns, song, FX, mixer) and only then published by rename.
[[nodiscard]] bool importKitPackage(const std::filesystem::path& file, const std::filesystem::path& kitsRoot,
                                    std::string& kitName, std::string& error);

} // namespace pocket_lofi::storage
