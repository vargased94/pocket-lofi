#include "core/mixer.hpp"
#include "core/seqlock.hpp"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <thread>

namespace {
using namespace pocket_lofi;

#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition); \
            return false;                                                                \
        }                                                                                \
    } while (false)

bool near(float a, double b) { return std::fabs(static_cast<double>(a) - b) < 1e-6; }

bool packing() {
    MixerSettings settings;
    CHECK(settings.valid() && !settings.anySolo());
    MixerSettings out;
    out.pads[3].mute = true;
    CHECK(MixerSettings::unpack(settings.pack(), out) && out == settings);
    // Extremes and a mixture spread over every word.
    for (std::size_t pad = 0; pad < performPadCount; ++pad) {
        auto& channel = settings.pads[pad];
        channel.volumeDb = pad % 3 == 0 ? minPadVolumeDb : pad % 3 == 1 ? maxPadVolumeDb : -7;
        channel.pan = pad % 4 == 0 ? minPadPan : pad % 4 == 1 ? maxPadPan : pad % 4 == 2 ? 0 : 35;
        channel.mute = pad % 5 == 0;
        channel.solo = pad % 7 == 0;
        channel.lowCut = padLowCuts[pad % padLowCuts.size()];
        channel.bus = static_cast<int>(pad % 4);
    }
    settings.buses[0] = {-12, true, 40, 0};
    settings.buses[2] = {6, false, maxBusFilter, maxBusDrive};
    CHECK(settings.valid() && MixerSettings::unpack(settings.pack(), out) && out == settings);
    // Out-of-range fields and spare bits are refused and leave the result unchanged.
    const auto good = settings.pack();
    auto bad = good;
    bad[0] = (bad[0] & ~std::uint64_t{0x3f}) | 55U; // volume +7
    CHECK(!MixerSettings::unpack(bad, out) && out == settings);
    bad = good;
    bad[5] = (bad[5] & ~(std::uint64_t{0x7f} << 6)) | (std::uint64_t{101} << 6); // pan +51
    CHECK(!MixerSettings::unpack(bad, out) && out == settings);
    bad = good;
    bad[3] = (bad[3] & ~(std::uint64_t{0xf} << 15)) | (std::uint64_t{15} << 15); // low-cut index 15 of 0..14
    CHECK(!MixerSettings::unpack(bad, out) && out == settings);
    bad = good;
    bad[MixerSettings::padWordCount - 1] |= std::uint64_t{1} << 63; // spare bit of the last pad
    CHECK(!MixerSettings::unpack(bad, out) && out == settings);
    bad = good;
    bad[MixerSettings::padWordCount] |= std::uint64_t{0x7f} << 7; // bus A filter 127
    CHECK(!MixerSettings::unpack(bad, out) && out == settings);
    bad = good;
    bad[MixerSettings::padWordCount] |= std::uint64_t{1} << 63; // spare bit of the bus word
    CHECK(!MixerSettings::unpack(bad, out) && out == settings);
    PadChannel channel;
    channel.volumeDb = 7;
    CHECK(!channel.valid());
    channel = {0, -51, false, false};
    CHECK(!channel.valid());
    channel = {0, 0, false, false, 90}; // not in the list
    CHECK(!channel.valid() && lowCutIndex(90) < 0 && lowCutIndex(800) == 14 && lowCutIndex(0) == 0);
    return true;
}

bool gainsAndPolicy() {
    MixerSettings settings;
    // Defaults are exactly unity, so channels do not change the existing mix.
    CHECK((channelGains(settings, 0) == ChannelGains{1.0F, 1.0F}));
    settings.pads[0].volumeDb = -6;
    CHECK(near(channelGains(settings, 0).left, std::pow(10.0, -6.0 / 20.0)));
    settings.pads[0] = {0, minPadPan, false, false};
    CHECK((channelGains(settings, 0) == ChannelGains{static_cast<float>(std::sqrt(2.0)), 0.0F}));
    settings.pads[0] = {0, maxPadPan, false, false};
    CHECK((channelGains(settings, 0) == ChannelGains{0.0F, static_cast<float>(std::sqrt(2.0))}));
    // Constant power: left^2 + right^2 stays 2 (the centre's 1 + 1) across the range.
    for (int pan = minPadPan; pan <= maxPadPan; ++pan) {
        settings.pads[1] = {0, pan, false, false};
        const auto gains = channelGains(settings, 1);
        CHECK(std::fabs(gains.left * gains.left + gains.right * gains.right - 2.0F) < 1e-5F);
    }
    // Mute always wins; while any pad is soloed only soloed, unmuted pads sound.
    MixerSettings policy;
    policy.pads[2].mute = true;
    CHECK(!policy.audible(2) && policy.audible(3) && (channelGains(policy, 2) == ChannelGains{0.0F, 0.0F}));
    policy.pads[4].solo = true;
    CHECK(policy.anySolo() && policy.audible(4) && !policy.audible(3) && !policy.audible(2));
    policy.pads[2].solo = true; // muted and soloed: still silent
    CHECK(!policy.audible(2) && policy.audible(4));
    policy.pads[4].solo = false;
    policy.pads[2].solo = false;
    CHECK(!policy.anySolo() && policy.audible(3) && !policy.audible(2) && !policy.audible(performPadCount));
    return true;
}

// A reader never sees words from two different publications.
bool seqlockUnderContention() {
    using Lock = SeqlockWords<16>;
    Lock lock;
    std::atomic<bool> done{false};
    std::atomic<std::uint64_t> torn{0};
    std::atomic<std::uint64_t> mixed{0};
    std::atomic<std::uint64_t> reads{0};
    std::thread reader([&] {
        Lock::Words words{};
        while (!done.load(std::memory_order_acquire)) {
            if (!lock.read(words)) {
                torn.fetch_add(1, std::memory_order_relaxed);
                continue;
            }
            reads.fetch_add(1, std::memory_order_relaxed);
            for (const auto word : words) {
                if (word != words[0]) {
                    mixed.fetch_add(1, std::memory_order_relaxed);
                    break;
                }
            }
        }
    });
    Lock::Words value{};
    for (std::uint64_t i = 1; i <= 200'000; ++i) {
        value.fill(i);
        lock.publish(value);
        if (i % 16 == 0) {
            std::this_thread::yield(); // main publishes rarely; let the reader in
        }
    }
    done.store(true, std::memory_order_release);
    reader.join();
    Lock::Words last{};
    CHECK(lock.read(last) && last[0] == 200'000 && last[15] == 200'000);
    CHECK(mixed.load() == 0 && reads.load() > 0);
    std::printf("seqlock: %llu consistent reads, %llu torn reads dropped\n",
                static_cast<unsigned long long>(reads.load()), static_cast<unsigned long long>(torn.load()));
    return true;
}
}

int main() {
    return packing() && gainsAndPolicy() && seqlockUnderContention() ? 0 : 1;
}
