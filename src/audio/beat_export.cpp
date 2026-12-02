#include "beat_export.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>

namespace pocket_lofi::audio {
namespace fs = std::filesystem;

namespace {
void putU16(std::vector<std::uint8_t>& out, std::size_t at, std::uint16_t value) {
    out[at] = static_cast<std::uint8_t>(value & 0xffU);
    out[at + 1] = static_cast<std::uint8_t>(value >> 8);
}
void putU32(std::vector<std::uint8_t>& out, std::size_t at, std::uint32_t value) {
    for (int i = 0; i < 4; ++i) {
        out[at + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>((value >> (8 * i)) & 0xffU);
    }
}

bool validPattern(const Pattern& pattern) {
    return pattern.bpm >= minBpm && pattern.bpm <= maxBpm && pattern.swing >= minSwing && pattern.swing <= maxSwing &&
           pattern.bars >= 1 && pattern.bars <= maxBars && pattern.count <= maxPatternEvents;
}
}

bool renderPadOffline(const KitAssets& kit, std::size_t pad, int rate, std::vector<float>& out, bool& cut,
                      std::string& error) {
    out.clear();
    cut = false;
    if (pad >= kit.size() || !kit[pad] || rate < 8'000 || rate > 384'000) {
        error = "NO WAV ON PAD";
        return false;
    }
    PadVoices::Views views{};
    if (!buildViews(kit, views)) {
        error = "INVALID PAD";
        return false;
    }
    const auto& view = views[pad];
    if (view.clip == nullptr || view.start >= view.end || view.step == 0) {
        error = "INVALID PAD";
        return false;
    }
    const auto limit = static_cast<std::size_t>(rate) * maxWavSeconds;
    // A loop pad renders one pass: region length / step, rounded up (32.32 steps).
    const auto regionFrames = static_cast<std::uint64_t>(view.end - view.start);
    const auto pass = static_cast<std::size_t>(((regionFrames << 32) + view.step - 1) / view.step);
    // Neutral mixer: the channel's volume, pan and bus stay on the pad.
    PadVoices voices;
    voices.setMixer(MixerSettings{}, 0, rate);
    WavClip fallback;
    voices.trigger(pad, 1, views, false, defaultVelocity);
    std::vector<float> block(exportBlockFrames * 2);
    while (true) {
        const bool looping = view.loop;
        if (looping && out.size() / 2 >= pass) {
            break;
        }
        if (!looping && !voices.voiceActive(pad)) {
            break;
        }
        if (out.size() / 2 >= limit) {
            cut = true;
            break;
        }
        auto frames = std::min<std::size_t>(exportBlockFrames, limit - out.size() / 2);
        if (looping) {
            frames = std::min(frames, pass - out.size() / 2);
        }
        voices.render(block.data(), frames, 0, views, fallback);
        out.insert(out.end(), block.begin(), block.begin() + static_cast<std::ptrdiff_t>(frames * 2));
    }
    // Trailing silence after a one-shot ends is not kept.
    while (!view.loop && out.size() >= 2 && out[out.size() - 1] == 0.0F && out[out.size() - 2] == 0.0F) {
        out.resize(out.size() - 2);
    }
    if (cut) {
        const auto fade = std::min(out.size() / 2, static_cast<std::size_t>(rate / 100));
        for (std::size_t i = 0; i < fade; ++i) {
            const auto frame = out.size() / 2 - fade + i;
            const float gain = static_cast<float>(fade - 1 - i) / static_cast<float>(fade);
            out[frame * 2] *= gain;
            out[frame * 2 + 1] *= gain;
        }
    }
    if (out.empty()) {
        error = "PAD IS SILENT";
        return false;
    }
    return true;
}

bool renderBeat(const BeatExportRequest& request, const BeatSink& sink, BeatExportResult& result, std::string& error) {
    result = {};
    if (request.sampleRate < 8'000 || request.sampleRate > 384'000 || request.patterns.size() != maxPatterns ||
        request.pattern >= maxPatterns || request.song.count > request.song.slots.size() || !request.fx.valid() ||
        !request.mixer.valid() || !sink) {
        error = "Invalid export request";
        return false;
    }
    for (std::size_t entry = 0; entry < request.song.count; ++entry) {
        if (request.song.slots[entry] >= maxPatterns) {
            error = "Invalid export song";
            return false;
        }
    }
    if (!std::all_of(request.patterns.begin(), request.patterns.end(), validPattern)) {
        error = "Invalid export pattern";
        return false;
    }
    PadVoices::Views views{};
    if (!buildViews(request.kit, views)) {
        error = "Invalid export kit";
        return false;
    }
    // The same fallback clip live playback uses for pads without a sample.
    WavClip fallback;
    if (!fallback.loadPcm16(makeSyntheticPcm16Wav(), request.sampleRate)) {
        error = "Export fallback clip unavailable";
        return false;
    }
    PadVoices voices;
    voices.setMixer(request.mixer, 0, request.sampleRate);
    MasterFx fx;
    if (!fx.prepare(request.sampleRate, exportBlockFrames) || !fx.apply(request.fx)) {
        error = "Export FX unavailable";
        return false;
    }
    fx.setTempo(request.patterns[request.song.count != 0 ? request.song.slots[0] : request.pattern].bpm);
    fx.reset(); // start settled at the first pattern's tempo: no fade-in from the defaults
    SequencerClock clock;
    clock.configure(static_cast<std::uint32_t>(request.sampleRate));
    const bool chain = request.song.count != 0;
    std::size_t entry = 0;
    const auto& first = request.patterns[chain ? request.song.slots[0] : request.pattern];
    clock.start(first);

    // Loudness of exactly what is written: K-weighted 100 ms buckets, gated at the end.
    KWeighting weighting;
    weighting.prepare(request.sampleRate);
    const auto bucketFrames = static_cast<std::size_t>(request.sampleRate / 10);
    std::vector<double> buckets;
    double bucketSum = 0.0;
    std::size_t bucketFill = 0;
    const auto measure = [&](std::span<const float> samples) {
        for (std::size_t done = 0; done < samples.size() / 2;) {
            const auto count = std::min(bucketFrames - bucketFill, samples.size() / 2 - done);
            bucketSum += weighting.sumSquares(samples.data() + done * 2, samples.data() + done * 2 + 1, count, 2);
            bucketFill += count;
            done += count;
            if (bucketFill == bucketFrames) {
                buckets.push_back(bucketSum / static_cast<double>(bucketFrames));
                bucketSum = 0.0;
                bucketFill = 0;
            }
        }
    };

    std::vector<float> block(exportBlockFrames * 2);
    const auto finish = [&](std::size_t frames) {
        fx.process(block.data(), block.data() + 1, frames, 2);
        for (std::size_t i = 0; i < frames * 2; ++i) {
            result.peak = std::max(result.peak, std::fabs(block[i]));
        }
    };

    // One pass: render up to the boundary that ends the last entry (or the pattern's
    // last bar), never past it, so the next pass's downbeat is not included.
    bool passing = true;
    while (passing) {
        const auto& pattern = request.patterns[chain ? request.song.slots[entry] : request.pattern];
        const auto boundary = clock.frameOf(static_cast<std::uint64_t>(pattern.lengthTicks()) * timeScale);
        const bool last = !chain || entry + 1 == request.song.count;
        auto frames = exportBlockFrames;
        if (last && boundary - clock.frame() <= frames) {
            frames = static_cast<std::size_t>(boundary - clock.frame());
            passing = false;
        }
        fx.setTempo(pattern.bpm); // synced delay times follow the entry being rendered (FX-05)
        if (chain) {
            renderChain(voices, clock, request.song, request.patterns, entry, block.data(), frames, views, fallback);
        } else {
            static_cast<void>(renderSequenced(voices, clock, pattern, block.data(), frames, views, fallback));
        }
        finish(frames);
        result.passFrames += frames;
        measure(std::span<const float>{block.data(), frames * 2});
        if (frames != 0 && !sink(std::span<const float>{block.data(), frames * 2})) {
            error = "Could not write the export";
            return false;
        }
    }
    clock.stop();

    // Tail: voices and FX keep ringing with no new hits, until a quiet stretch or the cap.
    const auto cap = static_cast<std::size_t>(exportTailSeconds * request.sampleRate);
    const auto quiet = static_cast<std::size_t>(exportQuietSeconds * request.sampleRate);
    std::vector<float> tail;
    tail.reserve(std::min<std::size_t>(cap, 4 * exportBlockFrames) * 2);
    std::size_t loudEnd = 0; // frames of tail up to and including the last loud frame
    while (tail.size() / 2 < cap && tail.size() / 2 - loudEnd < quiet) {
        const auto frames = std::min(exportBlockFrames, cap - tail.size() / 2);
        voices.render(block.data(), frames, 0, views, fallback);
        finish(frames);
        for (std::size_t i = 0; i < frames; ++i) {
            if (std::fabs(block[i * 2]) >= exportQuietLevel || std::fabs(block[i * 2 + 1]) >= exportQuietLevel) {
                loudEnd = tail.size() / 2 + i + 1;
            }
        }
        tail.insert(tail.end(), block.begin(), block.begin() + static_cast<std::ptrdiff_t>(frames * 2));
    }
    result.tailCapped = tail.size() / 2 >= cap && tail.size() / 2 - loudEnd < quiet;
    result.tailFrames = result.tailCapped ? cap : loudEnd;
    tail.resize(static_cast<std::size_t>(result.tailFrames) * 2);
    if (result.tailCapped) {
        // Still sounding at the cap (a loop, crackle or hiss): fade instead of clicking.
        const auto fade = std::min(tail.size() / 2, static_cast<std::size_t>(exportFadeSeconds * request.sampleRate));
        for (std::size_t i = 0; i < fade; ++i) {
            const float gain = static_cast<float>(fade - 1 - i) / static_cast<float>(fade);
            const auto frame = tail.size() / 2 - fade + i;
            tail[frame * 2] *= gain;
            tail[frame * 2 + 1] *= gain;
        }
    }
    measure(tail);
    result.integratedLufs = integratedLufs(buckets); // a final partial bucket is left out
    if (!tail.empty() && !sink(tail)) {
        error = "Could not write the export";
        return false;
    }
    return true;
}

float Pcm16Encoder::uniform() noexcept {
    state_ ^= state_ << 13;
    state_ ^= state_ >> 17;
    state_ ^= state_ << 5;
    return static_cast<float>(state_ >> 8) * (1.0F / 16777216.0F) - 0.5F; // [-0.5, 0.5)
}

void Pcm16Encoder::encode(std::span<const float> samples, std::vector<std::uint8_t>& out) {
    out.resize(samples.size() * 2);
    for (std::size_t i = 0; i < samples.size(); ++i) {
        const float sample = std::isfinite(samples[i]) ? samples[i] : 0.0F;
        // Triangular dither of +-1 LSB; digital silence is left silent.
        const float dither = uniform() + uniform();
        const float scaled = sample == 0.0F ? 0.0F : sample * 32767.0F + dither;
        const auto value = static_cast<std::int16_t>(std::clamp(std::lround(scaled), -32767L, 32767L));
        putU16(out, i * 2, static_cast<std::uint16_t>(value));
    }
}

std::vector<std::uint8_t> pcm16StereoHeader(int sampleRate, std::uint32_t dataBytes) {
    std::vector<std::uint8_t> header(44, 0);
    std::memcpy(header.data(), "RIFF", 4);
    putU32(header, 4, 36 + dataBytes);
    std::memcpy(header.data() + 8, "WAVEfmt ", 8);
    putU32(header, 16, 16);
    putU16(header, 20, 1); // PCM
    putU16(header, 22, 2); // stereo
    putU32(header, 24, static_cast<std::uint32_t>(sampleRate));
    putU32(header, 28, static_cast<std::uint32_t>(sampleRate) * 4);
    putU16(header, 32, 4);
    putU16(header, 34, 16);
    std::memcpy(header.data() + 36, "data", 4);
    putU32(header, 40, dataBytes);
    return header;
}

bool exportBeatWav(const fs::path& folder, std::string_view name, const BeatExportRequest& request,
                   std::string& written, BeatExportResult& result, std::string& error) {
    try {
        if (name.empty() || name.size() > 32 ||
            !std::all_of(name.begin(), name.end(), [](char c) {
                return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == ' ' ||
                       c == '-' || c == '_';
            })) {
            error = "Invalid export name";
            return false;
        }
        if (!fs::is_directory(fs::symlink_status(folder))) {
            error = "Export folder unavailable";
            return false;
        }
        const auto temporary = folder / (".export-" + std::string{name} + ".wav.tmp");
        struct Cleanup {
            const fs::path& path;
            bool keep = false;
            ~Cleanup() {
                if (!keep) {
                    std::error_code ignored;
                    fs::remove(path, ignored);
                }
            }
        } cleanup{temporary};
        std::ofstream file{temporary, std::ios::binary | std::ios::trunc};
        if (!file) {
            error = "Could not create the export";
            return false;
        }
        auto header = pcm16StereoHeader(request.sampleRate, 0);
        file.write(reinterpret_cast<const char*>(header.data()), static_cast<std::streamsize>(header.size()));
        Pcm16Encoder encoder;
        std::vector<std::uint8_t> bytes;
        std::uint64_t dataBytes = 0;
        constexpr std::uint64_t maxDataBytes = 0xffffffffULL - 36;
        const BeatSink sink = [&](std::span<const float> samples) {
            encoder.encode(samples, bytes);
            dataBytes += bytes.size();
            if (dataBytes > maxDataBytes) {
                return false;
            }
            file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
            return static_cast<bool>(file);
        };
        if (!renderBeat(request, sink, result, error)) {
            return false;
        }
        header = pcm16StereoHeader(request.sampleRate, static_cast<std::uint32_t>(dataBytes));
        file.seekp(0);
        file.write(reinterpret_cast<const char*>(header.data()), static_cast<std::streamsize>(header.size()));
        file.close();
        if (!file) {
            error = "Could not write the export";
            return false;
        }
        // First free name: NAME.wav, then NAME-2.wav ... NAME-99.wav.
        for (int number = 1; number <= 99; ++number) {
            const auto candidate = number == 1 ? std::string{name} + ".wav"
                                               : std::string{name} + "-" + std::to_string(number) + ".wav";
            if (fs::symlink_status(folder / candidate).type() != fs::file_type::not_found) {
                continue;
            }
            fs::rename(temporary, folder / candidate);
            cleanup.keep = true;
            written = candidate;
            return true;
        }
        error = "Too many exports with this name";
        return false;
    } catch (const std::exception& ex) {
        error = ex.what();
        return false;
    }
}

} // namespace pocket_lofi::audio
