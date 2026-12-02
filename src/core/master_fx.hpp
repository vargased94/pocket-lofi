#pragma once

#include "core/dj_fx.hpp"
#include "core/dusty_fx.hpp"
#include "core/space_fx.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <string_view>

// Master effects chain (FX-01..03, Hybrid FX in docs/engines/DSP.md):
// + delay -> + reverb -> vinyl -> tape -> wow/flutter -> + crackle + hiss ->
// bitcrusher -> resonant low-pass filter -> gain -> peak limiter -> clamp.
// Original implementation; the filter is a trapezoidal (TPT) state-variable
// filter, a published textbook topology. Prepare allocates the wow delay line;
// processing does no allocation, lock or I/O.
namespace pocket_lofi {

// Integer settings so the UI edits exact steps and main can publish them to
// audio as one lock-free word. Defaults leave the signal unchanged, bit for bit.
inline constexpr int minFxCutoff = 0;
inline constexpr int maxFxCutoff = 100; // 100 = filter off
inline constexpr int minFxResonance = 0;
inline constexpr int maxFxResonance = 100;
inline constexpr int minFxCrushBits = 2;
inline constexpr int maxFxCrushBits = 16; // 16 = no quantization
inline constexpr int minFxCrushRate = 1;  // 1 = no sample hold
inline constexpr int maxFxCrushRate = 32;
inline constexpr int minFxGainDb = -24;
inline constexpr int maxFxGainDb = 12;
inline constexpr int maxFxAmount = 100; // vinyl, crackle, tape, hiss, wow, delay, verb: 0 = off
inline constexpr int minFxDelayTime = 1;   // x 10 ms
inline constexpr int maxFxDelayTime = 100; // 1 s
inline constexpr int maxFxFeedback = 90;   // percent; below 100 so the loop always decays
// FX-05: delay sync divisions (in quarter notes; 0 = OFF, TIME is used), isolator
// bands (-24 dB = kill), DJFX modes (momentary, engaged while held).
inline constexpr std::array<double, 13> fxSyncBeats{0.0,   0.125, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.375, 0.5,
                                                     2.0 / 3.0, 0.75, 1.0, 1.5, 2.0, 4.0};
inline constexpr std::array<std::string_view, 13> fxSyncNames{"OFF",  "1/32", "1/16T", "1/16", "1/8T", "1/16D", "1/8",
                                                              "1/4T", "1/8D", "1/4",   "1/4D", "1/2",  "1BAR"};
inline constexpr int maxFxSync = 12;
inline constexpr int minFxIsolator = -24; // kill
inline constexpr int maxFxIsolator = 6;
enum class DjfxMode : std::uint8_t { Off, Stutter4, Stutter8, Stutter16, Stutter32, Reverse, TapeStop, HalfTime,
                                     Repeat4, Repeat8, Repeat16 };
inline constexpr std::array<std::string_view, 11> djfxNames{"OFF",      "STUT 1/4", "STUT 1/8",  "STUT 1/16",
                                                             "STUT 1/32", "REVERSE", "TAPE STOP", "HALF TIME",
                                                             "RPT 1/4",  "RPT 1/8",  "RPT 1/16"};
inline constexpr int maxFxDjfx = 10; // 6..10 added by ADR-038

enum class MasterFxParam : std::uint8_t {
    Cutoff, Resonance, CrushBits, CrushRate, GainDb, Vinyl, Crackle, Tape, Hiss, Wow,
    Delay, DelayTime, Feedback, Reverb, ReverbSize, DelaySync, IsoLow, IsoMid, IsoHigh, Djfx, Count
};
inline constexpr std::size_t masterFxParamCount = static_cast<std::size_t>(MasterFxParam::Count);

struct MasterFxSettings {
    int cutoff = maxFxCutoff;
    int resonance = minFxResonance;
    int crushBits = maxFxCrushBits;
    int crushRate = minFxCrushRate;
    int gainDb = 0;
    int vinyl = 0;
    int crackle = 0;
    int tape = 0;
    int hiss = 0;
    int wow = 0;
    int delay = 0;      // delay send level, 0 = off
    int delayTime = 25; // x 10 ms
    int feedback = 35;  // percent
    int reverb = 0;     // reverb send level, 0 = off
    int reverbSize = 50;
    int delaySync = 0; // index of fxSyncBeats
    int isoLow = 0;    // dB
    int isoMid = 0;
    int isoHigh = 0;
    int djfx = 0;      // DjfxMode
    friend bool operator==(const MasterFxSettings&, const MasterFxSettings&) = default;

    [[nodiscard]] static constexpr int minimum(MasterFxParam param) noexcept {
        switch (param) {
        case MasterFxParam::Cutoff: return minFxCutoff;
        case MasterFxParam::Resonance: return minFxResonance;
        case MasterFxParam::CrushBits: return minFxCrushBits;
        case MasterFxParam::CrushRate: return minFxCrushRate;
        case MasterFxParam::GainDb: return minFxGainDb;
        case MasterFxParam::DelayTime: return minFxDelayTime;
        case MasterFxParam::IsoLow:
        case MasterFxParam::IsoMid:
        case MasterFxParam::IsoHigh: return minFxIsolator;
        default: return 0;
        }
    }
    [[nodiscard]] static constexpr int maximum(MasterFxParam param) noexcept {
        switch (param) {
        case MasterFxParam::Cutoff: return maxFxCutoff;
        case MasterFxParam::Resonance: return maxFxResonance;
        case MasterFxParam::CrushBits: return maxFxCrushBits;
        case MasterFxParam::CrushRate: return maxFxCrushRate;
        case MasterFxParam::GainDb: return maxFxGainDb;
        case MasterFxParam::DelayTime: return maxFxDelayTime;
        case MasterFxParam::Feedback: return maxFxFeedback;
        case MasterFxParam::DelaySync: return maxFxSync;
        case MasterFxParam::IsoLow:
        case MasterFxParam::IsoMid:
        case MasterFxParam::IsoHigh: return maxFxIsolator;
        case MasterFxParam::Djfx: return maxFxDjfx;
        case MasterFxParam::Count: return 0;
        default: return maxFxAmount;
        }
    }
    [[nodiscard]] static constexpr int defaultValue(MasterFxParam param) noexcept {
        return MasterFxSettings{}.get(param);
    }
    [[nodiscard]] constexpr int get(MasterFxParam param) const noexcept {
        switch (param) {
        case MasterFxParam::Cutoff: return cutoff;
        case MasterFxParam::Resonance: return resonance;
        case MasterFxParam::CrushBits: return crushBits;
        case MasterFxParam::CrushRate: return crushRate;
        case MasterFxParam::GainDb: return gainDb;
        case MasterFxParam::Vinyl: return vinyl;
        case MasterFxParam::Crackle: return crackle;
        case MasterFxParam::Tape: return tape;
        case MasterFxParam::Hiss: return hiss;
        case MasterFxParam::Wow: return wow;
        case MasterFxParam::Delay: return delay;
        case MasterFxParam::DelayTime: return delayTime;
        case MasterFxParam::Feedback: return feedback;
        case MasterFxParam::Reverb: return reverb;
        case MasterFxParam::ReverbSize: return reverbSize;
        case MasterFxParam::DelaySync: return delaySync;
        case MasterFxParam::IsoLow: return isoLow;
        case MasterFxParam::IsoMid: return isoMid;
        case MasterFxParam::IsoHigh: return isoHigh;
        case MasterFxParam::Djfx: return djfx;
        case MasterFxParam::Count: break;
        }
        return 0;
    }
    // Rejects unknown parameters and out-of-range values without changing anything.
    [[nodiscard]] constexpr bool set(MasterFxParam param, int value) noexcept {
        if (param >= MasterFxParam::Count || value < minimum(param) || value > maximum(param)) {
            return false;
        }
        switch (param) {
        case MasterFxParam::Cutoff: cutoff = value; break;
        case MasterFxParam::Resonance: resonance = value; break;
        case MasterFxParam::CrushBits: crushBits = value; break;
        case MasterFxParam::CrushRate: crushRate = value; break;
        case MasterFxParam::GainDb: gainDb = value; break;
        case MasterFxParam::Vinyl: vinyl = value; break;
        case MasterFxParam::Crackle: crackle = value; break;
        case MasterFxParam::Tape: tape = value; break;
        case MasterFxParam::Hiss: hiss = value; break;
        case MasterFxParam::Wow: wow = value; break;
        case MasterFxParam::Delay: delay = value; break;
        case MasterFxParam::DelayTime: delayTime = value; break;
        case MasterFxParam::Feedback: feedback = value; break;
        case MasterFxParam::Reverb: reverb = value; break;
        case MasterFxParam::ReverbSize: reverbSize = value; break;
        case MasterFxParam::DelaySync: delaySync = value; break;
        case MasterFxParam::IsoLow: isoLow = value; break;
        case MasterFxParam::IsoMid: isoMid = value; break;
        case MasterFxParam::IsoHigh: isoHigh = value; break;
        case MasterFxParam::Djfx: djfx = value; break;
        case MasterFxParam::Count: break;
        }
        return true;
    }
    [[nodiscard]] constexpr bool valid() const noexcept {
        for (std::size_t i = 0; i < masterFxParamCount; ++i) {
            const auto param = static_cast<MasterFxParam>(i);
            if (get(param) < minimum(param) || get(param) > maximum(param)) {
                return false;
            }
        }
        return true;
    }
    [[nodiscard]] constexpr bool filterOn() const noexcept { return cutoff < maxFxCutoff; }
    [[nodiscard]] constexpr bool crusherOn() const noexcept {
        return crushBits < maxFxCrushBits || crushRate > minFxCrushRate;
    }

    // Two words, every field biased to start at zero. First: 0-6 cutoff,
    // 7-13 resonance, 14-17 bits - 2, 18-22 rate - 1, 23-28 gain + 24, then
    // 7 bits each for vinyl (29), crackle (36), tape (43), hiss (50), wow (57).
    // Second: 7 bits each for delay (0), time - 1 (7), feedback (14), reverb (21), size (28),
    // then sync (35, 4 bits), isolator low/mid/high + 24 (39/45/51, 6 bits each), DJFX (57, 4 bits
    // since ADR-038; 3 bits before, so older words still unpack).
    struct Words {
        std::uint64_t first = 0;
        std::uint64_t second = 0;
        friend bool operator==(const Words&, const Words&) = default;
    };
    [[nodiscard]] constexpr Words pack() const noexcept {
        const auto field = [](int value, int shift) {
            return static_cast<std::uint64_t>(static_cast<unsigned>(value)) << shift;
        };
        return {field(cutoff, 0) | field(resonance, 7) | field(crushBits - minFxCrushBits, 14) |
                    field(crushRate - minFxCrushRate, 18) | field(gainDb - minFxGainDb, 23) | field(vinyl, 29) |
                    field(crackle, 36) | field(tape, 43) | field(hiss, 50) | field(wow, 57),
                field(delay, 0) | field(delayTime - minFxDelayTime, 7) | field(feedback, 14) | field(reverb, 21) |
                    field(reverbSize, 28) | field(delaySync, 35) | field(isoLow - minFxIsolator, 39) |
                    field(isoMid - minFxIsolator, 45) | field(isoHigh - minFxIsolator, 51) | field(djfx, 57)};
    }
    // Fails on words with a field out of range, leaving out unchanged.
    [[nodiscard]] static constexpr bool unpack(Words words, MasterFxSettings& out) noexcept {
        const auto field = [](std::uint64_t word, int shift, int bits) {
            return static_cast<int>((word >> shift) & ((std::uint64_t{1} << bits) - 1));
        };
        const auto a = words.first;
        const auto b = words.second;
        if ((b >> 61) != 0) {
            return false; // unused bits must stay clear
        }
        const MasterFxSettings settings{field(a, 0, 7),
                                        field(a, 7, 7),
                                        field(a, 14, 4) + minFxCrushBits,
                                        field(a, 18, 5) + minFxCrushRate,
                                        field(a, 23, 6) + minFxGainDb,
                                        field(a, 29, 7),
                                        field(a, 36, 7),
                                        field(a, 43, 7),
                                        field(a, 50, 7),
                                        field(a, 57, 7),
                                        field(b, 0, 7),
                                        field(b, 7, 7) + minFxDelayTime,
                                        field(b, 14, 7),
                                        field(b, 21, 7),
                                        field(b, 28, 7),
                                        field(b, 35, 4),
                                        field(b, 39, 6) + minFxIsolator,
                                        field(b, 45, 6) + minFxIsolator,
                                        field(b, 51, 6) + minFxIsolator,
                                        field(b, 57, 4)};
        if (!settings.valid()) {
            return false;
        }
        out = settings;
        return true;
    }
};
static_assert(maxFxCutoff < 128 && maxFxResonance < 128 && maxFxCrushBits - minFxCrushBits < 16 &&
                  maxFxCrushRate - minFxCrushRate < 32 && maxFxGainDb - minFxGainDb < 64 && maxFxAmount < 128 &&
                  maxFxDelayTime - minFxDelayTime < 128 && maxFxFeedback < 128 && maxFxSync < 16 &&
                  maxFxIsolator - minFxIsolator < 64 && maxFxDjfx < 16,
              "Master FX settings must fit their packed fields.");

// Cutoff 0..99 maps exponentially to 20 Hz..~18.6 kHz (100 is off).
[[nodiscard]] inline double fxCutoffHz(int cutoff) noexcept {
    return 20.0 * std::pow(1000.0, static_cast<double>(std::clamp(cutoff, minFxCutoff, maxFxCutoff)) / 100.0);
}
// Resonance 0..100 maps exponentially to Q 0.707 (Butterworth)..~9.9.
[[nodiscard]] inline double fxResonanceQ(int resonance) noexcept {
    return 0.7071067811865476 *
           std::pow(14.0, static_cast<double>(std::clamp(resonance, minFxResonance, maxFxResonance)) / 100.0);
}
// Reverb size 0..100 maps exponentially to a decay (T60) of 0.3..4 s.
[[nodiscard]] inline float fxReverbSeconds(int size) noexcept {
    return static_cast<float>(0.3 * std::pow(4.0 / 0.3, static_cast<double>(std::clamp(size, 0, maxFxAmount)) / 100.0));
}
// Isolator band gain: -24 dB is a full kill, 0 dB exactly 1.
[[nodiscard]] inline float fxIsolatorGain(int db) noexcept {
    return db <= minFxIsolator ? 0.0F : db == 0 ? 1.0F : static_cast<float>(std::pow(10.0, db / 20.0));
}
[[nodiscard]] inline float fxGainLinear(int gainDb) noexcept {
    return gainDb == 0 ? 1.0F : static_cast<float>(std::pow(10.0, static_cast<double>(gainDb) / 20.0));
}

class MasterFx final {
public:
    static constexpr float ceiling = 1.0F;          // limiter ceiling, 0 dBFS
    static constexpr double rampSeconds = 0.010;    // parameter and bypass smoothing
    static constexpr double releaseSeconds = 0.100; // limiter release

    // Main thread, before audio starts: allocates the wow delay line. Fails on an
    // invalid rate or block. Keeps the noise seed.
    [[nodiscard]] bool prepare(int sampleRate, std::size_t maxBlock) {
        if (sampleRate < 8'000 || sampleRate > 384'000 || maxBlock == 0) {
            prepared_ = false;
            return false;
        }
        sampleRate_ = sampleRate;
        maxBlock_ = maxBlock;
        rampFrames_ = static_cast<std::uint32_t>(std::lround(rampSeconds * sampleRate));
        release_ = 1.0 - std::exp(-1.0 / (releaseSeconds * sampleRate));
        vinyl_.prepare(sampleRate);
        tape_.prepare(sampleRate);
        wow_.prepare(sampleRate);
        crackle_.prepare(sampleRate);
        hiss_.prepare(sampleRate);
        delay_.prepare(sampleRate);
        reverb_.prepare(sampleRate);
        isolator_.prepare(sampleRate);
        djfx_.prepare(sampleRate);
        prepared_ = true;
        settings_ = {};
        reset();
        return true;
    }
    // Clears every state, restarts the noise from its seed and jumps all ramps
    // to the current settings.
    void reset() noexcept {
        low_ = {};
        band_ = {};
        held_ = {};
        holdCounter_ = 0;
        envelope_ = 1.0;
        filterMix_.jump(settings_.filterOn() ? 1.0F : 0.0F);
        crushMix_.jump(settings_.crusherOn() ? 1.0F : 0.0F);
        gain_.jump(fxGainLinear(settings_.gainDb));
        g_.jump(filterG(settings_.filterOn() ? settings_.cutoff : maxFxCutoff - 1));
        k_.jump(static_cast<float>(1.0 / fxResonanceQ(settings_.resonance)));
        crushBits_ = settings_.crushBits;
        crushRate_ = settings_.crushRate;
        levels_ = quantizationLevels(crushBits_);
        noise_.seed(seed_);
        vinylControl_.reset(settings_.vinyl);
        tapeControl_.reset(settings_.tape);
        wowControl_.reset(settings_.wow);
        crackleControl_.reset(settings_.crackle);
        hissControl_.reset(settings_.hiss);
        delayControl_.reset(settings_.delay);
        reverbControl_.reset(settings_.reverb);
        delay_.setTime(delayMilliseconds(), false);
        isoLow_.jump(fxIsolatorGain(settings_.isoLow));
        isoMid_.jump(fxIsolatorGain(settings_.isoMid));
        isoHigh_.jump(fxIsolatorGain(settings_.isoHigh));
        isoMix_.jump(isolatorOn() ? 1.0F : 0.0F);
        isolator_.clear();
        djfx_.clear();
        delay_.jumpFeedback(static_cast<float>(settings_.feedback) / 100.0F);
        reverbSize_.jump(fxReverbSeconds(settings_.reverbSize));
        reverb_.refresh(reverbSize_.current());
        vinyl_.clear();
        tape_.clear();
        wow_.clear();
        crackle_.clear();
        hiss_.clear();
        delay_.clear();
        reverb_.clear();
    }
    // Tempo of the playing pattern (FX-05): sets synced delay times and stutter
    // lengths. Audio thread; cheap when unchanged.
    void setTempo(int bpm) noexcept {
        bpm = std::clamp(bpm, 30, 300);
        if (bpm == tempo_) {
            return;
        }
        tempo_ = bpm;
        if (prepared_ && settings_.delaySync != 0) {
            delay_.setTime(delayMilliseconds(), !delayControl_.idle());
        }
    }
    [[nodiscard]] int tempo() const noexcept { return tempo_; }
    // Momentary DJFX (FX-05): engaged while held, if a DJFX mode is chosen.
    void setMomentary(bool held) noexcept {
        if (prepared_) {
            djfx_.engage(held && settings_.djfx != 0, settings_.djfx, tempo_, sinceBeat_);
        }
    }
    // Frames since the latest beat line of the transport, 0 when stopped (ADR-038):
    // the repeat modes start their loop on the grid. Audio thread, per block.
    void setBeatPhase(std::uint64_t framesSinceBeat) noexcept { sinceBeat_ = framesSinceBeat; }
    // Noise seed for crackle and hiss; applied now and by every reset.
    void setSeed(std::uint32_t seed) noexcept {
        seed_ = seed;
        noise_.seed(seed);
    }
    // Audio thread (or before start). Out-of-range values are rejected unchanged.
    [[nodiscard]] bool setParameter(MasterFxParam param, int value) noexcept {
        auto next = settings_;
        if (!prepared_ || !next.set(param, value)) {
            return false;
        }
        settings_ = next;
        retarget();
        return true;
    }
    [[nodiscard]] bool apply(const MasterFxSettings& settings) noexcept {
        if (!prepared_ || !settings.valid()) {
            return false;
        }
        settings_ = settings;
        retarget();
        return true;
    }
    [[nodiscard]] const MasterFxSettings& settings() const noexcept { return settings_; }
    [[nodiscard]] bool prepared() const noexcept { return prepared_; }
    [[nodiscard]] int sampleRate() const noexcept { return sampleRate_; }
    [[nodiscard]] std::size_t maxBlock() const noexcept { return maxBlock_; }
    // Only wow/flutter delays the signal, by the centre of its delay line.
    [[nodiscard]] std::uint32_t latencyFrames() const noexcept {
        return prepared_ && !wowControl_.idle() ? wow_.latencyFrames() : 0;
    }
    // Lowest limiter gain since the last call (1 = it did not act), for the meter.
    [[nodiscard]] float takeLowestEnvelope() noexcept {
        const float lowest = lowestEnvelope_;
        lowestEnvelope_ = 1.0F;
        return lowest;
    }
    // True while any stage can change the signal (including fades towards bypass).
    [[nodiscard]] bool active() const noexcept {
        return filterMix_.current() != 0.0F || !filterMix_.settled() || crushMix_.current() != 0.0F ||
               !crushMix_.settled() || gain_.current() != 1.0F || !gain_.settled() || envelope_ != 1.0 ||
               !vinylControl_.idle() || !tapeControl_.idle() || !wowControl_.idle() ||
               !crackleControl_.idle() || !hissControl_.idle() || !delayControl_.idle() ||
               !reverbControl_.idle() || isolating() || !djfx_.idle();
    }

    // Processes frames in place. left/right advance by stride (2 for interleaved
    // stereo). No allocation, lock or I/O; any block size gives the same output.
    void process(float* left, float* right, std::size_t frames, std::size_t stride = 1) noexcept {
        if (!prepared_ || left == nullptr || right == nullptr || stride == 0) {
            return;
        }
        for (std::size_t i = 0; i < frames; ++i) {
            float& l = left[i * stride];
            float& r = right[i * stride];
            StereoFrame x{std::isfinite(l) ? l : 0.0F, std::isfinite(r) ? r : 0.0F};

            if (settings_.djfx != 0 || !djfx_.idle()) {
                x = djfx_.process(x);
            }
            processSpace(x);
            processDusty(x);

            const float crush = crushMix_.next();
            if (crush != 0.0F) {
                if (holdCounter_ == 0) {
                    held_[0] = quantize(x[0]);
                    held_[1] = quantize(x[1]);
                }
                holdCounter_ = holdCounter_ + 1 >= crushRate_ ? 0 : holdCounter_ + 1;
                crossfade(x, held_, crush);
            } else if (crushMix_.settled()) {
                holdCounter_ = 0;
            }

            const float filter = filterMix_.next();
            const float g = g_.next();
            const float k = k_.next();
            if (filter != 0.0F) {
                // Trapezoidal SVF, low-pass output. Stable for any g > 0, k > 0.
                const float a1 = 1.0F / (1.0F + g * (g + k));
                const float a2 = g * a1;
                const float a3 = g * a2;
                StereoFrame wet{};
                for (std::size_t c = 0; c < 2; ++c) {
                    const float v3 = x[c] - low_[c];
                    const float v1 = a1 * band_[c] + a2 * v3;
                    const float v2 = low_[c] + a2 * band_[c] + a3 * v3;
                    band_[c] = 2.0F * v1 - band_[c];
                    low_[c] = 2.0F * v2 - low_[c];
                    if (!std::isfinite(band_[c]) || !std::isfinite(low_[c])) {
                        band_[c] = low_[c] = 0.0F;
                    }
                    wet[c] = v2;
                }
                crossfade(x, wet, filter);
            } else if (filterMix_.settled()) {
                low_ = {};
                band_ = {};
            }

            // Isolator (FX-05): skipped while every band sits at exactly 0 dB.
            const float lowGain = isoLow_.next();
            const float midGain = isoMid_.next();
            const float highGain = isoHigh_.next();
            const float isoMix = isoMix_.next();
            if (isolating()) {
                // Cross-fade with the dry signal: the LR4 sum is phase-shifted.
                const auto wet = isolator_.process(x, lowGain, midGain, highGain);
                crossfade(x, wet, isoMix);
                isolatorCleared_ = false;
            } else if (!isolatorCleared_) {
                isolator_.clear();
                isolatorCleared_ = true;
            }

            const float gain = gain_.next();
            if (gain != 1.0F) {
                x[0] *= gain;
                x[1] *= gain;
            }

            // Peak limiter: instant attack (no overshoot), exponential release. The
            // envelope is a double: in float the release step near 1 falls below the
            // rounding step, the gain stalls at ~0.9986 and never returns to exactly 1.
            const float peak = std::max(std::fabs(x[0]), std::fabs(x[1]));
            const double wanted = peak > ceiling ? static_cast<double>(ceiling) / peak : 1.0;
            if (wanted < envelope_) {
                envelope_ = wanted;
            } else if (envelope_ != 1.0) {
                envelope_ += (wanted - envelope_) * release_;
                if (envelope_ > 0.999999) {
                    envelope_ = 1.0;
                }
                envelope_ = std::min(envelope_, wanted);
            }
            if (envelope_ != 1.0) {
                const auto gainReduction = static_cast<float>(envelope_);
                x[0] *= gainReduction;
                x[1] *= gainReduction;
                lowestEnvelope_ = std::min(lowestEnvelope_, gainReduction);
            }
            l = std::clamp(x[0], -ceiling, ceiling);
            r = std::clamp(x[1], -ceiling, ceiling);
        }
    }

private:
    [[nodiscard]] int delayMilliseconds() const noexcept {
        if (settings_.delaySync <= 0 || settings_.delaySync > maxFxSync) {
            return settings_.delayTime * 10;
        }
        const double ms = fxSyncBeats[static_cast<std::size_t>(settings_.delaySync)] * 60'000.0 / tempo_;
        return static_cast<int>(std::clamp(std::lround(ms), 10L, 1'000L)); // the line holds one second
    }
    [[nodiscard]] bool isolatorOn() const noexcept {
        return settings_.isoLow != 0 || settings_.isoMid != 0 || settings_.isoHigh != 0;
    }
    [[nodiscard]] bool isolating() const noexcept {
        return isoMix_.current() != 0.0F || !isoMix_.settled();
    }
    // Delay and reverb are sends: their wet signal is added to the dry one at the
    // send level, so a send of zero leaves the dry signal untouched. The on/off
    // fade scales both what enters and what returns, so echoes and tails neither
    // start nor stop with a click. The delay feeds the reverb.
    void processSpace(StereoFrame& x) noexcept {
        delayControl_.tick();
        if (!delayControl_.idle()) {
            const float fade = delayControl_.mix();
            const auto echo = delay_.process({x[0] * fade, x[1] * fade});
            const float level = fade * delayControl_.amount();
            x[0] += echo[0] * level;
            x[1] += echo[1] * level;
            delayCleared_ = false;
        } else if (!delayCleared_) {
            delay_.clear();
            delayCleared_ = true;
        }
        reverbSize_.next();
        if (reverbControl_.tick()) {
            reverb_.refresh(reverbSize_.current());
        }
        if (!reverbControl_.idle()) {
            const float fade = reverbControl_.mix();
            const auto wet = reverb_.process({x[0] * fade, x[1] * fade});
            const float level = fade * reverbControl_.amount();
            x[0] += wet[0] * level;
            x[1] += wet[1] * level;
            reverbCleared_ = false;
        } else if (!reverbCleared_) {
            reverb_.clear();
            reverbCleared_ = true;
        }
    }
    // Vinyl, tape and wow are faded in and out; crackle and hiss are added at
    // their (faded) level. An idle stage is skipped and cleared once.
    void processDusty(StereoFrame& x) noexcept {
        if (vinylControl_.tick()) {
            vinyl_.refresh(vinylControl_.amount());
        }
        if (!vinylControl_.idle()) {
            crossfade(x, vinyl_.process(x), vinylControl_.mix());
            vinylCleared_ = false;
        } else if (!vinylCleared_) {
            vinyl_.clear();
            vinylCleared_ = true;
        }
        if (tapeControl_.tick()) {
            tape_.refresh(tapeControl_.amount());
        }
        if (!tapeControl_.idle()) {
            crossfade(x, tape_.process(x), tapeControl_.mix());
            tapeCleared_ = false;
        } else if (!tapeCleared_) {
            tape_.clear();
            tapeCleared_ = true;
        }
        if (wowControl_.tick()) {
            wow_.refresh(wowControl_.amount());
        }
        if (!wowControl_.idle()) {
            crossfade(x, wow_.process(x), wowControl_.mix());
            wowCleared_ = false;
        } else if (!wowCleared_) {
            wow_.clear();
            wowCleared_ = true;
        }
        if (crackleControl_.tick()) {
            crackle_.refresh(crackleControl_.amount());
        }
        if (!crackleControl_.idle()) {
            const auto added = crackle_.process(noise_);
            x[0] += added[0] * crackleControl_.mix();
            x[1] += added[1] * crackleControl_.mix();
            crackleCleared_ = false;
        } else if (!crackleCleared_) {
            crackle_.clear();
            crackleCleared_ = true;
        }
        if (hissControl_.tick()) {
            hiss_.refresh(hissControl_.amount());
        }
        if (!hissControl_.idle()) {
            const auto added = hiss_.process(noise_);
            x[0] += added[0] * hissControl_.mix();
            x[1] += added[1] * hissControl_.mix();
            hissCleared_ = false;
        } else if (!hissCleared_) {
            hiss_.clear();
            hissCleared_ = true;
        }
    }
    [[nodiscard]] float filterG(int cutoff) const noexcept {
        const double nyquistSafe = 0.45 * static_cast<double>(sampleRate_);
        const double hz = std::min(fxCutoffHz(cutoff), nyquistSafe);
        return static_cast<float>(std::tan(std::numbers::pi * hz / static_cast<double>(sampleRate_)));
    }
    [[nodiscard]] static float quantizationLevels(int bits) noexcept {
        return static_cast<float>(std::uint32_t{1} << (std::clamp(bits, minFxCrushBits, maxFxCrushBits) - 1));
    }
    [[nodiscard]] float quantize(float x) const noexcept {
        if (crushBits_ >= maxFxCrushBits) {
            return x;
        }
        return std::clamp(std::round(x * levels_) / levels_, -1.0F, 1.0F);
    }
    void retarget() noexcept {
        filterMix_.setTarget(settings_.filterOn() ? 1.0F : 0.0F, rampFrames_);
        crushMix_.setTarget(settings_.crusherOn() ? 1.0F : 0.0F, rampFrames_);
        gain_.setTarget(fxGainLinear(settings_.gainDb), rampFrames_);
        // While the filter fades out, its cutoff stays where it was.
        if (settings_.filterOn()) {
            g_.setTarget(filterG(settings_.cutoff), filterMix_.current() == 0.0F ? 0 : rampFrames_);
        }
        k_.setTarget(static_cast<float>(1.0 / fxResonanceQ(settings_.resonance)), rampFrames_);
        if (settings_.crusherOn()) {
            crushBits_ = settings_.crushBits;
            crushRate_ = settings_.crushRate;
            levels_ = quantizationLevels(crushBits_);
        }
        vinylControl_.set(settings_.vinyl, rampFrames_);
        tapeControl_.set(settings_.tape, rampFrames_);
        wowControl_.set(settings_.wow, rampFrames_);
        crackleControl_.set(settings_.crackle, rampFrames_);
        hissControl_.set(settings_.hiss, rampFrames_);
        // Time and size glide only while their stage sounds.
        delay_.setTime(delayMilliseconds(), !delayControl_.idle());
        isoLow_.setTarget(fxIsolatorGain(settings_.isoLow), rampFrames_);
        isoMid_.setTarget(fxIsolatorGain(settings_.isoMid), rampFrames_);
        isoHigh_.setTarget(fxIsolatorGain(settings_.isoHigh), rampFrames_);
        isoMix_.setTarget(isolatorOn() ? 1.0F : 0.0F, rampFrames_);
        if (settings_.djfx == 0) {
            djfx_.engage(false, 0, tempo_);
        }
        delay_.setFeedback(static_cast<float>(settings_.feedback) / 100.0F, rampFrames_);
        reverbSize_.setTarget(fxReverbSeconds(settings_.reverbSize), reverbControl_.idle() ? 0 : rampFrames_);
        delayControl_.set(settings_.delay, rampFrames_);
        reverbControl_.set(settings_.reverb, rampFrames_);
    }

    MasterFxSettings settings_{};
    std::uint64_t sinceBeat_ = 0;
    int sampleRate_ = 0;
    std::size_t maxBlock_ = 0;
    std::uint32_t rampFrames_ = 0;
    double release_ = 0.0;
    bool prepared_ = false;
    LinearRamp filterMix_{};
    LinearRamp crushMix_{};
    LinearRamp gain_{};
    LinearRamp g_{};
    LinearRamp k_{};
    // The crusher keeps its last active bits and rate while it fades out.
    int crushBits_ = maxFxCrushBits;
    int crushRate_ = minFxCrushRate;
    float levels_ = 0.0F;
    StereoFrame low_{};
    StereoFrame band_{};
    StereoFrame held_{};
    int holdCounter_ = 0;
    double envelope_ = 1.0;
    float lowestEnvelope_ = 1.0F;
    std::uint32_t seed_ = NoiseSource::defaultSeed;
    NoiseSource noise_{};
    StageControl vinylControl_{};
    StageControl tapeControl_{};
    StageControl wowControl_{};
    StageControl crackleControl_{};
    StageControl hissControl_{};
    VinylStage vinyl_{};
    TapeStage tape_{};
    WowStage wow_{};
    CrackleStage crackle_{};
    HissStage hiss_{};
    StageControl delayControl_{};
    StageControl reverbControl_{};
    LinearRamp reverbSize_{};
    DelayStage delay_{};
    ReverbStage reverb_{};
    bool delayCleared_ = true;
    bool reverbCleared_ = true;
    IsolatorStage isolator_{};
    LinearRamp isoLow_{1.0F};
    LinearRamp isoMid_{1.0F};
    LinearRamp isoHigh_{1.0F};
    LinearRamp isoMix_{0.0F};
    bool isolatorCleared_ = true;
    DjfxStage djfx_{};
    int tempo_ = 85;
    bool vinylCleared_ = true;
    bool tapeCleared_ = true;
    bool wowCleared_ = true;
    bool crackleCleared_ = true;
    bool hissCleared_ = true;
};

} // namespace pocket_lofi
