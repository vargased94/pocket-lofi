#include "core/master_fx.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <string_view>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
#include <numbers>
#include <vector>

namespace {
std::atomic<bool> watchHeap{false};
std::atomic<unsigned> heapOperations{0};

void noteHeapOperation() noexcept {
    if (watchHeap.load(std::memory_order_relaxed)) {
        heapOperations.fetch_add(1, std::memory_order_relaxed);
    }
}
}

void* operator new(std::size_t size) {
    noteHeapOperation();
    if (void* memory = std::malloc(size == 0 ? 1 : size)) {
        return memory;
    }
    throw std::bad_alloc{};
}
void* operator new[](std::size_t size) {
    noteHeapOperation();
    if (void* memory = std::malloc(size == 0 ? 1 : size)) {
        return memory;
    }
    throw std::bad_alloc{};
}
void operator delete(void* memory) noexcept {
    noteHeapOperation();
    std::free(memory);
}
void operator delete[](void* memory) noexcept {
    noteHeapOperation();
    std::free(memory);
}
void operator delete(void* memory, std::size_t) noexcept { ::operator delete(memory); }
void operator delete[](void* memory, std::size_t) noexcept { ::operator delete[](memory); }

namespace {
using namespace pocket_lofi;

constexpr int rate = 48'000;
constexpr std::size_t ramp = 480; // 10 ms at 48 kHz

#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition); \
            return false;                                                                \
        }                                                                                \
    } while (false)

// Deterministic noise in [-1, 1).
std::vector<float> noise(std::size_t frames, std::uint32_t seed = 12345) {
    std::vector<float> samples(frames * 2);
    for (auto& sample : samples) {
        seed = seed * 1664525U + 1013904223U;
        sample = static_cast<float>(seed >> 8) / static_cast<float>(1U << 23) - 1.0F;
    }
    return samples;
}

std::vector<float> sine(std::size_t frames, double hz, float amplitude) {
    std::vector<float> samples(frames * 2);
    for (std::size_t i = 0; i < frames; ++i) {
        const auto value = amplitude * static_cast<float>(std::sin(2.0 * std::numbers::pi * hz * i / rate));
        samples[i * 2] = value;
        samples[i * 2 + 1] = value;
    }
    return samples;
}

void run(MasterFx& fx, std::vector<float>& samples, std::size_t block = 512) {
    const auto frames = samples.size() / 2;
    for (std::size_t start = 0; start < frames; start += block) {
        const auto count = std::min(block, frames - start);
        fx.process(samples.data() + start * 2, samples.data() + start * 2 + 1, count, 2);
    }
}

double rms(const std::vector<float>& samples, std::size_t firstFrame) {
    double sum = 0.0;
    std::size_t count = 0;
    for (std::size_t i = firstFrame * 2; i < samples.size(); ++i, ++count) {
        sum += static_cast<double>(samples[i]) * samples[i];
    }
    return count == 0 ? 0.0 : std::sqrt(sum / static_cast<double>(count));
}

bool settingsAndPacking() {
    MasterFxSettings settings;
    CHECK(settings.valid() && !settings.filterOn() && !settings.crusherOn());
    for (std::size_t i = 0; i < masterFxParamCount; ++i) {
        const auto param = static_cast<MasterFxParam>(i);
        auto copy = settings;
        CHECK(!copy.set(param, MasterFxSettings::minimum(param) - 1));
        CHECK(!copy.set(param, MasterFxSettings::maximum(param) + 1));
        CHECK(copy == settings);
        CHECK(copy.set(param, MasterFxSettings::minimum(param)));
        CHECK(copy.set(param, MasterFxSettings::maximum(param)));
        CHECK(MasterFxSettings::defaultValue(param) == settings.get(param));
    }
    CHECK(!settings.set(MasterFxParam::Count, 0));
    // Round trip of the extremes and of a mixed value.
    const MasterFxSettings lowest{0, 0, 2, 1, -24, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, -24, -24, -24, 0};
    const MasterFxSettings highest{100, 100, 16, 32, 12, 100, 100, 100, 100, 100, 100, 100, 90, 100, 100,
                                   12, 6, 6, 6, 5};
    const MasterFxSettings mixed{37, 81, 5, 7, -3, 12, 99, 1, 64, 50, 33, 47, 72, 18, 9, 7, -24, 3, -12, 2};
    for (const auto& value : {MasterFxSettings{}, lowest, highest, mixed}) {
        MasterFxSettings out{1, 1, 3, 3, 1, 1, 1, 1, 1, 1, 1, 2, 1, 1, 1};
        CHECK(MasterFxSettings::unpack(value.pack(), out) && out == value);
    }
    // Every field is biased to zero, so the all-zero words are a valid setting.
    MasterFxSettings zero;
    CHECK(MasterFxSettings::unpack({}, zero) && zero == lowest);
    MasterFxSettings untouched;
    const auto defaults = MasterFxSettings{}.pack();
    const auto withFirst = [&](std::uint64_t first) { return MasterFxSettings::Words{first, defaults.second}; };
    const auto withSecond = [&](std::uint64_t second) { return MasterFxSettings::Words{defaults.first, second}; };
    CHECK(!MasterFxSettings::unpack(withFirst((defaults.first & ~std::uint64_t{0x7f}) | 127U), untouched)); // cutoff
    CHECK(!MasterFxSettings::unpack(withFirst(defaults.first | (std::uint64_t{0x3f} << 23)), untouched)); // gain +39
    CHECK(!MasterFxSettings::unpack(withFirst(defaults.first | (std::uint64_t{101} << 57)), untouched));  // wow 101
    CHECK(!MasterFxSettings::unpack(withFirst(defaults.first | (std::uint64_t{0x7f} << 29)), untouched)); // vinyl
    CHECK(!MasterFxSettings::unpack(withSecond(defaults.second | (std::uint64_t{0x7f} << 14)), untouched)); // fdbk
    CHECK(!MasterFxSettings::unpack(withSecond(defaults.second | (std::uint64_t{0x7f} << 7)), untouched)); // time
    CHECK(!MasterFxSettings::unpack(withSecond(defaults.second | (std::uint64_t{1} << 61)), untouched)); // spare bit
    CHECK(!MasterFxSettings::unpack(withSecond(defaults.second | (std::uint64_t{0xf} << 35)), untouched)); // sync 15
    // ADR-038: DJFX grew to 4 bits (modes 0-10); 11 and 15 stay invalid.
    CHECK(!MasterFxSettings::unpack(withSecond(defaults.second | (std::uint64_t{0xb} << 57)), untouched)); // djfx 11
    CHECK(!MasterFxSettings::unpack(withSecond(defaults.second | (std::uint64_t{0xf} << 57)), untouched)); // djfx 15
    CHECK(!MasterFxSettings::unpack(withSecond(defaults.second | (std::uint64_t{0x3f} << 39)), untouched)); // iso
    CHECK(untouched == MasterFxSettings{});
    const MasterFxSettings highCutoff{101, 0, 16, 1, 0};
    const MasterFxSettings zeroRate{100, 0, 16, 0, 0};
    CHECK(!highCutoff.valid() && !zeroRate.valid());
    return true;
}

bool prepareAndRejection() {
    MasterFx fx;
    auto samples = noise(64);
    const auto original = samples;
    run(fx, samples); // not prepared: untouched
    CHECK(samples == original);
    CHECK(!fx.prepare(0, 512) && !fx.prepare(4'000, 512) && !fx.prepare(rate, 0) && !fx.prepared());
    CHECK(!fx.apply(MasterFxSettings{}) && !fx.setParameter(MasterFxParam::GainDb, 1));
    CHECK(fx.prepare(rate, 512) && fx.prepared() && fx.sampleRate() == rate && fx.maxBlock() == 512);
    CHECK(fx.latencyFrames() == 0);
    CHECK(!fx.apply(MasterFxSettings{100, 0, 16, 1, 13}) && fx.settings() == MasterFxSettings{});
    CHECK(!fx.setParameter(MasterFxParam::CrushRate, 33) && fx.settings() == MasterFxSettings{});
    CHECK(fx.setParameter(MasterFxParam::CrushRate, 4) && fx.settings().crushRate == 4);
    fx.process(nullptr, samples.data(), 8, 2); // ignored
    fx.process(samples.data(), samples.data() + 1, 8, 0);
    CHECK(samples == original);
    return true;
}

// Defaults (and every stage back at its bypass value once the fade ends) leave
// the samples identical, bit for bit, at any block size.
bool bypassIsBitExact() {
    for (const int sampleRate : {rate, 44'100, 22'050}) {
        MasterFx fx;
        CHECK(fx.prepare(sampleRate, 1024) && !fx.active());
        auto samples = noise(20'000);
        const auto original = samples;
        const std::size_t blocks[] = {1, 7, 128, 512, 1000};
        std::size_t start = 0;
        for (std::size_t b = 0; start < 20'000; ++b) {
            const auto count = std::min(blocks[b % 5], 20'000 - start);
            fx.process(samples.data() + start * 2, samples.data() + start * 2 + 1, count, 2);
            start += count;
        }
        CHECK(std::memcmp(samples.data(), original.data(), samples.size() * sizeof(float)) == 0);
    }
    // On, then back to defaults: after the fade the output is the input again.
    MasterFx fx;
    CHECK(fx.prepare(rate, 512));
    const MasterFxSettings warmSettings{30, 60, 4, 3, -6};
    CHECK(fx.apply(warmSettings));
    auto warm = noise(4'000, 7);
    run(fx, warm);
    CHECK(fx.apply(MasterFxSettings{}));
    auto fade = noise(ramp + 1, 8);
    run(fx, fade);
    CHECK(!fx.active());
    auto samples = noise(8'000, 9);
    const auto original = samples;
    run(fx, samples, 333);
    CHECK(std::memcmp(samples.data(), original.data(), samples.size() * sizeof(float)) == 0);
    return true;
}

bool filterResponse() {
    // Cutoff 56 is about 958 Hz.
    CHECK(std::fabs(fxCutoffHz(56) - 958.0) < 5.0);
    for (const double hz : {100.0, 8'000.0}) {
        MasterFx fx;
        CHECK(fx.prepare(rate, 512) && fx.setParameter(MasterFxParam::Cutoff, 56));
        auto samples = sine(24'000, hz, 0.5F);
        const auto input = rms(samples, 4'800);
        run(fx, samples);
        const auto ratio = rms(samples, 4'800) / input;
        if (hz < 1'000.0) {
            CHECK(ratio > 0.95 && ratio < 1.05); // pass band
        } else {
            CHECK(ratio < 0.03); // about 3 octaves above: at least -30 dB
        }
    }
    // Maximum resonance boosts the cutoff frequency and stays finite and bounded.
    MasterFx fx;
    const MasterFxSettings resonant{56, 100, 16, 1, 0};
    CHECK(fx.prepare(rate, 512) && fx.apply(resonant));
    auto samples = sine(24'000, fxCutoffHz(56), 0.05F);
    const auto input = rms(samples, 4'800);
    run(fx, samples);
    CHECK(rms(samples, 4'800) / input > 5.0);
    for (const auto sample : samples) {
        CHECK(std::isfinite(sample) && std::fabs(sample) <= 1.0F);
    }
    return true;
}

bool crusher() {
    MasterFx fx;
    CHECK(fx.prepare(rate, 512) && fx.setParameter(MasterFxParam::CrushBits, 3));
    auto samples = sine(4'000, 220.0, 0.9F);
    run(fx, samples);
    for (std::size_t i = ramp * 2; i < samples.size(); ++i) {
        const float scaled = samples[i] * 4.0F; // 3 bits: steps of 1/4
        CHECK(std::fabs(scaled - std::round(scaled)) < 1e-6F);
    }
    // Sample hold: the output changes at most once every 4 frames.
    const MasterFxSettings holdOnly{100, 0, 16, 4, 0};
    CHECK(fx.apply(holdOnly));
    auto held = noise(4'000, 3);
    run(fx, held);
    std::size_t changes = 0;
    for (std::size_t i = ramp + 1; i < 4'000; ++i) {
        changes += held[i * 2] != held[(i - 1) * 2] ? 1 : 0;
    }
    CHECK(changes <= (4'000 - ramp) / 4 + 1 && changes > (4'000 - ramp) / 8);
    return true;
}

bool limiterAndClamp() {
    MasterFx fx;
    CHECK(fx.prepare(rate, 512) && fx.setParameter(MasterFxParam::GainDb, 12));
    auto samples = sine(24'000, 440.0, 0.9F); // +12 dB would peak at 3.6
    run(fx, samples);
    float peak = 0.0F;
    for (const auto sample : samples) {
        CHECK(std::fabs(sample) <= MasterFx::ceiling);
        peak = std::max(peak, std::fabs(sample));
    }
    CHECK(peak > 0.99F);
    // Regression: after limiting, the gain returns to exactly 1 (a float envelope used
    // to stall at ~0.9986), so the chain is bit-exact again once the release ends.
    MasterFx recovering;
    CHECK(recovering.prepare(rate, 512));
    std::vector<float> spike{3.0F, 3.0F};
    run(recovering, spike);
    std::vector<float> quiet(rate * 2 * 2, 0.0F);
    run(recovering, quiet);
    CHECK(!recovering.active() && recovering.takeLowestEnvelope() < 0.5F);
    auto tone = noise(1'000, 41);
    const auto untouched = tone;
    run(recovering, tone);
    CHECK(tone == untouched);
    // Out-of-range input is limited even with defaults.
    MasterFx plain;
    CHECK(plain.prepare(rate, 512));
    std::vector<float> loud{4.0F, -4.0F, 2.0F, 0.5F, -1.5F, 1.0F};
    run(plain, loud);
    for (const auto sample : loud) {
        CHECK(std::fabs(sample) <= 1.0F);
    }
    return true;
}

bool nonFiniteInput() {
    MasterFx fx;
    const MasterFxSettings harsh{40, 90, 6, 2, 6, 100, 100, 100, 100, 100, 100, 1, 90, 100, 100};
    CHECK(fx.prepare(rate, 512) && fx.apply(harsh));
    auto samples = sine(2'000, 300.0, 0.7F);
    const float bad[] = {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                         -std::numeric_limits<float>::infinity()};
    for (std::size_t i = 0; i < samples.size(); i += 37) {
        samples[i] = bad[i % 3];
    }
    run(fx, samples, 64);
    auto after = sine(2'000, 300.0, 0.7F); // the state is not poisoned
    run(fx, after, 64);
    for (const auto* block : {&samples, &after}) {
        for (const auto sample : *block) {
            CHECK(std::isfinite(sample) && std::fabs(sample) <= 1.0F);
        }
    }
    CHECK(rms(after, 1'000) > 0.01);
    return true;
}

// Switching a stage on or off fades over 10 ms instead of jumping.
bool clickFreeChanges() {
    MasterFx fx;
    CHECK(fx.prepare(rate, 512));
    std::vector<float> dc(4'000 * 2, 0.5F);
    run(fx, dc); // defaults: unchanged
    CHECK(fx.setParameter(MasterFxParam::Cutoff, 0)); // 20 Hz: a hard switch would drop 0.5 at once
    std::vector<float> on(4'000 * 2, 0.5F);
    run(fx, on);
    CHECK(fx.setParameter(MasterFxParam::Cutoff, 100));
    std::vector<float> off(4'000 * 2, 0.5F);
    run(fx, off);
    CHECK(fx.setParameter(MasterFxParam::GainDb, -24));
    std::vector<float> gain(4'000 * 2, 0.5F);
    run(fx, gain);
    float previous = 0.5F;
    float largest = 0.0F;
    for (const auto* block : {&on, &off, &gain}) {
        for (std::size_t i = 0; i < block->size(); i += 2) {
            largest = std::max(largest, std::fabs((*block)[i] - previous));
            previous = (*block)[i];
        }
    }
    CHECK(largest < 0.003F);
    CHECK(std::fabs(gain.back() - 0.5F * fxGainLinear(-24)) < 1e-6F);
    return true;
}

// The same input and settings give the same output for any block partition,
// and processing allocates nothing.
bool deterministicWithoutHeap() {
    const MasterFxSettings settings{45, 70, 7, 3, 4, 60, 50, 70, 40, 80, 40, 13, 60, 30, 70}; // every stage on
    const auto input = noise(30'000, 99);
    std::vector<float> reference = input;
    std::vector<float> varied = input;
    MasterFx a;
    MasterFx b;
    CHECK(a.prepare(rate, 1024) && b.prepare(rate, 1024) && a.apply(settings) && b.apply(settings));
    heapOperations.store(0);
    watchHeap.store(true);
    run(a, reference, 512);
    std::size_t start = 0;
    std::uint32_t seed = 5;
    while (start < 30'000) {
        seed = seed * 1103515245U + 12345U;
        const auto count = std::min<std::size_t>(1 + (seed >> 16) % 700, 30'000 - start);
        b.process(varied.data() + start * 2, varied.data() + start * 2 + 1, count, 2);
        start += count;
    }
    watchHeap.store(false);
    CHECK(heapOperations.load() == 0);
    CHECK(std::memcmp(reference.data(), varied.data(), reference.size() * sizeof(float)) == 0);
    // Planar buffers (stride 1) give the same result as interleaved ones.
    std::vector<float> left(30'000);
    std::vector<float> right(30'000);
    for (std::size_t i = 0; i < 30'000; ++i) {
        left[i] = input[i * 2];
        right[i] = input[i * 2 + 1];
    }
    MasterFx c;
    CHECK(c.prepare(rate, 1024) && c.apply(settings));
    c.process(left.data(), right.data(), 30'000);
    for (std::size_t i = 0; i < 30'000; ++i) {
        CHECK(left[i] == reference[i * 2] && right[i] == reference[i * 2 + 1]);
    }
    return true;
}

// Single-bin DFT amplitude of the left channel from firstFrame.
double toneLevel(const std::vector<float>& samples, std::size_t firstFrame, double hz) {
    double re = 0.0;
    double im = 0.0;
    const auto frames = samples.size() / 2;
    for (std::size_t i = firstFrame; i < frames; ++i) {
        const double phase = 2.0 * std::numbers::pi * hz * static_cast<double>(i) / rate;
        re += samples[i * 2] * std::cos(phase);
        im += samples[i * 2] * std::sin(phase);
    }
    return 2.0 * std::sqrt(re * re + im * im) / static_cast<double>(frames - firstFrame);
}

double gainAt(const MasterFxSettings& settings, double hz, float amplitude) {
    MasterFx fx;
    if (!fx.prepare(rate, 512) || !fx.apply(settings)) {
        return -1.0;
    }
    auto samples = sine(24'000, hz, amplitude);
    const auto input = rms(samples, 4'800);
    run(fx, samples);
    return rms(samples, 4'800) / input;
}

bool silenceStaysSilent(const MasterFxSettings& settings) {
    MasterFx fx;
    CHECK(fx.prepare(rate, 512) && fx.apply(settings));
    std::vector<float> silence(10'000 * 2, 0.0F);
    run(fx, silence);
    for (const auto sample : silence) {
        CHECK(sample == 0.0F);
    }
    return true;
}

bool vinyl() {
    MasterFxSettings settings;
    settings.vinyl = 100;
    // Band limit: 30 Hz and 16 kHz lose much more than 1 kHz.
    const auto mid = gainAt(settings, 1'000.0, 0.05F);
    CHECK(mid > 0.5 && mid < 3.0);
    CHECK(gainAt(settings, 30.0, 0.05F) < 0.4 * mid);
    CHECK(gainAt(settings, 16'000.0, 0.05F) < 0.45 * mid);
    // Saturation and compression: a loud signal gets far less gain than a quiet one.
    CHECK(gainAt(settings, 1'000.0, 0.9F) < 0.5 * mid);
    // A lighter setting colours less.
    settings.vinyl = 20;
    const auto light = gainAt(settings, 1'000.0, 0.9F);
    settings.vinyl = 100;
    CHECK(light > gainAt(settings, 1'000.0, 0.9F));
    return silenceStaysSilent(settings);
}

bool tape() {
    MasterFxSettings settings;
    settings.tape = 100;
    MasterFx fx;
    CHECK(fx.prepare(rate, 512) && fx.apply(settings));
    auto samples = sine(48'000, 500.0, 0.5F);
    run(fx, samples);
    // The bias makes even harmonics; a clean signal has none.
    const auto fundamental = toneLevel(samples, 4'800, 500.0);
    CHECK(toneLevel(samples, 4'800, 1'000.0) > 0.01 * fundamental);
    const auto clean = sine(48'000, 500.0, 0.5F);
    CHECK(toneLevel(clean, 4'800, 1'000.0) < 1e-4);
    // High loss.
    CHECK(gainAt(settings, 12'000.0, 0.02F) < 0.5 * gainAt(settings, 500.0, 0.02F));
    return silenceStaysSilent(settings);
}

bool wow() {
    MasterFxSettings settings;
    settings.wow = 100;
    MasterFx fx;
    CHECK(fx.prepare(rate, 512) && fx.latencyFrames() == 0 && fx.apply(settings));
    const auto latency = fx.latencyFrames();
    // 1.62 ms of modulation range plus 3 frames of margin.
    CHECK(latency == static_cast<std::uint32_t>(std::lround(0.00162 * rate + 3.0)));
    // A constant goes through unchanged once the line is full.
    std::vector<float> dc(20'000 * 2, 0.5F);
    run(fx, dc);
    for (std::size_t i = 1'000 * 2; i < dc.size(); ++i) {
        CHECK(dc[i] == 0.5F);
    }
    // An impulse comes out around the declared latency, within the modulation depth.
    std::vector<float> impulse(4'000 * 2, 0.0F);
    impulse[0] = impulse[1] = 1.0F;
    MasterFx fresh;
    CHECK(fresh.prepare(rate, 512) && fresh.apply(settings));
    std::vector<float> settle(1'000 * 2, 0.0F);
    run(fresh, settle);
    run(fresh, impulse);
    std::size_t peakAt = 0;
    for (std::size_t i = 0; i < impulse.size() / 2; ++i) {
        if (std::fabs(impulse[i * 2]) > std::fabs(impulse[peakAt * 2])) {
            peakAt = i;
        }
    }
    const auto depth = static_cast<long>(std::lround(0.00162 * rate)) + 2;
    CHECK(std::labs(static_cast<long>(peakAt) - static_cast<long>(latency)) <= depth);
    // A tone is moved in time by the modulation, not just delayed.
    MasterFx moving;
    CHECK(moving.prepare(rate, 512) && moving.apply(settings));
    auto tone = sine(96'000, 1'000.0, 0.5F);
    const auto dry = tone;
    run(moving, tone);
    double difference = 0.0;
    for (std::size_t i = 4'800; i < 96'000; ++i) {
        const double delta = tone[i * 2] - dry[(i - latency) * 2];
        difference += delta * delta;
    }
    CHECK(std::sqrt(difference / (96'000 - 4'800)) > 0.05);
    // Off again: no latency after the fade.
    CHECK(moving.setParameter(MasterFxParam::Wow, 0));
    std::vector<float> fade(ramp * 2 + 2, 0.0F);
    run(moving, fade);
    CHECK(moving.latencyFrames() == 0);
    return silenceStaysSilent(settings);
}

bool noiseStages() {
    for (const auto param : {MasterFxParam::Crackle, MasterFxParam::Hiss}) {
        MasterFxSettings settings;
        CHECK(settings.set(param, 100));
        MasterFx a;
        MasterFx b;
        MasterFx c;
        CHECK(a.prepare(rate, 512) && b.prepare(rate, 512) && c.prepare(rate, 512));
        c.setSeed(777);
        CHECK(a.apply(settings) && b.apply(settings) && c.apply(settings));
        std::vector<float> first(48'000 * 2, 0.0F);
        auto second = first;
        auto third = first;
        run(a, first);
        run(b, second, 100);
        run(c, third);
        CHECK(first == second); // same seed: same noise, any block size
        CHECK(first != third);  // another seed: other noise
        const auto level = rms(first, 0);
        float peak = 0.0F;
        bool channelsDiffer = false;
        for (std::size_t i = 0; i < first.size(); i += 2) {
            CHECK(std::isfinite(first[i]) && std::fabs(first[i]) <= 1.0F);
            peak = std::max(peak, std::fabs(first[i]));
            channelsDiffer = channelsDiffer || first[i] != first[i + 1];
        }
        CHECK(level > 0.0005 && level < 0.02 && channelsDiffer);
        if (param == MasterFxParam::Crackle) {
            CHECK(peak > 4.0F * static_cast<float>(level)); // pops stand out of the surface noise
        }
        // reset restarts the same noise (it skips the first fade-in, so compare after it).
        a.reset();
        std::vector<float> again(48'000 * 2, 0.0F);
        run(a, again);
        CHECK(std::equal(again.begin() + ramp * 2, again.end(), first.begin() + ramp * 2));
    }
    return true;
}

// Switching the colour stages on and off fades instead of jumping.
bool dustyFadesWithoutClicks() {
    MasterFx fx;
    CHECK(fx.prepare(rate, 512));
    auto tone = sine(48'000, 100.0, 0.3F);
    const std::size_t blocks = 12;
    const std::size_t blockFrames = 4'000;
    const MasterFxParam params[] = {MasterFxParam::Vinyl, MasterFxParam::Tape};
    for (std::size_t b = 0; b < blocks; ++b) {
        const auto param = params[(b / 2) % 2];
        CHECK(fx.setParameter(param, b % 2 == 0 ? 100 : 0));
        fx.process(tone.data() + b * blockFrames * 2, tone.data() + b * blockFrames * 2 + 1, blockFrames, 2);
    }
    float largest = 0.0F;
    for (std::size_t i = 2; i < tone.size(); i += 2) {
        largest = std::max(largest, std::fabs(tone[i] - tone[i - 2]));
    }
    CHECK(largest < 0.03F);
    return true;
}

// Energy (sum of squares, left channel) of frames [first, last).
double energy(const std::vector<float>& samples, std::size_t first, std::size_t last) {
    double sum = 0.0;
    for (std::size_t i = first; i < last && i * 2 < samples.size(); ++i) {
        sum += static_cast<double>(samples[i * 2]) * samples[i * 2];
    }
    return sum;
}

float peakIn(const std::vector<float>& samples, std::size_t first, std::size_t last) {
    float peak = 0.0F;
    for (std::size_t i = first; i < last; ++i) {
        peak = std::max(peak, std::fabs(samples[i * 2]));
    }
    return peak;
}

bool delayEchoes() {
    MasterFxSettings settings;
    settings.delay = 100;
    settings.delayTime = 10; // 100 ms = 4800 frames
    settings.feedback = 50;
    CHECK(silenceStaysSilent(settings));
    MasterFx fx;
    CHECK(fx.prepare(rate, 512) && fx.apply(settings) && fx.latencyFrames() == 0);
    std::vector<float> settle(1'000 * 2, 0.0F);
    run(fx, settle);
    std::vector<float> samples(16'000 * 2, 0.0F);
    samples[0] = samples[1] = 0.5F;
    run(fx, samples);
    // The dry impulse is untouched; the first echo is exact, on its frame.
    CHECK(samples[0] == 0.5F && samples[1] == 0.5F);
    CHECK(samples[4'799 * 2] == 0.0F && samples[4'801 * 2] == 0.0F);
    const float first = samples[4'800 * 2];
    CHECK(std::fabs(first - softClip(0.5F)) < 1e-6F && samples[4'800 * 2 + 1] == first);
    // Later echoes go through the feedback filters: smaller each time.
    const float second = peakIn(samples, 9'600, 9'700);
    const float third = peakIn(samples, 14'400, 14'500);
    CHECK(second > 0.01F && second < first && third > 0.0F && third < second);
    CHECK(peakIn(samples, 4'802, 9'600) == 0.0F);
    return true;
}

bool delayExtremeFeedbackDecays() {
    MasterFxSettings settings;
    settings.delay = 100;
    settings.delayTime = minFxDelayTime;
    settings.feedback = maxFxFeedback;
    MasterFx fx;
    CHECK(fx.prepare(rate, 512) && fx.apply(settings));
    auto loud = noise(2 * rate, 31);
    for (auto& sample : loud) sample *= 0.9F;
    run(fx, loud);
    std::vector<float> tail(5 * rate * 2, 0.0F);
    run(fx, tail);
    for (const auto* block : {&loud, &tail}) {
        for (const auto sample : *block) {
            CHECK(std::isfinite(sample) && std::fabs(sample) <= 1.0F);
        }
    }
    CHECK(energy(tail, 0, rate / 10) > 0.0);
    CHECK(energy(tail, 4 * rate, 5 * rate) < 1e-12);
    return true;
}

// Changing the time glides: no jump in the output of a steady tone.
bool delayTimeGlides() {
    MasterFxSettings settings;
    settings.delay = 100;
    MasterFx fx;
    CHECK(fx.prepare(rate, 512) && fx.apply(settings));
    auto tone = sine(4 * rate, 200.0, 0.3F);
    const std::size_t half = 2 * static_cast<std::size_t>(rate);
    fx.process(tone.data(), tone.data() + 1, half, 2);
    CHECK(fx.setParameter(MasterFxParam::DelayTime, 60));
    fx.process(tone.data() + half * 2, tone.data() + half * 2 + 1, half, 2);
    float largest = 0.0F;
    for (std::size_t i = 2; i < tone.size(); i += 2) {
        largest = std::max(largest, std::fabs(tone[i] - tone[i - 2]));
    }
    CHECK(largest < 0.06F);
    return true;
}

bool reverbTail() {
    MasterFxSettings settings;
    settings.reverb = 100;
    CHECK(silenceStaysSilent(settings));
    const auto response = [&](int size) {
        settings.reverbSize = size;
        MasterFx fx;
        std::vector<float> samples(14 * rate * 2, 0.0F);
        if (!fx.prepare(rate, 512) || !fx.apply(settings)) {
            return samples;
        }
        std::vector<float> settle(1'000 * 2, 0.0F);
        run(fx, settle);
        samples[0] = samples[1] = 0.5F;
        run(fx, samples);
        return samples;
    };
    const auto small = response(0);
    const auto medium = response(50);
    const auto large = response(100);
    for (const auto* block : {&small, &medium, &large}) {
        bool decorrelated = false;
        for (std::size_t i = 0; i < block->size(); i += 2) {
            CHECK(std::isfinite((*block)[i]) && std::fabs((*block)[i]) <= 1.0F);
            decorrelated = decorrelated || (*block)[i] != (*block)[i + 1];
        }
        CHECK(decorrelated);
    }
    // A bigger room rings longer.
    const std::size_t from = rate / 2;
    const std::size_t to = rate;
    CHECK(energy(large, from, to) > 10.0 * energy(small, from, to));
    // SIZE 50 is a T60 of about 1.1 s: about 55 dB less energy one second later.
    const auto early = energy(medium, rate / 5, 2 * rate / 5);
    const auto late = energy(medium, rate / 5 + rate, 2 * rate / 5 + rate);
    const auto dropDb = 10.0 * std::log10(early / late);
    CHECK(dropDb > 40.0 && dropDb < 70.0);
    // Long after the impulse the largest room has died out.
    CHECK(energy(large, 13 * rate, 14 * rate) < 1e-10);
    return true;
}

// Sends switched on and off fade in and out without clicks, at full feedback and size.
bool spaceFadesWithoutClicks() {
    MasterFx fx;
    CHECK(fx.prepare(rate, 512));
    CHECK(fx.setParameter(MasterFxParam::Feedback, maxFxFeedback) && fx.setParameter(MasterFxParam::ReverbSize, 100));
    auto tone = sine(48'000, 100.0, 0.3F);
    const std::size_t blockFrames = 4'000;
    const MasterFxParam params[] = {MasterFxParam::Delay, MasterFxParam::Reverb};
    for (std::size_t b = 0; b < 12; ++b) {
        CHECK(fx.setParameter(params[(b / 2) % 2], b % 2 == 0 ? 100 : 0));
        fx.process(tone.data() + b * blockFrames * 2, tone.data() + b * blockFrames * 2 + 1, blockFrames, 2);
    }
    float largest = 0.0F;
    for (std::size_t i = 2; i < tone.size(); i += 2) {
        CHECK(std::isfinite(tone[i]));
        largest = std::max(largest, std::fabs(tone[i] - tone[i - 2]));
    }
    CHECK(largest < 0.05F);
    return true;
}

// FX-05: synced delay follows the tempo exactly.
bool delaySync() {
    MasterFxSettings settings;
    settings.delay = 100;
    settings.delaySync = 9; // 1/4
    MasterFx fx;
    CHECK(fx.prepare(rate, 512) && fx.apply(settings));
    fx.setTempo(120); // a quarter is 0.5 s = 24 000 frames
    fx.reset();
    std::vector<float> settle(1'000 * 2, 0.0F);
    run(fx, settle);
    std::vector<float> samples(30'000 * 2, 0.0F);
    samples[0] = samples[1] = 0.5F;
    run(fx, samples);
    CHECK(samples[24'000 * 2] != 0.0F && samples[23'999 * 2] == 0.0F && samples[24'001 * 2] == 0.0F);
    // Synced times longer than the line are clamped to one second (1BAR at 60 BPM is 4 s).
    settings.delaySync = 12;
    MasterFx slow;
    CHECK(slow.prepare(rate, 512) && slow.apply(settings));
    slow.setTempo(60);
    slow.reset();
    std::vector<float> long_(50'000 * 2, 0.0F);
    long_[0] = long_[1] = 0.5F;
    run(slow, long_);
    CHECK(long_[48'000 * 2] != 0.0F);
    return true;
}

// FX-05: the isolator sums back to its input and kills a band when asked.
bool isolator() {
    MasterFxSettings flat;
    MasterFx fx;
    CHECK(fx.prepare(rate, 512) && fx.apply(flat));
    auto samples = noise(4'000, 21);
    const auto original = samples;
    run(fx, samples);
    CHECK(samples == original); // 0 dB on every band: skipped, bit-exact
    MasterFxSettings killLow;
    killLow.isoLow = minFxIsolator;
    CHECK(gainAt(killLow, 60.0, 0.3F) < 0.15);
    CHECK(gainAt(killLow, 5'000.0, 0.3F) > 0.9);
    MasterFxSettings killHigh;
    killHigh.isoHigh = minFxIsolator;
    CHECK(gainAt(killHigh, 8'000.0, 0.3F) < 0.2 && gainAt(killHigh, 100.0, 0.3F) > 0.9);
    MasterFxSettings boostMid;
    boostMid.isoMid = maxFxIsolator;
    const auto mid = gainAt(boostMid, 900.0, 0.1F);
    CHECK(mid > 1.6 && mid < 2.1); // about +6 dB
    // Turning every band back to 0 dB returns to the bit-exact bypass after the fade.
    MasterFx toggled;
    CHECK(toggled.prepare(rate, 512) && toggled.apply(killLow));
    auto warm = noise(4'000, 22);
    run(toggled, warm);
    CHECK(toggled.apply(flat));
    // Two seconds: the isolator fade (10 ms) and the limiter release (the phase-shifted
    // noise above peaks over 0 dBFS; its exponential release needs ~1.4 s to land on 1).
    std::vector<float> fade(rate * 2 * 2, 0.0F);
    run(toggled, fade);
    CHECK(!toggled.active());
    auto after = noise(4'000, 23);
    const auto expected = after;
    run(toggled, after);
    CHECK(after == expected);
    return true;
}

// FX-05: DJFX stutters the last note value and reverses the past while held.
bool djfx() {
    MasterFxSettings settings;
    settings.djfx = static_cast<int>(DjfxMode::Stutter16);
    MasterFx fx;
    CHECK(fx.prepare(rate, 512) && fx.apply(settings));
    fx.setTempo(120); // 1/16 = 6 000 frames
    auto ramp_ = std::vector<float>(48'000 * 2);
    for (std::size_t i = 0; i < 48'000; ++i) {
        ramp_[i * 2] = ramp_[i * 2 + 1] = static_cast<float>(i) / 48'000.0F * 0.5F;
    }
    auto before = ramp_;
    run(fx, before); // idle: records, passes through unchanged
    CHECK(before == ramp_);
    fx.setMomentary(true);
    std::vector<float> held(24'000 * 2, 0.0F); // silence in: the output is the stutter
    run(fx, held);
    // After the 5 ms fade, one repeat later the output repeats itself.
    for (std::size_t i = 1'000; i < 12'000; ++i) {
        CHECK(std::fabs(held[i * 2] - held[(i + 6'000) * 2]) < 1e-6F);
    }
    CHECK(held[3'000 * 2] > 0.4F); // it plays the recent (loud) end of the ramp
    fx.setMomentary(false);
    std::vector<float> released(2'000 * 2, 0.0F);
    run(fx, released);
    CHECK(released[1'000 * 2] == 0.0F); // back to the dry (silent) input after the fade
    // Reverse plays the recorded ramp backwards: decreasing values.
    settings.djfx = static_cast<int>(DjfxMode::Reverse);
    MasterFx reverse;
    CHECK(reverse.prepare(rate, 512) && reverse.apply(settings));
    auto recorded = ramp_;
    run(reverse, recorded);
    reverse.setMomentary(true);
    std::vector<float> backwards(4'000 * 2, 0.0F);
    run(reverse, backwards);
    for (std::size_t i = 600; i < 4'000; ++i) {
        CHECK(backwards[i * 2] < backwards[(i - 1) * 2] + 1e-7F);
    }
    // With DJFX off the button does nothing.
    MasterFx off;
    CHECK(off.prepare(rate, 512) && off.apply(MasterFxSettings{}));
    off.setMomentary(true);
    auto untouched = noise(2'000, 31);
    const auto copy = untouched;
    run(off, untouched);
    CHECK(untouched == copy);
    return true;
}

// Not a pass/fail test: prints the cost of the full chain on this machine.
void benchmark() {
    MasterFx fx;
    if (!fx.prepare(rate, 512) || !fx.apply({30, 60, 8, 2, 3, 70, 60, 70, 50, 80, 40, 30, 50, 30, 60})) {
        return;
    }
    auto samples = noise(rate * 10, 4);
    const auto start = std::chrono::steady_clock::now();
    run(fx, samples, 128);
    const auto seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::printf("master fx, every stage on: %.3f s for 10 s of stereo audio (%.2f %% of real time)\n", seconds,
                seconds * 10.0);
}
}

int main(int argc, char** argv) {
    if (argc > 1 && std::string_view{argv[1]} == "--bench") {
        benchmark();
        return 0;
    }
    const bool ok = settingsAndPacking() && prepareAndRejection() && bypassIsBitExact() && filterResponse() &&
                    crusher() && limiterAndClamp() && nonFiniteInput() && clickFreeChanges() &&
                    deterministicWithoutHeap() && vinyl() && tape() && wow() && noiseStages() &&
                    dustyFadesWithoutClicks() && delayEchoes() && delayExtremeFeedbackDecays() &&
                    delayTimeGlides() && reverbTail() && spaceFadesWithoutClicks() && delaySync() && isolator() &&
                    djfx();
    return ok ? 0 : 1;
}
