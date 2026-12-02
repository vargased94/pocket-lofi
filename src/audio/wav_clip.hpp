#pragma once

#include "core/linear_ramp.hpp"
#include "core/master_fx.hpp"
#include "core/mixer.hpp"
#include "core/perform_bank.hpp"
#include "core/pitch.hpp"
#include "core/sample_region.hpp"
#include "core/sequencer.hpp"
#include "core/sound_profile.hpp"

#include <SDL.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pocket_lofi::audio {

struct WaveformColumn {
    float minimum = 0;
    float maximum = 0;
    friend bool operator==(const WaveformColumn&, const WaveformColumn&) = default;
};

class WavClip final {
public:
    // Integer PCM WAV, 16 or 24 bit (ADR-036), mono or stereo, 8 to 192 kHz, up to
    // maxWavSeconds. Converted to float32 stereo at outputRate.
    [[nodiscard]] bool loadPcm16(std::span<const Uint8> wavBytes, int outputRate) noexcept;
    [[nodiscard]] bool loadPcm16File(const char* path, int outputRate) noexcept;
    void render(float* interleaved, std::size_t frames, std::size_t& cursor) const noexcept;

    // Called on the main thread using a prepared immutable clip.
    void summarize(std::span<WaveformColumn> columns) const noexcept;
    // Summarizes output frames [region.start, region.end); an invalid region clears the columns.
    void summarize(std::span<WaveformColumn> columns, SampleRegion region) const noexcept;

    [[nodiscard]] std::size_t frames() const noexcept { return samples_.size() / 2; }
    // Frames and rate of the decoded WAV before conversion. Regions are stored in these frames.
    [[nodiscard]] std::uint32_t sourceFrames() const noexcept { return sourceFrames_; }
    [[nodiscard]] std::uint32_t sourceRate() const noexcept { return sourceRate_; }
    [[nodiscard]] std::size_t bytes() const noexcept { return samples_.capacity() * sizeof(float); }
    [[nodiscard]] bool ready() const noexcept { return !samples_.empty(); }
    // Interleaved float32 stereo at the output rate (main thread analysis, ADR-038).
    [[nodiscard]] std::span<const float> samples() const noexcept { return samples_; }

private:
    friend class PadVoices;
    // Immutable after preparation while published to audio.
    std::vector<float> samples_;
    std::uint32_t sourceFrames_ = 0;
    std::uint32_t sourceRate_ = 0;
};

// Borrowed view used by audio. Start and end are output frames of the clip;
// step is the 32.32 fixed-point advance per output frame (pitchStep).
inline constexpr std::uint8_t maxChokeGroup = 16;
// Gate releases, chokes and the panic fade out linearly over this many frames
// (2 ms at 48 kHz) instead of cutting the waveform (ADR-022).
inline constexpr std::uint32_t releaseFadeFrames = 96;

struct PadView {
    const WavClip* clip = nullptr;
    std::size_t start = 0;
    std::size_t end = 0;
    std::uint64_t step = unityPitchStep;
    bool reverse = false;
    bool loop = false;
    bool gate = false;
    std::uint8_t choke = 0; // 0 = off, 1..maxChokeGroup
    SoundProfile profile = SoundProfile::Clean; // PR-01
    friend bool operator==(const PadView&, const PadView&) = default;
};

class PadVoices final {
public:
    static constexpr std::size_t count = performPadCount;
    using Views = std::array<PadView, count>;
    // Resets voices whose clip, region, pitch or mode changed, and the preview if its pad changed.
    void retireChanged(const Views& oldViews, const Views& newViews) noexcept;

    // Plays output frames [start, end) of the pad clip at the given step, reversed
    // and/or looped. A looped preview runs until stopped. Invalid requests stop the preview.
    void startPreview(std::size_t pad, std::size_t start, std::size_t end, const Views& views,
                      std::uint64_t step = unityPitchStep, bool reverse = false, bool loop = false,
                      SoundProfile profile = SoundProfile::Clean) noexcept;
    void stopPreview() noexcept { preview_ = {}; }
    [[nodiscard]] bool previewActive() const noexcept { return preview_.active; }
    [[nodiscard]] bool voiceActive(std::size_t pad) const noexcept { return pad < count && voices_[pad].active; }
    // Current ducking envelope, 0..1 (ADR-039).
    [[nodiscard]] float duckLevel() const noexcept { return duckLevel_; }

    // Starts a pad from its region start after fading out the other voices of its
    // choke group. A looped one-shot pad that is already playing stops instead, so
    // the same pad toggles the loop. A gated pad restarts.
    // Sequencer hits pass toggleLoop = false so a looped pad restarts on every step.
    // Velocity scales the voice linearly: 100 is the unchanged level, 127 is +2.1 dB.
    void trigger(std::size_t pad, std::uint32_t id, const Views& views, bool toggleLoop = true,
                 std::uint8_t velocity = defaultVelocity) noexcept;
    // Fades out a gated pad if its voice still belongs to this trigger; one-shot pads ignore it.
    void release(std::size_t pad, std::uint32_t id, const Views& views) noexcept;
    // Fades out every voice and the preview.
    void panic() noexcept;
    // Mixer channels (MX-01): each pad's left/right gain glides to its new value
    // over rampFrames while it plays and jumps while it is silent. The low cut
    // (ADR-031) is a 12 dB/oct high-pass before the gains; switching it fades,
    // its frequency glides. The preview is not mixed (MIXER.md). Audio thread only;
    // no allocation.
    void setMixer(const MixerSettings& settings, std::uint32_t rampFrames, int sampleRate = 48'000) noexcept;
    // Per-pad meter (MT-02): the largest contribution of each pad since the last call.
    void takePadPeaks(std::array<float, count>& out) noexcept {
        out = padPeaks_;
        padPeaks_ = {};
    }
    [[nodiscard]] ChannelGains channelGain(std::size_t pad) const noexcept {
        return pad < count ? ChannelGains{gains_[pad].left.current(), gains_[pad].right.current()} : ChannelGains{};
    }

    // Triggers in the mask use identifier 0 and are applied before rendering.
    void render(float* output, std::size_t frames, std::uint64_t triggers,
                const Views& views, const WavClip& fallback) noexcept;

private:
    // Positions are 32.32 fixed-point frames relative to the region start, in
    // playback order (reverse counts from end - 1). A non-zero fade counts the
    // remaining frames of a release fade.
    struct Voice {
        std::uint64_t position = 0;
        std::uint32_t trigger = 0;
        std::uint32_t fade = 0;
        bool active = false;
        float level = 1.0F; // velocity / 100
        SoundProfileState profile{};
    };
    struct Preview {
        std::size_t pad = 0;
        std::uint64_t position = 0;
        std::size_t start = 0;
        std::size_t end = 0;
        std::uint64_t step = unityPitchStep;
        bool reverse = false;
        bool loop = false;
        std::uint32_t fade = 0;
        bool active = false;
        SoundProfile profile = SoundProfile::Clean;
        SoundProfileState profileState{};
    };
    struct Gain {
        LinearRamp left{1.0F};
        LinearRamp right{1.0F};
        // Low cut: wet mix (0 = off) and the SVF coefficient g = tan(pi fc / rate).
        LinearRamp cutMix{0.0F};
        LinearRamp cutG{0.0F};
        std::array<float, 2> band{};
        std::array<float, 2> low{};
    };
    std::array<Voice, count> voices_{};
    std::array<Gain, count> gains_{};
    std::array<float, count> padPeaks_{};
    // Buses (ADR-033): routing per pad, fixed scratch per bus and processing state.
    static constexpr std::size_t busBlockFrames = 256;
    struct BusState {
        LinearRamp gain{1.0F};
        LinearRamp filterMix{0.0F};
        LinearRamp g{0.0F};
        LinearRamp driveMix{0.0F};
        float driveGain = 1.0F;
        std::array<float, 2> band{};
        std::array<float, 2> low{};
    };
    std::array<std::uint8_t, count> padBus_{};
    bool busesInUse_ = false;
    std::array<BusState, mixerBusCount> busStates_{};
    std::array<std::array<float, busBlockFrames * 2>, mixerBusCount> busBuffers_{};
    // Sidechain ducking (ADR-039): the key pad's triggers drive one envelope
    // (linear 2 ms attack to 1, linear release to 0) that lowers each bus by its depth.
    int duckKey_ = noDuckKey;
    std::array<float, mixerBusCount> duckDepth_{};
    float duckLevel_ = 0.0F;
    std::uint32_t duckAttackLeft_ = 0;
    std::uint32_t duckAttackFrames_ = 96;
    float duckReleaseStep_ = 1.0F / 9600.0F;
    void renderBlock(float* output, std::size_t frames, const Views& views, const WavClip& fallback) noexcept;
    void processBuses(float* output, std::size_t frames) noexcept;
    [[nodiscard]] bool busesRinging() const noexcept;
    SoundProfileCoefficients profileCoefficients_ = soundProfileCoefficients(48'000);
    Preview preview_{};
};

inline constexpr int performWaveformColumns = 148;
using PerformWaveform = std::array<WaveformColumn, performWaveformColumns>;

struct PerformAsset {
    std::string name;
    std::vector<Uint8> wav;
    WavClip clip;
    PerformWaveform waveform{};
};

// Renders one block with the sequencer: voices are rendered up to each event's
// frame, then the event triggers, so hits land on their exact frame in the block.
// Triggers from main were applied before. No allocation, lock or I/O.
// liveUntil, if given, skips a pad's sequencer hits before that absolute frame
// (a hit just recorded live and quantized forward).
// next, if given while playing, is a pattern queued for the next bar: the current
// pattern plays up to the bar line and next starts on it, inside the block.
// Returns true when that switch happened in this block.
bool renderSequenced(PadVoices& voices, SequencerClock& clock, const Pattern& pattern, float* output,
                     std::size_t frames, const PadVoices::Views& views, const WavClip& fallback,
                     const std::array<std::uint64_t, performPadCount>* liveUntil = nullptr,
                     const Pattern* next = nullptr) noexcept;

// One pad of a kit. Pads created in Chop share the immutable asset of their
// source pad and play only their region, so the WAV is neither copied nor changed.
struct KitPad {
    std::shared_ptr<const PerformAsset> asset;
    SampleRegion region{};                                // Source frames of asset.
    std::shared_ptr<const PerformWaveform> regionWaveform; // Null for whole-clip pads.
    std::int8_t pitch = 0;                                 // Semitones, minPadPitch..maxPadPitch.
    bool reverse = false;
    bool loop = false;
    bool gate = false;
    std::uint8_t choke = 0; // 0 = off, 1..maxChokeGroup
    SoundProfile profile = SoundProfile::Clean;
    std::uint8_t color = 0; // Perform colour tag 0..maxPadColor (ADR-039); display only

    explicit operator bool() const noexcept { return asset != nullptr; }
    [[nodiscard]] bool wholeClip() const noexcept;
    [[nodiscard]] const PerformWaveform& waveform() const noexcept {
        return regionWaveform ? *regionWaveform : asset->waveform;
    }
};

using KitAssets = std::array<KitPad, performPadCount>;
// WAV import limits (ADR-035): up to 30 s at any rate, mono or stereo. The file
// limit covers 30 s of stereo PCM16 at 96 kHz; at 192 kHz it binds first
// (about 16 s). The converted clip (float32 stereo at the output rate) holds
// 30 s at 48 kHz.
inline constexpr std::uint64_t maxWavSeconds = 30;
inline constexpr std::size_t maxWavFileBytes = 12U * 1024U * 1024U;
inline constexpr std::size_t maxConvertedClipBytes = 12U * 1024U * 1024U;
inline constexpr std::size_t maxPerformKitBytes = 120U * 1024U * 1024U;
// Counts each shared asset once.
[[nodiscard]] std::size_t kitBytes(const KitAssets& kit) noexcept;
[[nodiscard]] KitPad wholePad(std::shared_ptr<const PerformAsset> asset) noexcept;
// Main thread only: validates the source region and prepares its waveform.
[[nodiscard]] std::optional<KitPad> regionPad(std::shared_ptr<const PerformAsset> asset,
                                              SampleRegion region);
// Converts pad regions to output frames. Fails if any assigned pad is invalid.
[[nodiscard]] bool buildViews(const KitAssets& kit, PadVoices::Views& views) noexcept;
[[nodiscard]] std::shared_ptr<const PerformAsset> preparePerformAsset(
    const char* path, int outputRate, std::string_view name = {});

[[nodiscard]] std::vector<Uint8> readWavFile(const char* path) noexcept;
[[nodiscard]] std::vector<Uint8> makeSyntheticPcm16Wav();

// Renders a snapshot of the session chain. entry is audio-owned.
void renderChain(PadVoices& voices, SequencerClock& clock, const PatternChain& chain,
                 std::span<const Pattern> patterns, std::size_t& entry, float* output,
                 std::size_t frames, const PadVoices::Views& views, const WavClip& fallback) noexcept;

} // namespace pocket_lofi::audio
