// Worst-case render cost (PF-01): 64 looping pitched voices with sound profiles and
// low cuts, three buses with filter and drive, and every master FX stage, rendered in
// callback-sized blocks. Prints p50/p99/max block time against the block deadline.
// Not part of CTest (timings depend on the machine); run it on the target.
// Usage: perf-bench [block frames] [seconds]
#include "audio/wav_clip.hpp"
#include "core/master_fx.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <numbers>
#include <vector>

using namespace pocket_lofi;
using namespace pocket_lofi::audio;

int main(int argc, char** argv) {
    SDL_SetMainReady();
    const std::size_t block = argc > 1 ? static_cast<std::size_t>(std::atoi(argv[1])) : 128;
    const double seconds = argc > 2 ? std::atof(argv[2]) : 10.0;
    constexpr int rate = 48'000;
    // A one-second stereo-ish tone clip, shared by every pad.
    constexpr std::uint32_t frames = rate;
    std::vector<Uint8> wav(44 + frames * 2, 0);
    const auto u32 = [&](std::size_t at, std::uint32_t v) {
        for (int i = 0; i < 4; ++i) wav[at + static_cast<std::size_t>(i)] = static_cast<Uint8>(v >> (8 * i));
    };
    std::memcpy(wav.data(), "RIFF", 4);
    u32(4, static_cast<std::uint32_t>(wav.size() - 8));
    std::memcpy(wav.data() + 8, "WAVEfmt ", 8);
    u32(16, 16);
    wav[20] = 1;
    wav[22] = 1;
    u32(24, rate);
    u32(28, rate * 2);
    wav[32] = 2;
    wav[34] = 16;
    std::memcpy(wav.data() + 36, "data", 4);
    u32(40, frames * 2);
    for (std::uint32_t i = 0; i < frames; ++i) {
        const auto v = static_cast<std::int16_t>(8000.0 * std::sin(2.0 * std::numbers::pi * 220.0 * i / rate));
        wav[44 + i * 2] = static_cast<Uint8>(v);
        wav[45 + i * 2] = static_cast<Uint8>(static_cast<std::uint16_t>(v) >> 8);
    }
    WavClip clip;
    if (!clip.loadPcm16(wav, rate)) {
        std::fputs("clip failed\n", stderr);
        return 1;
    }
    PadVoices::Views views{};
    for (std::size_t pad = 0; pad < PadVoices::count; ++pad) {
        views[pad] = {&clip, 0, clip.frames(), pitchStep(static_cast<int>(pad % 25) - 12), pad % 3 == 0, true, false, 0,
                      static_cast<SoundProfile>(pad % soundProfileCount)};
    }
    MixerSettings mixer;
    for (std::size_t pad = 0; pad < mixer.pads.size(); ++pad) {
        mixer.pads[pad] = {-12, static_cast<int>(pad % 21) * 5 - 50, false, false, padLowCuts[pad % 15],
                           static_cast<int>(pad % 4)};
    }
    for (auto& bus : mixer.buses) {
        bus = {-3, false, 60, 40};
    }
    PadVoices voices;
    voices.setMixer(mixer, 480, rate);
    for (std::size_t pad = 0; pad < PadVoices::count; ++pad) {
        voices.trigger(pad, static_cast<std::uint32_t>(pad + 1), views);
    }
    MasterFx fx;
    MasterFxSettings settings{40, 60, 10, 2, 0, 40, 30, 40, 20, 30, 30, 30, 50, 25, 60, 4, -6, 0, 2, 0};
    if (!fx.prepare(rate, block) || !fx.apply(settings)) {
        std::fputs("fx failed\n", stderr);
        return 1;
    }
    fx.setTempo(90);
    std::vector<float> buffer(block * 2);
    const auto blocks = static_cast<std::size_t>(seconds * rate / static_cast<double>(block));
    std::vector<double> times;
    times.reserve(blocks);
    for (std::size_t b = 0; b < blocks; ++b) {
        const auto start = std::chrono::steady_clock::now();
        voices.render(buffer.data(), block, 0, views, clip);
        fx.process(buffer.data(), buffer.data() + 1, block, 2);
        times.push_back(std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count());
    }
    std::sort(times.begin(), times.end());
    const double deadline = 1e6 * static_cast<double>(block) / rate;
    const auto at = [&](double q) { return times[static_cast<std::size_t>(q * static_cast<double>(times.size() - 1))]; };
    std::printf("perf-bench: %zu blocks of %zu frames (deadline %.0f us): p50 %.1f us (%.1f%%), p99 %.1f us (%.1f%%), "
                "max %.1f us (%.1f%%)\n",
                times.size(), block, deadline, at(0.5), 100.0 * at(0.5) / deadline, at(0.99), 100.0 * at(0.99) / deadline,
                times.back(), 100.0 * times.back() / deadline);
    return 0;
}
