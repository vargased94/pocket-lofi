#include "core/sound_profile.hpp"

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

constexpr int rate = 48'000;

std::vector<float> run(SoundProfile profile, const std::vector<float>& input) {
    const auto coefficients = soundProfileCoefficients(rate);
    SoundProfileState state;
    std::vector<float> out(input.size());
    for (std::size_t i = 0; i < input.size(); ++i) {
        float l = input[i];
        float r = -input[i];
        applySoundProfile(profile, coefficients, state, l, r);
        out[i] = l;
        if (r != -l && profile != SoundProfile::Analog) {
            out[i] = std::nanf(""); // channels must stay symmetric for a symmetric profile
        }
    }
    return out;
}

std::vector<float> sine(double hz, float amplitude, std::size_t frames = 48'000) {
    std::vector<float> s(frames);
    for (std::size_t i = 0; i < frames; ++i) {
        s[i] = amplitude * static_cast<float>(std::sin(2.0 * std::numbers::pi * hz * static_cast<double>(i) / rate));
    }
    return s;
}

double rms(const std::vector<float>& s, std::size_t from) {
    double sum = 0.0;
    for (std::size_t i = from; i < s.size(); ++i) {
        sum += static_cast<double>(s[i]) * s[i];
    }
    return std::sqrt(sum / static_cast<double>(s.size() - from));
}

bool namesAndCodes() {
    CHECK(soundProfileCount == 4 && soundProfileNames[0] == "CLEAN" && soundProfileNames[3] == "ANALOG");
    for (std::size_t i = 0; i < soundProfileCount; ++i) {
        CHECK(soundProfileFromCode(soundProfileCodes[i]) == static_cast<SoundProfile>(i));
    }
    CHECK(!soundProfileFromCode('X') && !soundProfileFromCode('c'));
    return true;
}

bool clean() {
    const auto input = sine(997.0, 0.8F);
    const auto out = run(SoundProfile::Clean, input);
    CHECK(out == input);
    return true;
}

bool digital() {
    // 8 bits on a 1/128 grid, held at 22.05 kHz: at most ~46 % of frames change.
    const auto input = sine(3'000.0, 0.9F);
    const auto out = run(SoundProfile::Digital, input);
    std::size_t changes = 0;
    for (std::size_t i = 0; i < out.size(); ++i) {
        CHECK(std::isfinite(out[i]) && std::fabs(out[i] * 128.0F - std::round(out[i] * 128.0F)) < 1e-5F);
        changes += i > 0 && out[i] != out[i - 1] ? 1 : 0;
    }
    CHECK(changes <= out.size() * 22'050 / rate + 1 && changes > out.size() / 4);
    return true;
}

bool vintage() {
    // The 9 kHz low-pass (plus the hold) darkens highs much more than mids.
    const auto mid = rms(run(SoundProfile::Vintage, sine(1'000.0, 0.5F)), 4'800) / rms(sine(1'000.0, 0.5F), 4'800);
    const auto high = rms(run(SoundProfile::Vintage, sine(16'000.0, 0.5F)), 4'800) /
                      rms(sine(16'000.0, 0.5F), 4'800);
    CHECK(mid > 0.9 && mid < 1.05 && high < 0.6 * mid);
    // The anti-alias low-pass keeps highs from folding back: 20 kHz stays well down.
    const auto top = rms(run(SoundProfile::Vintage, sine(20'000.0, 0.5F)), 4'800) / rms(sine(20'000.0, 0.5F), 4'800);
    CHECK(top < 0.5 * mid);
    // A settled DC passes both low-passes and lands on the 12-bit grid.
    std::vector<float> dc(9'600, 0.3001F);
    const auto out = run(SoundProfile::Vintage, dc);
    CHECK(std::fabs(out.back() - std::round(0.3001F * 2048.0F) / 2048.0F) < 1e-5F);
    return true;
}

bool analog() {
    // Silence stays silent; full-scale peaks are softened; output stays bounded.
    const std::vector<float> silence(4'800, 0.0F);
    for (const auto v : run(SoundProfile::Analog, silence)) {
        CHECK(v == 0.0F);
    }
    const auto loud = run(SoundProfile::Analog, sine(200.0, 0.95F));
    float peak = 0.0F;
    for (const auto v : loud) {
        CHECK(std::isfinite(v));
        peak = std::max(peak, std::fabs(v));
    }
    CHECK(peak < 0.9F && peak > 0.5F);
    // Quiet signals pass almost unchanged (unity small-signal gain).
    const auto quiet = rms(run(SoundProfile::Analog, sine(200.0, 0.01F)), 4'800) / rms(sine(200.0, 0.01F), 4'800);
    CHECK(quiet > 0.95 && quiet < 1.05);
    return true;
}

bool otherRates() {
    // Coefficients follow the rate; a hold rate above it is disabled, not inverted.
    const auto c44 = soundProfileCoefficients(44'100);
    const auto c16 = soundProfileCoefficients(16'000);
    CHECK(c44.holdStep[1] > soundProfileCoefficients(rate).holdStep[1]);
    CHECK(c16.holdStep[1] == 0.0F && c16.holdStep[2] == 0.0F && c16.levels[2] == 128.0F);
    return true;
}
}

int main() {
    return namesAndCodes() && clean() && digital() && vintage() && analog() && otherRates() ? 0 : 1;
}
