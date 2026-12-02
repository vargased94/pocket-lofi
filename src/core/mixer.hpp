#pragma once

#include "core/glibc_compat.hpp"
#include "core/perform_bank.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

// Per-pad mixer channels (MX-01, Hybrid Mixer in docs/engines/MIXER.md).
// Policy (approved 2026-12-01): a muted pad never sounds; while any pad is
// soloed, only soloed pads that are not muted sound. Constant-power pan
// normalised so the centre is unity (the level pads had before the mixer):
// a hard pan is +3 dB on one side and silence on the other.
namespace pocket_lofi {

inline constexpr int minPadVolumeDb = -48;
inline constexpr int maxPadVolumeDb = 6;
inline constexpr int minPadPan = -50; // hard left
inline constexpr int maxPadPan = 50;  // hard right
// Low-cut frequencies in Hz (ADR-031); 0 is off.
inline constexpr std::array<int, 15> padLowCuts{0, 30, 40, 60, 80, 100, 120, 150, 200, 250, 300, 400, 500, 600, 800};

[[nodiscard]] constexpr int lowCutIndex(int hz) noexcept {
    for (std::size_t i = 0; i < padLowCuts.size(); ++i) {
        if (padLowCuts[i] == hz) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

struct PadChannel {
    int volumeDb = 0;
    int pan = 0;
    bool mute = false;
    bool solo = false;
    int lowCut = 0; // Hz, one of padLowCuts
    int bus = 0;    // 0 = dry (master), 1..3 = bus A..C (ADR-033)
    friend bool operator==(const PadChannel&, const PadChannel&) = default;

    [[nodiscard]] constexpr bool valid() const noexcept {
        return volumeDb >= minPadVolumeDb && volumeDb <= maxPadVolumeDb && pan >= minPadPan && pan <= maxPadPan &&
               lowCutIndex(lowCut) >= 0 && bus >= 0 && bus <= 3;
    }
};

// Buses A..C (BS-01, ADR-033): pads routed to a bus are summed, filtered, driven
// and scaled there before the master. Defaults leave the sum unchanged.
inline constexpr std::size_t mixerBusCount = 3;
inline constexpr int maxBusFilter = 100; // 100 = off; 0..99 maps like the master cutoff
inline constexpr int maxBusDrive = 100;  // 0 = off
// Sidechain ducking (ADR-039): each hit of the key pad lowers the ducked buses by
// their depth (percent) with a 2 ms attack, then they recover over the release.
inline constexpr int maxBusDuck = 100; // percent; the UI moves in steps of 10
inline constexpr int noDuckKey = -1;
inline constexpr std::array<int, 8> duckReleases{60, 100, 150, 200, 250, 300, 400, 500}; // ms
inline constexpr int defaultDuckRelease = 200;

[[nodiscard]] constexpr int duckReleaseIndex(int milliseconds) noexcept {
    for (std::size_t i = 0; i < duckReleases.size(); ++i) {
        if (duckReleases[i] == milliseconds) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

struct BusChannel {
    int volumeDb = 0;
    bool mute = false;
    int filter = maxBusFilter;
    int drive = 0;
    int duck = 0; // percent, ADR-039
    friend bool operator==(const BusChannel&, const BusChannel&) = default;
    [[nodiscard]] constexpr bool valid() const noexcept {
        return volumeDb >= minPadVolumeDb && volumeDb <= maxPadVolumeDb && filter >= 0 && filter <= maxBusFilter &&
               drive >= 0 && drive <= maxBusDrive && duck >= 0 && duck <= maxBusDuck;
    }
};

struct ChannelGains {
    float left = 1.0F;
    float right = 1.0F;
    friend bool operator==(const ChannelGains&, const ChannelGains&) = default;
};

struct MixerSettings {
    std::array<PadChannel, performPadCount> pads{};
    std::array<BusChannel, mixerBusCount> buses{};
    int duckKey = noDuckKey;                // pad that keys the ducking, or none
    int duckRelease = defaultDuckRelease;   // ms, one of duckReleases
    friend bool operator==(const MixerSettings&, const MixerSettings&) = default;

    [[nodiscard]] constexpr bool ducking() const noexcept {
        return duckKey != noDuckKey || duckRelease != defaultDuckRelease ||
               buses[0].duck != 0 || buses[1].duck != 0 || buses[2].duck != 0;
    }

    // 32 bits per pad, two pads per word: volume + 48 (6 bits), pan + 50 (7 bits),
    // mute, solo, low-cut index (4 bits), bus (2 bits); bits 21-31 stay clear.
    // One more word holds the buses, 21 bits each: volume + 48 (6), mute, filter (7), drive (7).
    // The last word holds the ducking (ADR-039): depth A/B/C (7 bits each), key + 1
    // (7 bits at 21, 0 = none) and the release index (3 bits at 28); bits 31-63 stay clear.
    static constexpr std::size_t padsPerWord = 2;
    static constexpr std::size_t padWordCount = performPadCount / padsPerWord;
    static constexpr std::size_t duckWord = padWordCount + 1;
    static constexpr std::size_t wordCount = padWordCount + 2;
    using Words = std::array<std::uint64_t, wordCount>;

    [[nodiscard]] constexpr bool valid() const noexcept {
        for (const auto& pad : pads) {
            if (!pad.valid()) {
                return false;
            }
        }
        for (const auto& bus : buses) {
            if (!bus.valid()) {
                return false;
            }
        }
        return (duckKey == noDuckKey || (duckKey >= 0 && duckKey < static_cast<int>(performPadCount))) &&
               duckReleaseIndex(duckRelease) >= 0;
    }
    [[nodiscard]] constexpr bool anySolo() const noexcept {
        for (const auto& pad : pads) {
            if (pad.solo) {
                return true;
            }
        }
        return false;
    }
    [[nodiscard]] constexpr bool audible(std::size_t pad) const noexcept {
        return pad < pads.size() && !pads[pad].mute && (!anySolo() || pads[pad].solo);
    }
    [[nodiscard]] constexpr Words pack() const noexcept {
        Words words{};
        for (std::size_t pad = 0; pad < pads.size(); ++pad) {
            const auto& channel = pads[pad];
            const std::uint64_t field = static_cast<std::uint64_t>(channel.volumeDb - minPadVolumeDb) |
                                        static_cast<std::uint64_t>(channel.pan - minPadPan) << 6 |
                                        std::uint64_t{channel.mute} << 13 | std::uint64_t{channel.solo} << 14 |
                                        static_cast<std::uint64_t>(std::max(lowCutIndex(channel.lowCut), 0)) << 15 |
                                        static_cast<std::uint64_t>(channel.bus) << 19;
            words[pad / padsPerWord] |= field << (32 * (pad % padsPerWord));
        }
        for (std::size_t bus = 0; bus < buses.size(); ++bus) {
            const auto& channel = buses[bus];
            const std::uint64_t field = static_cast<std::uint64_t>(channel.volumeDb - minPadVolumeDb) |
                                        std::uint64_t{channel.mute} << 6 |
                                        static_cast<std::uint64_t>(channel.filter) << 7 |
                                        static_cast<std::uint64_t>(channel.drive) << 14;
            words[padWordCount] |= field << (21 * bus);
            words[duckWord] |= static_cast<std::uint64_t>(channel.duck) << (7 * bus);
        }
        words[duckWord] |= static_cast<std::uint64_t>(duckKey + 1) << 21 |
                           static_cast<std::uint64_t>(std::max(duckReleaseIndex(duckRelease), 0)) << 28;
        return words;
    }
    // Fails on an out-of-range field or a set spare bit, leaving out unchanged.
    [[nodiscard]] static constexpr bool unpack(const Words& words, MixerSettings& out) noexcept {
        MixerSettings settings;
        for (std::size_t pad = 0; pad < settings.pads.size(); ++pad) {
            const auto field = (words[pad / padsPerWord] >> (32 * (pad % padsPerWord))) & 0xffffffffU;
            const auto cut = (field >> 15) & 0xfU;
            if ((field >> 21) != 0 || cut >= padLowCuts.size()) {
                return false;
            }
            auto& channel = settings.pads[pad];
            channel.volumeDb = static_cast<int>(field & 0x3fU) + minPadVolumeDb;
            channel.pan = static_cast<int>((field >> 6) & 0x7fU) + minPadPan;
            channel.mute = ((field >> 13) & 1U) != 0;
            channel.solo = ((field >> 14) & 1U) != 0;
            channel.lowCut = padLowCuts[cut];
            channel.bus = static_cast<int>((field >> 19) & 0x3U);
        }
        const auto busWord = words[padWordCount];
        if ((busWord >> 63) != 0) {
            return false;
        }
        for (std::size_t bus = 0; bus < settings.buses.size(); ++bus) {
            const auto field = busWord >> (21 * bus);
            auto& channel = settings.buses[bus];
            channel.volumeDb = static_cast<int>(field & 0x3fU) + minPadVolumeDb;
            channel.mute = ((field >> 6) & 1U) != 0;
            channel.filter = static_cast<int>((field >> 7) & 0x7fU);
            channel.drive = static_cast<int>((field >> 14) & 0x7fU);
        }
        const auto duck = words[duckWord];
        if ((duck >> 31) != 0) {
            return false;
        }
        for (std::size_t bus = 0; bus < settings.buses.size(); ++bus) {
            settings.buses[bus].duck = static_cast<int>((duck >> (7 * bus)) & 0x7fU);
        }
        settings.duckKey = static_cast<int>((duck >> 21) & 0x7fU) - 1;
        settings.duckRelease = duckReleases[(duck >> 28) & 0x7U];
        if (!settings.valid()) {
            return false;
        }
        out = settings;
        return true;
    }
};
static_assert(maxPadVolumeDb - minPadVolumeDb < 64 && maxPadPan - minPadPan < 128 &&
                  performPadCount % MixerSettings::padsPerWord == 0,
              "Mixer channels must fit their packed fields.");

// Linear gains for one pad. 0 dB and the centre give exactly 1, and a hard pan
// gives exactly 0 on the far side, so default channels leave samples unchanged.
[[nodiscard]] inline ChannelGains channelGains(const MixerSettings& settings, std::size_t pad) noexcept {
    if (!settings.audible(pad)) {
        return {0.0F, 0.0F};
    }
    const auto& channel = settings.pads[pad];
    const double level = channel.volumeDb == 0 ? 1.0 : std::pow(10.0, channel.volumeDb / 20.0);
    if (channel.pan == 0) {
        return {static_cast<float>(level), static_cast<float>(level)};
    }
    const double angle = static_cast<double>(channel.pan - minPadPan) / (maxPadPan - minPadPan) *
                         (std::numbers::pi / 2.0);
    const double left = channel.pan == maxPadPan ? 0.0 : std::numbers::sqrt2 * std::cos(angle);
    const double right = channel.pan == minPadPan ? 0.0 : std::numbers::sqrt2 * std::sin(angle);
    return {static_cast<float>(level * left), static_cast<float>(level * right)};
}

} // namespace pocket_lofi
