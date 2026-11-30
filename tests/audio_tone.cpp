#include "audio/diagnostic_tone.hpp"
#include "audio/wav_clip.hpp"
#include "storage/perform_kit.hpp"
#include "ui/desktop_library.hpp"

#include <SDL.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <new>
#include <string_view>
#include <thread>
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
using pocket_lofi::audio::AudioOutput;
using pocket_lofi::audio::DiagnosticTone;

float maxAbs(const float* samples, std::size_t firstFrame, std::size_t frameCount) {
    float peak = 0.0F;
    for (std::size_t frame = firstFrame; frame < firstFrame + frameCount; ++frame) {
        peak = std::max(peak, std::abs(samples[frame * 2]));
        peak = std::max(peak, std::abs(samples[frame * 2 + 1]));
    }
    return peak;
}

bool toneValidation() {
    DiagnosticTone tone;
    if (tone.prepare(0, 440.0, 48000, 480) ||
        tone.prepare(48000, std::numeric_limits<double>::quiet_NaN(), 48000, 480) ||
        tone.prepare(48000, std::numeric_limits<double>::infinity(), 48000, 480) ||
        tone.prepare(48000, -1.0, 48000, 480) ||
        tone.prepare(48000, 24000.0, 48000, 480) ||
        tone.prepare(48000, 440.0, 0, 0) ||
        tone.prepare(48000, 440.0, 100, 51)) {
        return false;
    }
    return tone.prepare(48000, DiagnosticTone::frequencyHz, 48000, 480);
}

bool toneCallback() {
    DiagnosticTone tone;
    constexpr std::size_t totalFrames = 48000;
    constexpr std::size_t fadeFrames = 480;
    if (!tone.prepare(48000, DiagnosticTone::frequencyHz, totalFrames, fadeFrames)) {
        return false;
    }

    std::vector<float> output(totalFrames * 2, 1.0F);
    tone.requestStart();
    tone.requestStart(); // Multiple pending triggers coalesce.
    heapOperations.store(0, std::memory_order_relaxed);
    watchHeap.store(true, std::memory_order_relaxed);
    for (std::size_t offset = 0; offset < totalFrames;) {
        const auto frames = std::min<std::size_t>(257, totalFrames - offset);
        const auto bytes = static_cast<int>(frames * 2 * sizeof(float));
        DiagnosticTone::callback(&tone,
                                 reinterpret_cast<Uint8*>(output.data() + offset * 2),
                                 bytes);
        offset += frames;
    }
    watchHeap.store(false, std::memory_order_relaxed);

    const auto peak = maxAbs(output.data(), 0, totalFrames);
    if (heapOperations.load(std::memory_order_relaxed) != 0 ||
        output.front() != 0.0F || output[1] != 0.0F ||
        output[(totalFrames - 1) * 2] != 0.0F ||
        output[(totalFrames - 1) * 2 + 1] != 0.0F ||
        maxAbs(output.data(), 0, fadeFrames / 2) > DiagnosticTone::peakAmplitude / 2.0F ||
        maxAbs(output.data(), totalFrames - fadeFrames / 2, fadeFrames / 2) > DiagnosticTone::peakAmplitude / 2.0F ||
        peak < DiagnosticTone::peakAmplitude - 0.001F ||
        peak > DiagnosticTone::peakAmplitude + 0.000001F) {
        return false;
    }

    for (std::size_t frame = 0; frame < totalFrames; ++frame) {
        if (!std::isfinite(output[frame * 2]) || !std::isfinite(output[frame * 2 + 1]) ||
            output[frame * 2] != output[frame * 2 + 1] ||
            std::abs(output[frame * 2]) > DiagnosticTone::peakAmplitude) {
            return false;
        }
    }

    std::array<float, 32> silence{};
    silence.fill(1.0F);
    DiagnosticTone::callback(&tone, reinterpret_cast<Uint8*>(silence.data()),
                             static_cast<int>(silence.size() * sizeof(float)));
    if (!std::all_of(silence.begin(), silence.end(), [](float value) { return value == 0.0F; })) {
        return false;
    }

    std::array<Uint8, 9> malformed{};
    malformed.fill(0xff);
    DiagnosticTone::callback(nullptr, malformed.data(), static_cast<int>(malformed.size()));
    return std::all_of(malformed.begin(), malformed.end(), [](Uint8 value) { return value == 0; });
}

void writeU16(std::vector<Uint8>& bytes, std::size_t offset, std::uint16_t value) {
    bytes[offset] = static_cast<Uint8>(value & 0xffU);
    bytes[offset + 1] = static_cast<Uint8>(value >> 8);
}

void writeU32(std::vector<Uint8>& bytes, std::size_t offset, std::uint32_t value) {
    bytes[offset] = static_cast<Uint8>(value & 0xffU);
    bytes[offset + 1] = static_cast<Uint8>((value >> 8) & 0xffU);
    bytes[offset + 2] = static_cast<Uint8>((value >> 16) & 0xffU);
    bytes[offset + 3] = static_cast<Uint8>(value >> 24);
}

struct WavFixture {
    static constexpr auto path = "audio-tone-fixture.wav";
    static constexpr auto oversizedPath = "audio-tone-oversized.wav";

    ~WavFixture() {
        std::error_code error;
        std::filesystem::remove(path, error);
        std::filesystem::remove(oversizedPath, error);
    }

    bool prepare() const {
        const auto wav = pocket_lofi::audio::makeSyntheticPcm16Wav();
        std::ofstream file{path, std::ios::binary | std::ios::trunc};
        file.write(reinterpret_cast<const char*>(wav.data()),
                   static_cast<std::streamsize>(wav.size()));
        file.close();

        std::ofstream oversized{oversizedPath, std::ios::binary | std::ios::trunc};
        oversized.seekp(1024 * 1024);
        oversized.put('x');
        oversized.close();
        return file.good() && oversized.good();
    }
};

bool wavLoadingAndPlayback() {
    const auto validWav = pocket_lofi::audio::makeSyntheticPcm16Wav();
    pocket_lofi::audio::WavClip clip;
    if (!clip.loadPcm16File(WavFixture::path, 48000)) {
        std::fprintf(stderr, "Generated PCM16 WAV was rejected\n");
        return false;
    }
    const auto validFrames = clip.frames();
    if (validFrames < 11'900 || validFrames > 12'100 || clip.loadPcm16(validWav, 0) ||
        clip.loadPcm16File("", 48000) || clip.loadPcm16File(".", 48000) ||
        clip.loadPcm16File(WavFixture::oversizedPath, 48000) || clip.frames() != validFrames) {
        std::fprintf(stderr, "WAV frame count/output-rate check failed: %zu\n", validFrames);
        return false;
    }

    auto truncated = validWav;
    truncated.pop_back();
    if (clip.loadPcm16(truncated, 48000)) {
        std::fprintf(stderr, "Truncated WAV was accepted\n");
        return false;
    }

    constexpr std::uint32_t sourceFrames = 5'513;
    constexpr std::uint32_t sampleRate = 22'050;
    constexpr std::uint32_t dataBytes = sourceFrames * static_cast<std::uint32_t>(sizeof(float));
    std::vector<Uint8> unsupported(44 + dataBytes, 0);
    std::memcpy(unsupported.data(), validWav.data(), 44);
    writeU32(unsupported, 4, static_cast<std::uint32_t>(unsupported.size() - 8));
    writeU16(unsupported, 20, 3); // IEEE float WAVE, not accepted by this PCM16 loader.
    writeU32(unsupported, 28, sampleRate * static_cast<std::uint32_t>(sizeof(float)));
    writeU16(unsupported, 32, static_cast<std::uint16_t>(sizeof(float)));
    writeU16(unsupported, 34, 32);
    writeU32(unsupported, 40, dataBytes);
    if (clip.loadPcm16(unsupported, 48000) || clip.frames() != validFrames) {
        std::fprintf(stderr, "Unsupported WAV check failed\n");
        return false;
    }

    std::vector<float> rendered((validFrames + 32) * 2, 1.0F);
    std::size_t cursor = 0;
    heapOperations.store(0, std::memory_order_relaxed);
    watchHeap.store(true, std::memory_order_relaxed);
    clip.render(rendered.data(), validFrames + 32, cursor);
    watchHeap.store(false, std::memory_order_relaxed);

    float peak = 0.0F;
    for (std::size_t frame = 0; frame < validFrames; ++frame) {
        const auto left = rendered[frame * 2];
        const auto right = rendered[frame * 2 + 1];
        if (!std::isfinite(left) || !std::isfinite(right) || left != right || std::abs(left) > 0.07F) {
            std::fprintf(stderr, "WAV rendered sample invalid at %zu: %f %f\n", frame, left, right);
            return false;
        }
        peak = std::max(peak, std::abs(left));
    }
    if (!(cursor == validFrames && peak > 0.05F &&
           heapOperations.load(std::memory_order_relaxed) == 0 &&
           std::all_of(rendered.end() - 64, rendered.end(), [](float value) { return value == 0.0F; }))) {
        std::fprintf(stderr, "WAV render summary failed: cursor=%zu frames=%zu peak=%f heap=%u tail=%d\n",
                     cursor, validFrames, peak, heapOperations.load(std::memory_order_relaxed),
                     std::all_of(rendered.end() - 64, rendered.end(), [](float value) { return value == 0.0F; }));
        return false;
    }
    return true;
}

bool padVoicesMixAndRetrigger() {
    using pocket_lofi::audio::PadVoices;
    using pocket_lofi::audio::WavClip;
    auto wav = pocket_lofi::audio::makeSyntheticPcm16Wav();
    wav.resize(44 + 8);
    writeU32(wav, 4, static_cast<std::uint32_t>(wav.size() - 8));
    writeU32(wav, 24, 48000);
    writeU32(wav, 28, 96000);
    writeU32(wav, 40, 8);
    for (std::size_t frame = 0; frame < 4; ++frame) {
        writeU16(wav, 44 + frame * 2, static_cast<std::uint16_t>(8192 * frame));
    }

    WavClip fallback;
    PadVoices::Clips clips{};
    WavClip localClip;
    if (!fallback.loadPcm16(wav, 48000)) {
        return false;
    }
    std::array<pocket_lofi::audio::WaveformColumn, 2> waveform{};
    fallback.summarize(waveform);
    std::array<pocket_lofi::audio::WaveformColumn, 8> detailed{};
    fallback.summarize(detailed);
    if (waveform[0].minimum != 0.0F || waveform[0].maximum != 0.25F ||
        waveform[1].minimum != 0.0F || waveform[1].maximum != 0.75F ||
        detailed.front().maximum != 0.0F || detailed.back().maximum != 0.75F) {
        return false;
    }
    for (std::size_t frame = 0; frame < 4; ++frame) {
        writeU16(wav, 44 + frame * 2, 16384);
    }
    if (!localClip.loadPcm16(wav, 48000)) {
        return false;
    }

    clips[0] = &localClip;
    PadVoices voices;
    std::array<float, 4> start{};
    std::array<float, 6> retrigger{};
    std::array<float, 8> tails{};
    std::array<float, 8> allPads{};
    std::array<float, 8> lastPad{};
    PadVoices crossBank;
    std::array<float, 2> firstBank{};
    std::array<float, 4> layeredBanks{};
    heapOperations.store(0, std::memory_order_relaxed);
    watchHeap.store(true, std::memory_order_relaxed);
    voices.render(start.data(), 2, 0b0011, clips, fallback);
    voices.render(retrigger.data(), 3, 0b0001, clips, fallback);
    voices.render(tails.data(), 4, 0, clips, fallback);
    voices.render(allPads.data(), 4, ~std::uint64_t{0}, clips, fallback);
    voices.render(lastPad.data(), 4, std::uint64_t{1} << (PadVoices::count - 1), clips, fallback);
    crossBank.render(firstBank.data(), 1, 1, clips, fallback);
    crossBank.render(layeredBanks.data(), 2, std::uint64_t{1} << pocket_lofi::performBankSize, clips, fallback);
    watchHeap.store(false, std::memory_order_relaxed);
    return heapOperations.load(std::memory_order_relaxed) == 0 &&
           start == std::array{0.25F, 0.25F, 0.375F, 0.375F} &&
           retrigger == std::array{0.5F, 0.5F, 0.625F, 0.625F, 0.25F, 0.25F} &&
           tails == std::array{0.25F, 0.25F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F} &&
           allPads == std::array{0.25F, 0.25F, 1.0F, 1.0F, 1.0F, 1.0F, 1.0F, 1.0F} &&
           lastPad == std::array{0.0F, 0.0F, 0.125F, 0.125F, 0.25F, 0.25F, 0.375F, 0.375F} &&
           firstBank == std::array{0.25F, 0.25F} &&
           layeredBanks == std::array{0.25F, 0.25F, 0.375F, 0.375F};
}

bool kitRoundTripAndRejection() {
    namespace fs = std::filesystem;
    using namespace pocket_lofi::storage;
    constexpr auto scratch = "audio-test-kit-work";
    if (!fs::create_directory(scratch)) {
        return false;
    }
    struct Cleanup {
        const char* path;
        ~Cleanup() {
            std::error_code error;
            fs::remove_all(path, error);
        }
    } cleanup{scratch};

    const auto kit = (fs::path{scratch} / "saved").string();
    const auto incomplete = (fs::path{scratch} / "incomplete").string();
    const auto missing = (fs::path{scratch} / "missing.wav").string();
    pocket_lofi::PerformWavPaths paths{};
    paths.front() = paths.back() = WavFixture::path;
    std::string error;
    KitPaths loaded{};
    if (!savePerformKit(kit.c_str(), paths, error) ||
        savePerformKit(kit.c_str(), paths, error) ||
        !loadPerformKit(kit.c_str(), loaded, error)) {
        return false;
    }
    const auto source = pocket_lofi::audio::readWavFile(WavFixture::path);
    if (loaded.front().empty() || !loaded[1].empty() || loaded.back().empty() ||
        pocket_lofi::audio::readWavFile(loaded.front().c_str()) != source ||
        pocket_lofi::audio::readWavFile(loaded.back().c_str()) != source) {
        return false;
    }
    paths.back() = missing.c_str();
    if (savePerformKit(incomplete.c_str(), paths, error) || fs::exists(incomplete) ||
        loadPerformKit(incomplete.c_str(), loaded, error) ||
        !fs::remove(loaded.back())) {
        return false;
    }
    return !loadPerformKit(kit.c_str(), loaded, error) &&
           error == "Invalid or missing kit entry: D16.wav" &&
           pocket_lofi::audio::readWavFile(WavFixture::path) == source;
}

bool desktopKitWorkflow() {
    namespace fs = std::filesystem;
    using namespace pocket_lofi;
    using namespace pocket_lofi::ui;
    constexpr auto scratch = "desktop-workflow-test";
    if (!fs::create_directory(scratch)) {
        return false;
    }
    struct Cleanup {
        ~Cleanup() {
            std::error_code error;
            fs::remove_all("desktop-workflow-test", error);
        }
    } cleanup;

    std::string error;
    const auto folders = prepareDataFolders(scratch, error);
    if (!folders) {
        return false;
    }
    const auto source = folders->samples / "Test Sample.WAV";
    if (!fs::copy_file(WavFixture::path, source)) {
        return false;
    }
    const auto outside = folders->root / "samples-other" / "Outside.wav";
    if (!fs::create_directory(outside.parent_path()) || !fs::copy_file(source, outside) ||
        resolveInside(folders->samples, outside) ||
        resolveInside(folders->samples, folders->root)) {
        return false;
    }
    std::error_code linkError;
    const auto escaped = folders->samples / "Escaped.wav";
    fs::create_symlink(outside, escaped, linkError);
    if (!linkError && resolveInside(folders->samples, escaped)) {
        return false;
    }
    const auto original = audio::readWavFile(source.string().c_str());
    const auto bad = folders->samples / "Broken.wav";
    std::ofstream{bad} << "invalid";

    DesktopLibrary library{*folders};
    const auto wait = [&]() -> std::optional<LibraryResult> {
        for (int i = 0; i < 1000; ++i) {
            if (auto result = library.poll()) {
                return result;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        return std::nullopt;
    };
    library.list(folders->samples, false);
    auto result = wait();
    if (!result || !result->success || result->entries.size() != 2 || validKitName("../bad")) {
        return false;
    }
    audio::KitAssets assets;
    constexpr auto secondBank = *parsePadId("B02");
    constexpr auto lastBank = *parsePadId("D16");
    library.list(folders->root, false);
    result = wait();
    if (!result || result->success) {
        return false;
    }
    library.import(outside, secondBank, 48000, assets);
    result = wait();
    if (!result || result->success || result->message != "ADD WAV TO SAMPLES FOLDER / PAD UNCHANGED") {
        return false;
    }
    if (!linkError) {
        library.import(escaped, secondBank, 48000, assets);
        result = wait();
        if (!result || result->success) {
            return false;
        }
    }
    library.open(outside.parent_path(), 48000);
    result = wait();
    if (!result || result->success) {
        return false;
    }
    library.import(source, secondBank, 48000, assets);
    result = wait();
    if (!result || !result->success || !result->assets[secondBank]) {
        return false;
    }
    assets = std::move(result->assets);
    library.import(bad, secondBank, 48000, assets);
    result = wait();
    if (!result || result->success || assets[secondBank]->wav != original) {
        return false;
    }
    library.import(source, lastBank, 48000, assets);
    result = wait();
    if (!result || !result->success || !result->assets[lastBank] || !fs::remove(source)) {
        return false;
    }
    library.save("TEST KIT", std::move(result->assets));
    result = wait();
    if (!result || !result->success || result->entries.size() != 1) {
        return false;
    }
    library.open(result->entries.front().path, 48000);
    result = wait();
    if (!result || !result->success) {
        return false;
    }
    const auto& reopened = result->assets;
    return !reopened[0] && reopened[secondBank] && reopened[lastBank] &&
        reopened[secondBank]->wav == original && reopened[lastBank]->wav == original &&
        reopened[lastBank]->name == "Test Sample.WAV";
}

bool outputLifecycle() {
    AudioOutput beforeInit;
    if (beforeInit.open() || beforeInit.available() ||
        std::string_view{beforeInit.status()} != "AUDIO OFF") {
        return false;
    }
    beforeInit.close();
    beforeInit.close();

    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        std::fprintf(stderr, "SDL audio init failed: %s\n", SDL_GetError());
        return false;
    }
    AudioOutput output;
    const bool rejected = !output.open({WavFixture::path, "."}) && !output.available() &&
        std::string_view{output.status()} == "A02 WAV REJECTED" && !output.playPad(0);
    pocket_lofi::PerformWavPaths paths{};
    paths.front() = paths.back() = WavFixture::path;
    const bool opened = output.open(paths, AudioOutput::Mode::Perform) && output.available() &&
        std::string_view{output.status()}.find("F32 2ch 128f") != std::string_view::npos &&
        std::string_view{output.status()}.find("V:WAV") != std::string_view::npos;
    if (opened) {
        SDL_Event play{};
        play.type = SDL_KEYDOWN;
        play.key.keysym.scancode = SDL_SCANCODE_P;
        const bool accepted = output.handle(play);
        play.key.repeat = 1;
        const bool repeatIgnored = !output.handle(play);
        play.key.repeat = 0;
        play.key.keysym.scancode = SDL_SCANCODE_V;
        const bool wavAccepted = output.handle(play);
        const bool padClipAccepted = output.playTestClip();
        const bool localAccepted = output.playPad(0) && output.playPad(pocket_lofi::performPadCount - 1) && !output.playPad(pocket_lofi::performPadCount);
        auto replacement = output.kit();
        replacement.back().reset();
        const bool submitted = output.submitKit(std::move(replacement));
        for (int i = 0; output.kitPending() && i < 100; ++i) {
            SDL_Delay(1);
        }
        const bool switched = !output.kitPending() && output.kit().front() && !output.kit().back();
        output.retireKit();
        output.close();
        const bool reset = output.open() &&
            std::string_view{output.status()}.find("F32 2ch 512f") != std::string_view::npos &&
            output.playPad(0) && output.playPad(pocket_lofi::performPadCount - 1) && !output.playPad(pocket_lofi::performPadCount);
        output.close();
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return rejected && accepted && repeatIgnored && wavAccepted && padClipAccepted &&
               localAccepted && submitted && switched && reset && !output.available();
    }

    std::fprintf(stderr, "SDL audio output open failed: %s (%s)\n", output.status(), SDL_GetError());
    output.close();
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    return false;
}
}

int main() {
    SDL_SetMainReady();
    const WavFixture fixture;
    if (!fixture.prepare()) {
        std::fputs("Could not prepare WAV fixtures\n", stderr);
        return 1;
    }
    const bool validationPassed = toneValidation();
    const bool callbackPassed = toneCallback();
    const bool wavPassed = wavLoadingAndPlayback();
    const bool padsPassed = padVoicesMixAndRetrigger();
    const bool kitPassed = kitRoundTripAndRejection();
    const bool workflowPassed = desktopKitWorkflow();
    const bool lifecyclePassed = outputLifecycle();
    if (!validationPassed || !callbackPassed || !wavPassed || !padsPassed || !kitPassed || !workflowPassed || !lifecyclePassed) {
        std::fprintf(stderr, "Audio tests: validation=%d callback=%d wav=%d pads=%d kit=%d workflow=%d lifecycle=%d\n",
                     validationPassed, callbackPassed, wavPassed, padsPassed, kitPassed, workflowPassed, lifecyclePassed);
        return 1;
    }
    return 0;
}
