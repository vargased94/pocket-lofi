#include "core/loudness.hpp"

#include <cmath>
#include <cstdio>
#include <numbers>
#include <vector>

namespace {
using namespace pocket_lofi;

#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition); \
            return false;                                                                \
        }                                                                                \
    } while (false)

bool near(double a, double b, double tolerance) { return std::fabs(a - b) <= tolerance; }

// Interleaved stereo sine; a zero amplitude leaves that channel silent.
std::vector<float> sine(int rate, double seconds, double hz, float left, float right) {
    const auto frames = static_cast<std::size_t>(seconds * rate);
    std::vector<float> out(frames * 2);
    for (std::size_t i = 0; i < frames; ++i) {
        const auto v = static_cast<float>(std::sin(2.0 * std::numbers::pi * hz * static_cast<double>(i) / rate));
        out[i * 2] = v * left;
        out[i * 2 + 1] = v * right;
    }
    return out;
}

double integrated(const std::vector<float>& samples, int rate) {
    KWeighting weighting;
    weighting.prepare(rate);
    const auto bucket = static_cast<std::size_t>(rate / 10);
    std::vector<double> buckets;
    for (std::size_t start = 0; start + bucket <= samples.size() / 2; start += bucket) {
        buckets.push_back(weighting.sumSquares(samples.data() + start * 2, samples.data() + start * 2 + 1, bucket, 2) /
                          static_cast<double>(bucket));
    }
    return integratedLufs(buckets);
}

bool coefficients() {
    // ITU-R BS.1770-4, table 1 and 2 (48 kHz).
    const auto f = kWeightingFilters(48'000.0);
    CHECK(near(f.shelf.b0, 1.53512485958697, 1e-6) && near(f.shelf.b1, -2.69169618940638, 1e-6) &&
          near(f.shelf.b2, 1.19839281085285, 1e-6) && near(f.shelf.a1, -1.69065929318241, 1e-6) &&
          near(f.shelf.a2, 0.73248077421585, 1e-6));
    CHECK(near(f.highPass.b0, 1.0, 1e-12) && near(f.highPass.b1, -2.0, 1e-12) && near(f.highPass.b2, 1.0, 1e-12) &&
          near(f.highPass.a1, -1.99004745483398, 1e-6) && near(f.highPass.a2, 0.99007225036621, 1e-6));
    return true;
}

bool referenceTones() {
    // BS.1770: a 0 dBFS 997 Hz sine in one channel reads -3.01 LKFS; both channels 0.
    CHECK(near(integrated(sine(48'000, 10.0, 997.0, 1.0F, 0.0F), 48'000), -3.01, 0.05));
    CHECK(near(integrated(sine(48'000, 10.0, 997.0, 1.0F, 1.0F), 48'000), 0.0, 0.05));
    // The weighting is derived for any rate, not only 48 kHz.
    CHECK(near(integrated(sine(44'100, 10.0, 997.0, 1.0F, 0.0F), 44'100), -3.01, 0.05));
    // -20 dB in amplitude is -20 LU.
    CHECK(near(integrated(sine(48'000, 10.0, 997.0, 0.1F, 0.1F), 48'000), -20.0, 0.05));
    // Very low frequencies are filtered out by the high-pass.
    CHECK(integrated(sine(48'000, 10.0, 15.0, 1.0F, 1.0F), 48'000) < -8.0);
    return true;
}

bool gating() {
    // Silence is gated out (absolute gate): half silence still reads the tone. The
    // three 400 ms blocks that straddle the edge are partly filled and pass both
    // gates, as BS.1770 specifies, so the result sits about 0.13 LU below -20.
    auto tone = sine(48'000, 5.0, 997.0, 0.1F, 0.1F);
    tone.resize(tone.size() * 2, 0.0F);
    CHECK(near(integrated(tone, 48'000), -20.0, 0.2));
    // A passage 30 LU below the rest is under the relative gate.
    auto loud = sine(48'000, 5.0, 997.0, 0.316F, 0.316F);  // about -10 LUFS
    const auto quiet = sine(48'000, 5.0, 997.0, 0.01F, 0.01F); // about -40 LUFS
    loud.insert(loud.end(), quiet.begin(), quiet.end());
    CHECK(near(integrated(loud, 48'000), -10.0, 0.2));
    CHECK(integratedLufs({}) == silentLufs);
    const std::vector<double> silent(100, 0.0);
    CHECK(integratedLufs(silent) == silentLufs);
    return true;
}

bool meter() {
    LevelMeter meter;
    meter.configure(48'000);
    CHECK(meter.momentaryLufs() == silentLufs && meter.peak(0) == 0.0F && !meter.limiting());
    KWeighting weighting;
    weighting.prepare(48'000);
    const auto tone = sine(48'000, 4.0, 997.0, 0.5F, 0.5F);
    for (std::size_t start = 0; start < tone.size() / 2; start += 128) {
        MeterBlock block;
        block.frames = 128;
        block.kSumSquares = weighting.sumSquares(tone.data() + start * 2, tone.data() + start * 2 + 1, 128, 2);
        block.peakLeft = block.peakRight = 0.5F;
        meter.add(block);
    }
    const double expected = 20.0 * std::log10(0.5);
    CHECK(near(meter.momentaryLufs(), expected, 0.1) && near(meter.shortTermLufs(), expected, 0.1));
    CHECK(near(meter.peak(0), 0.5, 1e-6) && near(meter.peakHold(), 0.5, 1e-6));
    // One second of silence: the bars fall 20 dB, the hold stays, loudness drops.
    MeterBlock silence;
    silence.frames = 128;
    for (int i = 0; i < 375; ++i) {
        meter.add(silence);
    }
    CHECK(near(20.0 * std::log10(meter.peak(0)), expected - 20.0, 0.2));
    CHECK(near(meter.peakHold(), 0.5, 1e-6) && meter.momentaryLufs() == silentLufs);
    CHECK(meter.shortTermLufs() > expected - 6.0); // 2 of the last 3 s still carry the tone
    // After the 2 s hold the tick falls too.
    for (int i = 0; i < 375 * 2; ++i) {
        meter.add(silence);
    }
    CHECK(meter.peakHold() == 0.0F && meter.shortTermLufs() == silentLufs);
    // LIM lights for one second after the limiter acts.
    MeterBlock limited = silence;
    limited.limiterEnvelope = 0.8F;
    meter.add(limited);
    CHECK(meter.limiting());
    for (int i = 0; i < 374; ++i) {
        meter.add(silence);
    }
    CHECK(meter.limiting());
    meter.add(silence);
    meter.add(silence);
    CHECK(!meter.limiting());
    // Per-pad peaks (MT-02) fall like the bars.
    MeterBlock hit = silence;
    hit.padPeaks[7] = 0.5F;
    meter.add(hit);
    CHECK(near(meter.padPeak(7), 0.5, 1e-6) && meter.padPeak(6) == 0.0F && meter.padPeak(64) == 0.0F);
    for (int i = 0; i < 375; ++i) {
        meter.add(silence);
    }
    CHECK(near(20.0 * std::log10(meter.padPeak(7)), 20.0 * std::log10(0.5) - 20.0, 0.2));
    // Non-finite input and empty blocks are ignored.
    MeterBlock bad;
    bad.frames = 128;
    bad.peakLeft = std::numeric_limits<float>::quiet_NaN();
    bad.kSumSquares = std::numeric_limits<double>::infinity();
    meter.add(bad);
    meter.add(MeterBlock{});
    CHECK(std::isfinite(meter.peak(0)) && meter.momentaryLufs() == silentLufs);
    return true;
}
}

int main() {
    return coefficients() && referenceTones() && gating() && meter() ? 0 : 1;
}
