#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

// Transient detection for auto-chop (ADR-038). Original design: the energy of
// 5 ms hops is compared with the mean of the four hops before it; a rise of at
// least 6 dB above a -50 dBFS floor that is a local maximum is an attack. Attacks
// closer than 60 ms keep the stronger one, and only the strongest maxOnsets are
// kept, in time order. Each position is refined back to where the signal first
// reaches a quarter of the attack hop's peak. Main thread; no allocation.
namespace pocket_lofi {

inline constexpr std::size_t maxOnsets = 15; // slices 2..16 of a 16-pad chop

struct OnsetList {
    std::array<std::uint32_t, maxOnsets> frames{};
    std::size_t count = 0;
};

// samples: interleaved stereo float. Onsets are output frames in (start, end),
// at least minGap after start, where the first slice already begins.
[[nodiscard]] inline OnsetList detectOnsets(std::span<const float> samples, std::uint32_t start, std::uint32_t end,
                                            std::uint32_t rate, std::size_t limit = maxOnsets) noexcept {
    OnsetList result;
    const auto frames = static_cast<std::uint32_t>(samples.size() / 2);
    end = std::min(end, frames);
    limit = std::min(limit, maxOnsets);
    if (rate == 0 || start >= end || limit == 0) {
        return result;
    }
    const std::uint32_t hop = std::max<std::uint32_t>(rate / 200, 16); // 5 ms
    const std::uint32_t minGap = rate * 6 / 100;                      // 60 ms
    constexpr double floorEnergy = 1e-5;                              // -50 dBFS mean square
    constexpr double riseRatio = 4.0;                                 // +6 dB
    constexpr std::size_t history = 4;
    const auto mono = [&](std::uint32_t frame) {
        return 0.5F * (samples[static_cast<std::size_t>(frame) * 2] + samples[static_cast<std::size_t>(frame) * 2 + 1]);
    };
    const auto energy = [&](std::uint32_t first) {
        const auto last = std::min(first + hop, end);
        double sum = 0.0;
        for (auto frame = first; frame < last; ++frame) {
            const double value = mono(frame);
            sum += value * value;
        }
        return last > first ? sum / (last - first) : 0.0;
    };
    // Candidates kept sorted by strength (strongest first), bounded.
    struct Candidate {
        std::uint32_t frame = 0;
        double strength = 0.0;
    };
    std::array<Candidate, maxOnsets> best{};
    std::size_t kept = 0;
    const auto keep = [&](Candidate candidate) {
        // Within minGap of kept onsets: the candidate replaces them only if it is
        // stronger than all of them.
        const auto near = [&](std::size_t i) {
            const auto distance = candidate.frame > best[i].frame ? candidate.frame - best[i].frame
                                                                  : best[i].frame - candidate.frame;
            return distance < minGap;
        };
        for (std::size_t i = 0; i < kept; ++i) {
            if (near(i) && candidate.strength <= best[i].strength) {
                return;
            }
        }
        std::size_t remaining = 0;
        for (std::size_t i = 0; i < kept; ++i) {
            if (!near(i)) {
                best[remaining++] = best[i];
            }
        }
        kept = remaining;
        std::size_t position = kept;
        while (position > 0 && best[position - 1].strength < candidate.strength) {
            --position;
        }
        if (position >= limit) {
            return;
        }
        const auto last = std::min(kept, limit - 1);
        for (auto j = last; j > position; --j) {
            best[j] = best[j - 1];
        }
        best[position] = candidate;
        kept = std::min(kept + 1, limit);
    };

    std::array<double, history> previous{};
    std::size_t seen = 0;
    double rise = 0.0;     // detection value of the previous hop
    double riseBefore = 0.0;
    std::uint32_t risingHop = 0;
    for (std::uint32_t first = start;; first += hop) {
        const bool done = first >= end;
        const double e = done ? 0.0 : energy(first);
        double mean = 0.0;
        for (std::size_t i = 0; i < std::min(seen, history); ++i) {
            mean += previous[i];
        }
        mean = seen == 0 ? 0.0 : mean / static_cast<double>(std::min(seen, history));
        const double current = !done && e > floorEnergy && seen >= 1 && e >= riseRatio * mean
                                   ? std::log10((e + 1e-12) / (mean + 1e-12))
                                   : 0.0;
        // The previous hop is an attack if it rose and is a local maximum.
        if (rise > 0.0 && rise >= riseBefore && rise >= current) {
            float peak = 0.0F;
            const auto hopEnd = std::min(risingHop + hop, end);
            for (auto frame = risingHop; frame < hopEnd; ++frame) {
                peak = std::max(peak, std::fabs(mono(frame)));
            }
            auto onset = risingHop;
            const auto searchFrom = risingHop > start + hop ? risingHop - hop : start;
            for (auto frame = searchFrom; frame < hopEnd; ++frame) {
                if (std::fabs(mono(frame)) >= 0.25F * peak) {
                    onset = frame;
                    break;
                }
            }
            if (onset >= start + minGap && onset < end) {
                keep({onset, rise});
            }
        }
        if (done) {
            break;
        }
        riseBefore = rise;
        rise = current;
        risingHop = first;
        previous[seen % history] = e;
        ++seen;
    }
    for (std::size_t i = 0; i < kept; ++i) {
        result.frames[i] = best[i].frame;
    }
    result.count = kept;
    std::sort(result.frames.begin(), result.frames.begin() + static_cast<std::ptrdiff_t>(kept));
    return result;
}

} // namespace pocket_lofi
