#pragma once

#include "audio/wav_clip.hpp"
#include "core/loudness.hpp"
#include "core/master_fx.hpp"
#include "core/mixer.hpp"
#include "core/sequencer.hpp"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// Offline beat export (EX-01, MIXER.md: "export offline mediante mismo motor con
// estado aislado, semilla y duración/tails definidos; no avanzar transporte activo").
// Runs on a worker thread with its own voices, clock and master chain; the live
// transport and audio callback are never touched.
namespace pocket_lofi::audio {

inline constexpr double exportTailSeconds = 10.0;     // longest tail after the pass
inline constexpr double exportQuietSeconds = 0.25;    // quiet time that ends the tail
inline constexpr double exportFadeSeconds = 0.010;    // fade when the tail is capped
inline constexpr float exportQuietLevel = 1.0F / 65536.0F; // half a 16-bit step
inline constexpr std::uint32_t exportDitherSeed = 0x6C8E9CF5U;
inline constexpr std::size_t exportBlockFrames = 512;

// A snapshot of the session. Copies are cheap: kit assets are shared.
struct BeatExportRequest {
    KitAssets kit{};
    std::vector<Pattern> patterns;  // PTN01..PTN16
    PatternChain song{};            // exported when it has entries
    std::size_t pattern = 0;        // otherwise this pattern, once
    MasterFxSettings fx{};
    MixerSettings mixer{};
    int sampleRate = 48'000;        // the rate the kit clips were prepared at
};

struct BeatExportResult {
    std::uint64_t passFrames = 0;   // one pass of the SONG or pattern
    std::uint64_t tailFrames = 0;   // kept after the pass
    bool tailCapped = false;        // the tail reached exportTailSeconds and was faded
    float peak = 0.0F;              // largest absolute sample before dithering
    double integratedLufs = silentLufs; // BS.1770-4 over the whole file (ME-01)
};

// Renders into a sink called with interleaved stereo float blocks, in order.
// Fails on an invalid request. Allocates (worker thread only).
using BeatSink = std::function<bool(std::span<const float>)>;
[[nodiscard]] bool renderBeat(const BeatExportRequest& request, const BeatSink& sink, BeatExportResult& result,
                              std::string& error);

// 16-bit PCM with TPDF dither from a fixed seed; exact zeros stay zero.
class Pcm16Encoder final {
public:
    void encode(std::span<const float> samples, std::vector<std::uint8_t>& out);

private:
    std::uint32_t state_ = exportDitherSeed;
    float uniform() noexcept;
};

// RIFF/WAVE header for 16-bit stereo PCM with dataBytes of samples.
[[nodiscard]] std::vector<std::uint8_t> pcm16StereoHeader(int sampleRate, std::uint32_t dataBytes);

// Flatten (ADR-038): renders one pad as it plays (region, pitch, reverse, sound
// profile; loop pads exactly one pass) into interleaved stereo float at rate,
// without the mixer channel or master FX. At most maxWavSeconds; a longer render
// is cut there with a 10 ms fade and `cut` is set. Worker thread; allocates.
[[nodiscard]] bool renderPadOffline(const KitAssets& kit, std::size_t pad, int rate, std::vector<float>& out,
                                    bool& cut, std::string& error);

// Renders the request and writes folder/NAME.wav, or NAME-2.wav ... NAME-99.wav
// when it exists. Never overwrites: the file is written to a hidden temporary
// name and renamed only to a free name. `written` gets the final file name.
[[nodiscard]] bool exportBeatWav(const std::filesystem::path& folder, std::string_view name,
                                 const BeatExportRequest& request, std::string& written,
                                 BeatExportResult& result, std::string& error);

} // namespace pocket_lofi::audio
