#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace pocket_lofi {
inline constexpr int minPadPitch = -24;
inline constexpr int maxPadPitch = 24;

// Playback positions are 32.32 fixed-point frames: integer frame in the high
// word, fraction in the low word. Fixed point keeps varispeed deterministic.
inline constexpr int pitchFractionBits = 32;
inline constexpr std::uint64_t unityPitchStep = std::uint64_t{1} << pitchFractionBits;

[[nodiscard]] constexpr bool validPadPitch(int semitones) noexcept {
    return semitones >= minPadPitch && semitones <= maxPadPitch;
}

// Ratio 2^(semitones / 12) per output frame. Clips are converted to the output
// rate before playback, so the sourceRate/outputRate factor of SAMPLER is already
// applied. The table holds round(2^(n / 12) * 2^32) for n = 0..11; octaves shift it.
[[nodiscard]] constexpr std::uint64_t pitchStep(int semitones) noexcept {
    constexpr std::array<std::uint64_t, 12> semitone{
        4294967296ULL, 4550359342ULL, 4820937788ULL, 5107605667ULL, 5411319705ULL, 5733093519ULL,
        6074001000ULL, 6435179895ULL, 6817835604ULL, 7223245206ULL, 7652761717ULL, 8107818609ULL};
    if (!validPadPitch(semitones)) {
        return unityPitchStep;
    }
    const int shifted = semitones - minPadPitch;     // 0..48, avoids negative modulo
    const int octave = shifted / 12 - 2;             // -2..2
    const auto step = semitone[static_cast<std::size_t>(shifted % 12)];
    return octave >= 0 ? step << octave : step >> -octave;
}

static_assert(pitchStep(0) == unityPitchStep && pitchStep(12) == unityPitchStep * 2 &&
              pitchStep(-12) == unityPitchStep / 2 && pitchStep(24) == unityPitchStep * 4 &&
              pitchStep(-24) == unityPitchStep / 4);
}
