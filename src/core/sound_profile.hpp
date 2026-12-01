#pragma once

#include "core/glibc_compat.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string_view>

// Per-pad sound profiles (PR-01, SAMPLER.md: "perfiles seleccionables: limpio,
// vintage/digital/analógico ... interpolación, cuantización, reducción de tasa y
// coloración"). Original parameter sets, version 1; they do not emulate any device.
namespace pocket_lofi {

enum class SoundProfile : std::uint8_t { Clean, Vintage, Digital, Analog, Count };
inline constexpr std::size_t soundProfileCount = static_cast<std::size_t>(SoundProfile::Count);
inline constexpr std::array<std::string_view, soundProfileCount> soundProfileNames{"CLEAN", "VINTAGE", "DIGITAL",
                                                                                   "ANALOG"};
// One-letter codes used in kit files (ADR-032).
inline constexpr std::array<char, soundProfileCount> soundProfileCodes{'C', 'V', 'D', 'A'};

[[nodiscard]] constexpr std::optional<SoundProfile> soundProfileFromCode(char code) noexcept {
    for (std::size_t i = 0; i < soundProfileCount; ++i) {
        if (soundProfileCodes[i] == code) {
            return static_cast<SoundProfile>(i);
        }
    }
    return std::nullopt;
}

// Version 1 parameters.
struct SoundProfileParameters {
    int bits = 0;           // 0 = no quantization
    double holdHz = 0.0;    // sample-and-hold rate, 0 = off
    double lowPassHz = 0.0; // one-pole low-pass, 0 = off
    float drive = 0.0F;     // soft saturation drive, 0 = off
    float bias = 0.0F;      // asymmetry for even harmonics
    bool nearest = false;   // nearest-neighbour instead of Hermite interpolation
    bool antiAlias = false; // the low-pass also runs before the hold (two one-poles)
};
[[nodiscard]] constexpr SoundProfileParameters soundProfileParameters(SoundProfile profile) noexcept {
    switch (profile) {
    case SoundProfile::Vintage: return {12, 26'040.0, 9'000.0, 0.0F, 0.0F, false, true};
    case SoundProfile::Digital: return {8, 22'050.0, 0.0, 0.0F, 0.0F, true, false}; // aliasing on purpose
    case SoundProfile::Analog: return {0, 0.0, 12'000.0, 1.6F, 0.04F, false, false};
    default: return {};
    }
}

// Coefficients for one output rate, prepared outside the callback.
struct SoundProfileCoefficients {
    std::array<float, soundProfileCount> holdStep{};  // holdHz / rate
    std::array<float, soundProfileCount> lowPass{};   // one-pole G / (1 + G)
    std::array<float, soundProfileCount> levels{};    // 2^(bits - 1)
};
[[nodiscard]] inline SoundProfileCoefficients soundProfileCoefficients(int rate) noexcept {
    SoundProfileCoefficients c;
    const double safeRate = std::max(rate, 8'000);
    for (std::size_t i = 0; i < soundProfileCount; ++i) {
        const auto p = soundProfileParameters(static_cast<SoundProfile>(i));
        c.holdStep[i] = p.holdHz > 0.0 && p.holdHz < safeRate ? static_cast<float>(p.holdHz / safeRate) : 0.0F;
        if (p.lowPassHz > 0.0) {
            const double hz = std::min(p.lowPassHz, 0.45 * safeRate);
            const double g = std::tan(std::numbers::pi * hz / safeRate);
            c.lowPass[i] = static_cast<float>(g / (1.0 + g));
        }
        c.levels[i] = p.bits > 0 ? static_cast<float>(1U << (p.bits - 1)) : 0.0F;
    }
    return c;
}

// Per-voice state; a new trigger starts from zero.
struct SoundProfileState {
    float phase = 1.0F; // >= 1 takes a new sample on the first frame
    std::array<float, 2> held{};
    std::array<float, 2> low{};
    std::array<float, 2> pre{}; // anti-alias low-pass before the hold
};

// Colours one stereo frame. Clean returns the input unchanged.
inline void applySoundProfile(SoundProfile profile, const SoundProfileCoefficients& c, SoundProfileState& state,
                              float& left, float& right) noexcept {
    if (profile == SoundProfile::Clean || profile >= SoundProfile::Count) {
        return;
    }
    const auto index = static_cast<std::size_t>(profile);
    const auto p = soundProfileParameters(profile);
    std::array<float, 2> x{left, right};
    if (p.drive > 0.0F) {
        // Rational soft clip with its bias offset removed, so silence stays silent.
        const auto clip = [](float v) {
            const float c2 = std::clamp(v, -3.0F, 3.0F);
            return c2 * (27.0F + c2 * c2) / (27.0F + 9.0F * c2 * c2);
        };
        const float offset = clip(p.drive * p.bias);
        for (auto& v : x) {
            v = (clip(p.drive * (v + p.bias)) - offset) / p.drive;
        }
    }
    const auto onePole = [&](std::array<float, 2>& memory) {
        for (std::size_t ch = 0; ch < 2; ++ch) {
            const float v = (x[ch] - memory[ch]) * c.lowPass[index];
            const float out = v + memory[ch];
            memory[ch] = out + v;
            if (!std::isfinite(memory[ch])) {
                memory[ch] = 0.0F;
            }
            x[ch] = out;
        }
    };
    if (p.antiAlias && c.lowPass[index] > 0.0F) {
        onePole(state.pre);
    }
    if (c.holdStep[index] > 0.0F) {
        state.phase += c.holdStep[index];
        if (state.phase >= 1.0F) {
            state.phase -= std::floor(state.phase);
            for (std::size_t ch = 0; ch < 2; ++ch) {
                float v = x[ch];
                if (c.levels[index] > 0.0F) {
                    v = std::clamp(std::round(v * c.levels[index]) / c.levels[index], -1.0F, 1.0F);
                }
                state.held[ch] = v;
            }
        }
        x = state.held;
    } else if (c.levels[index] > 0.0F) {
        for (auto& v : x) {
            v = std::clamp(std::round(v * c.levels[index]) / c.levels[index], -1.0F, 1.0F);
        }
    }
    if (c.lowPass[index] > 0.0F) {
        onePole(state.low);
    }
    left = x[0];
    right = x[1];
}

} // namespace pocket_lofi
