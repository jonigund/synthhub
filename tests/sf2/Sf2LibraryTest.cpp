#include "../../src/sf2/Sf2Library.h"
#include "../../src/firmware/sf2player/Sf2PlayerModule.h"
#include "../../src/sf2/Sf2LibraryStore.h"
#include "../../src/sf2/Sf2PlaybackEngine.h"
#include "../../src/sf2/Sf2Synth.h"
#include "SyntheticSf2.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <new>
#include <string>
#include <sys/resource.h>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>
#if JUCE_MAC
#include <mach/mach.h>
#elif JUCE_LINUX
#include <unistd.h>
#endif

namespace {
std::atomic<bool> gCountAudioAllocations{false};
std::atomic<int> gAudioAllocations{0};
} // namespace
void *operator new(std::size_t size) {
    if (gCountAudioAllocations.load(std::memory_order_relaxed))
        gAudioAllocations.fetch_add(1, std::memory_order_relaxed);
    if (void *p = std::malloc(size == 0 ? 1 : size))
        return p;
    throw std::bad_alloc();
}
void *operator new[](std::size_t size) { return ::operator new(size); }
void operator delete(void *p) noexcept { std::free(p); }
void operator delete(void *p, std::size_t) noexcept { std::free(p); }
void operator delete[](void *p) noexcept { std::free(p); }
void operator delete[](void *p, std::size_t) noexcept { std::free(p); }

namespace {
double currentRssMb() {
#if JUCE_MAC
    mach_task_basic_info_data_t info{};
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, reinterpret_cast<task_info_t>(&info), &count) ==
        KERN_SUCCESS)
        return info.resident_size / (1024.0 * 1024.0);
    return -1.0;
#elif JUCE_LINUX
    std::ifstream statm("/proc/self/statm");
    size_t total = 0, resident = 0;
    if (!(statm >> total >> resident))
        return -1.0;
    return resident * static_cast<double>(sysconf(_SC_PAGESIZE)) / (1024.0 * 1024.0);
#else
    return -1.0;
#endif
}
} // namespace

TEST_CASE("SF2 parser reads metadata and preset from synthetic minimal bank", "[sf2][parser]") {
    auto bytes = synth();
    cartucho::sf2::Metadata metadata;
    std::vector<cartucho::sf2::Preset> presets;
    juce::String error;
    const bool ok = cartucho::sf2::Library::parse(bytes.data(), bytes.size(), metadata, presets, error);
    INFO(error.toStdString());
    REQUIRE(ok);
    REQUIRE(metadata.name == "Teste");
    REQUIRE(presets.size() == 1);
    REQUIRE(presets[0].name == "Piano");
}
TEST_CASE("SF2 parser rejects truncated and malformed banks without exceptions", "[sf2][parser]") {
    auto bytes = synth();
    cartucho::sf2::Metadata metadata;
    std::vector<cartucho::sf2::Preset> presets;
    juce::String error;
    for (size_t n = 0; n < bytes.size(); ++n)
        REQUIRE_FALSE(cartucho::sf2::Library::parse(bytes.data(), n, metadata, presets, error));
    bytes[0] = 'X';
    REQUIRE_FALSE(cartucho::sf2::Library::parse(bytes.data(), bytes.size(), metadata, presets, error));
    REQUIRE(error.isNotEmpty());
    auto invalidSample = synth();
    const Bytes shdrTag{'s', 'h', 'd', 'r'};
    const auto shdr = std::search(invalidSample.begin(), invalidSample.end(), shdrTag.begin(), shdrTag.end());
    REQUIRE(shdr != invalidSample.end());
    const size_t sampleHeader = static_cast<size_t>(shdr - invalidSample.begin()) + 8;
    invalidSample[sampleHeader + 24] = 0xff;
    invalidSample[sampleHeader + 25] = 0xff;
    invalidSample[sampleHeader + 26] = 0;
    invalidSample[sampleHeader + 27] = 0;
    REQUIRE_FALSE(
        cartucho::sf2::Library::parse(invalidSample.data(), invalidSample.size(), metadata, presets, error));
    REQUIRE(error.contains("amostra"));
}

TEST_CASE("SF2 synthetic zone renders deterministic finite audio", "[sf2][render]") {
    const auto bytes = synth();
    const auto path = juce::File::getSpecialLocation(juce::File::tempDirectory)
                          .getChildFile("synthhub-sf2-render-" +
                                        juce::String(juce::Time::getHighResolutionTicks()) + ".sf2");
    REQUIRE(path.replaceWithData(bytes.data(), bytes.size()));
    cartucho::sf2::Library library;
    juce::String error;
    REQUIRE(cartucho::sf2::Library::open(path, library, error));
    cartucho::sf2::Synth synthA;
    synthA.prepare(44100.0);
    REQUIRE(synthA.loadPreset(std::move(library), 0, 0, error));
    synthA.noteOn(0, 60, 110);
    std::array<float, 128> left{}, right{};
    gAudioAllocations.store(0, std::memory_order_relaxed);
    gCountAudioAllocations.store(true, std::memory_order_relaxed);
    synthA.render(left.data(), right.data(), static_cast<int>(left.size()));
    gCountAudioAllocations.store(false, std::memory_order_relaxed);
    REQUIRE(gAudioAllocations.load(std::memory_order_relaxed) == 0);
    double energy = 0.0;
    for (int block = 0; block < 30; ++block) {
        synthA.render(left.data(), right.data(), static_cast<int>(left.size()));
        for (size_t i = 0; i < left.size(); ++i) {
            REQUIRE(std::isfinite(left[i]));
            REQUIRE(std::isfinite(right[i]));
            REQUIRE(std::abs(left[i]) <= 1.0f);
            REQUIRE(std::abs(right[i]) <= 1.0f);
            energy += left[i] * left[i] + right[i] * right[i];
        }
    }
    REQUIRE(energy > 0.01);
    cartucho::sf2::Library duplicateLibrary;
    REQUIRE(cartucho::sf2::Library::open(path, duplicateLibrary, error));
    cartucho::sf2::Synth duplicate;
    duplicate.prepare(44100.0);
    REQUIRE(duplicate.loadPreset(std::move(duplicateLibrary), 0, 0, error));
    duplicate.noteOn(0, 60, 110);
    cartucho::sf2::Library comparisonLibrary;
    REQUIRE(cartucho::sf2::Library::open(path, comparisonLibrary, error));
    cartucho::sf2::Synth comparison;
    comparison.prepare(44100.0);
    REQUIRE(comparison.loadPreset(std::move(comparisonLibrary), 0, 0, error));
    comparison.noteOn(0, 60, 110);
    duplicate.render(left.data(), right.data(), static_cast<int>(left.size()));
    std::array<float, 128> compareLeft{}, compareRight{};
    comparison.render(compareLeft.data(), compareRight.data(), static_cast<int>(compareLeft.size()));
    REQUIRE(left == compareLeft);
    REQUIRE(right == compareRight);
    synthA.noteOff(0, 60);
    synthA.render(left.data(), right.data(), static_cast<int>(left.size()));
    REQUIRE(synthA.activeVoices() <= 1);
    for (int i = 0; i < 40; ++i)
        synthA.noteOn(0, 60, 100);
    REQUIRE(synthA.activeVoices() == cartucho::sf2::Synth::kVoices);
    synthA.render(left.data(), right.data(), static_cast<int>(left.size()));
    path.deleteFile();
}

TEST_CASE("SF2 attenuation uses centibels and the engine applies the global reference gain", "[sf2][level]") {
    const auto root =
        juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("synthhub-sf2-level-" + juce::String(juce::Time::getHighResolutionTicks()));
    REQUIRE(root.createDirectory());
    auto rmsFor = [&](const Bytes &bank) {
        const auto file = root.getChildFile(juce::String(juce::Time::getHighResolutionTicks()) + ".sf2");
        REQUIRE(file.replaceWithData(bank.data(), bank.size()));
        cartucho::sf2::Library library;
        juce::String error;
        REQUIRE(cartucho::sf2::Library::open(file, library, error));
        cartucho::sf2::Synth synth;
        synth.prepare(44100.0);
        REQUIRE(synth.loadPreset(std::move(library), 0, 0, error));
        synth.noteOn(0, 60, 127);
        std::array<float, 256> left{}, right{};
        double square = 0.0;
        uint64_t count = 0;
        for (int block = 0; block < 32; ++block) {
            synth.render(left.data(), right.data(), static_cast<int>(left.size()));
            for (size_t i = 0; i < left.size(); ++i) {
                square +=
                    (static_cast<double>(left[i]) * left[i] + static_cast<double>(right[i]) * right[i]) * 0.5;
                ++count;
            }
        }
        file.deleteFile();
        return std::sqrt(square / count);
    };
    const float reference = rmsFor(synth());
    const float attenuated = rmsFor(synth({{48, 600}}));
    REQUIRE(reference > 0.0f);
    REQUIRE(attenuated > 0.0f);
    REQUIRE(20.0f * std::log10(attenuated / reference) == Catch::Approx(-24.0f).margin(0.2f));
    const float sustained = rmsFor(synth({{37, 600}}));
    REQUIRE(sustained > 0.0f);
    CHECK(20.0f * std::log10(sustained / reference) == Catch::Approx(-60.0f).margin(0.2f));

    const auto pannedFile = root.getChildFile("panned.sf2");
    const auto pannedBytes = synth({{17, 500}});
    REQUIRE(pannedFile.replaceWithData(pannedBytes.data(), pannedBytes.size()));
    cartucho::sf2::Library pannedLibrary;
    juce::String pannedError;
    REQUIRE(cartucho::sf2::Library::open(pannedFile, pannedLibrary, pannedError));
    cartucho::sf2::Synth panned;
    panned.prepare(44100.0);
    REQUIRE(panned.loadPreset(std::move(pannedLibrary), 0, 0, pannedError));
    panned.noteOn(0, 60, 127);
    std::array<float, 256> panLeft{}, panRight{};
    panned.render(panLeft.data(), panRight.data(), static_cast<int>(panLeft.size()));
    double leftEnergy = 0.0, rightEnergy = 0.0;
    for (size_t i = 0; i < panLeft.size(); ++i) {
        leftEnergy += static_cast<double>(panLeft[i]) * panLeft[i];
        rightEnergy += static_cast<double>(panRight[i]) * panRight[i];
    }
    CHECK(leftEnergy < rightEnergy * 1.0e-6);
    CHECK(rightEnergy > 0.0);
    pannedFile.deleteFile();

    const float monoSample = rmsFor(synth({}, {}, loopedSine()));
    const float linkedStereo = rmsFor(synth({}, {}, loopedSine(), 1, 0, true));
    REQUIRE(monoSample > 0.0f);
    REQUIRE(linkedStereo > 0.0f);
    CHECK(20.0f * std::log10(linkedStereo / monoSample) == Catch::Approx(3.0f).margin(0.2f));

    const auto file = root.getChildFile("calibrated.sf2");
    const auto bytes = synth();
    REQUIRE(file.replaceWithData(bytes.data(), bytes.size()));
    cartucho::sf2::Library referenceLibrary;
    juce::String referenceError;
    REQUIRE(cartucho::sf2::Library::open(file, referenceLibrary, referenceError));
    cartucho::sf2::Synth referenceSynth;
    referenceSynth.prepare(44100.0);
    REQUIRE(referenceSynth.loadPreset(std::move(referenceLibrary), 0, 0, referenceError));
    for (const int note : {55, 60, 64, 67, 71, 72})
        referenceSynth.noteOn(0, note, 110);
    std::array<float, 256> referenceLeft{}, referenceRight{};
    double referenceEnergy = 0.0;
    for (int block = 0; block < 128; ++block) {
        referenceSynth.render(referenceLeft.data(), referenceRight.data(),
                              static_cast<int>(referenceLeft.size()));
        for (size_t i = 0; i < referenceLeft.size(); ++i)
            referenceEnergy += (static_cast<double>(referenceLeft[i]) * referenceLeft[i] +
                                static_cast<double>(referenceRight[i]) * referenceRight[i]) *
                               0.5;
    }
    cartucho::sf2::Sf2PlaybackEngine engine;
    juce::String error;
    REQUIRE(engine.loadLibrary(file, 44100.0, error));
    engine.applyControlRequests();
    REQUIRE(engine.available());
    REQUIRE(engine.presets().size() == 1);
    REQUIRE(engine.layerCount() == 1);
    for (const int note : {55, 60, 64, 67, 71, 72})
        engine.noteOn(note, 110);
    std::array<float, 256> left{}, right{};
    double energy = 0.0;
    float peak = 0.0f;
    for (int block = 0; block < 128; ++block) {
        left.fill(0.0f);
        right.fill(0.0f);
        engine.processBlock(left.data(), right.data(), static_cast<int>(left.size()));
        for (size_t i = 0; i < left.size(); ++i) {
            energy +=
                (static_cast<double>(left[i]) * left[i] + static_cast<double>(right[i]) * right[i]) * 0.5;
            peak = std::max(peak, std::max(std::abs(left[i]), std::abs(right[i])));
        }
    }
    const double rms = std::sqrt(energy / (128.0 * left.size()));
    const double referenceRms = std::sqrt(referenceEnergy / (128.0 * left.size()));
    CHECK(20.0 * std::log10(rms / referenceRms) == Catch::Approx(20.0 * std::log10(0.5)).margin(0.05));
    REQUIRE(20.0 * std::log10(peak) < -1.0);
    engine.toggleLayer(0);
    REQUIRE(engine.layerCount() == 0);
    file.deleteFile();
    root.deleteRecursively();
}

TEST_CASE("SF2 installed libraries can be measured against FluidSynth reference", "[sf2][reference]") {
    const auto root =
        juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("SoundFonts-teste");
    const std::array<juce::File, 2> files{root.getChildFile("generaluser-gs/GeneralUser-GS.sf2"),
                                          root.getChildFile("musescore-general/MuseScore_General.sf2")};
    for (const auto &file : files) {
        if (!file.existsAsFile())
            continue;
        for (const int velocity : {64, 100, 127}) {
            cartucho::sf2::Library library;
            juce::String error;
            REQUIRE(cartucho::sf2::Library::open(file, library, error));
            cartucho::sf2::Synth synth;
            synth.prepare(48000.0);
            REQUIRE(synth.loadPreset(std::move(library), 0, 0, error));
            synth.setMacro(4, 0.0f);
            synth.setMacro(5, 0.0f);
            synth.noteOn(0, 60, velocity);
            constexpr int frames = 96000;
            std::vector<float> left(frames), right(frames);
            synth.render(left.data(), right.data(), frames);
            std::cout << "SF2_RAW_REFERENCE file=" << file.getFileName() << " velocity=" << velocity
                      << " voices=" << synth.activeVoices();
            for (int start = 2400; start < 86400; start += 2400) {
                double energy = 0.0;
                for (int i = start; i < start + 2400; ++i)
                    energy +=
                        (static_cast<double>(left[static_cast<size_t>(i)]) * left[static_cast<size_t>(i)] +
                         static_cast<double>(right[static_cast<size_t>(i)]) * right[static_cast<size_t>(i)]) *
                        0.5;
                const auto rms = std::sqrt(energy / 2400.0);
                std::cout << " " << (start / 48000.0) << "s=" << 20.0 * std::log10(rms);
            }
            std::cout << '\n';
            REQUIRE(synth.activeVoices() > 0);
        }
        for (const int velocity : {100, 127}) {
            cartucho::sf2::Library library;
            juce::String error;
            REQUIRE(cartucho::sf2::Library::open(file, library, error));
            cartucho::sf2::Synth synth;
            synth.prepare(48000.0);
            REQUIRE(synth.loadPreset(std::move(library), 0, 0, error));
            synth.setMacro(4, 0.0f);
            synth.setMacro(5, 0.0f);
            for (const int note : {60, 64, 67, 72})
                synth.noteOn(0, note, velocity);
            constexpr int frames = 96000;
            std::vector<float> left(frames), right(frames);
            synth.render(left.data(), right.data(), frames);
            double energy = 0.0;
            for (int i = 14400; i < 86400; ++i)
                energy +=
                    (static_cast<double>(left[static_cast<size_t>(i)]) * left[static_cast<size_t>(i)] +
                     static_cast<double>(right[static_cast<size_t>(i)]) * right[static_cast<size_t>(i)]) *
                    0.5;
            const double rms = std::sqrt(energy / 72000.0);
            std::cout << "SF2_RAW_CHORD file=" << file.getFileName() << " velocity=" << velocity
                      << " rms_db=" << 20.0 * std::log10(rms) << '\n';
        }
    }
}

TEST_CASE("BIBLIOTECA publishes sound catalog and controls pads layers and neutral knobs",
          "[sf2][firmware]") {
    const auto folder =
        juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("synthhub-biblioteca-" + juce::String(juce::Time::getHighResolutionTicks()));
    REQUIRE(folder.createDirectory());
    const auto file = folder.getChildFile("Banco de teste.sf2");
    const auto bytes = synth({}, {}, loopedSine(), 4);
    REQUIRE(file.replaceWithData(bytes.data(), bytes.size()));
    cartucho::sf2::Sf2PlaybackEngine engine;
    juce::String error;
    REQUIRE(engine.loadLibrary(file, 48000.0, error));
    engine.applyControlRequests();
    cartucho::Sf2PlayerModule module;
    module.setEngine(&engine);
    cartucho::VirtualBoard board;
    cartucho::FlashStore flash;
    module.init(board, flash);
    REQUIRE(module.presetCount() == 4);
    const auto first = module.presetInfo(0);
    CHECK(first.name == "Piano0");
    CHECK(first.category == "Piano");
    CHECK(first.source == "Banco de teste");
    CHECK(first.colour == 0xffe6b65du);
    const auto version = module.presetCatalogVersion();

    std::array<float, 256> left{}, right{};
    board.setPad(8, 1.0f); // Banco/categoria Piano.
    module.processBlock(left.data(), right.data(), static_cast<int>(left.size()));
    board.setPad(8, 0.0f);
    module.processBlock(left.data(), right.data(), static_cast<int>(left.size()));
    board.setPad(1, 1.0f); // Solo no segundo timbre.
    module.processBlock(left.data(), right.data(), static_cast<int>(left.size()));
    CHECK(module.currentPreset() == 1);
    board.setPad(0, 1.0f); // Segura o solo e adiciona o primeiro timbre como camada.
    module.processBlock(left.data(), right.data(), static_cast<int>(left.size()));
    board.setPad(2, 1.0f);
    module.processBlock(left.data(), right.data(), static_cast<int>(left.size()));
    board.setPad(3, 1.0f);
    module.processBlock(left.data(), right.data(), static_cast<int>(left.size()));
    CHECK(engine.layerCount() == 4);
    CHECK(module.presetIsLayer(0));
    CHECK(module.presetIsLayer(1));
    CHECK(module.presetIsLayer(2));
    CHECK(module.presetIsLayer(3));

    for (int knob = 0; knob < 8; ++knob)
        board.setKnob(knob, 0.5f, false);
    board.setKey(12, 1.0f);
    auto renderEnergy = [&](int blocks) {
        double energy = 0.0;
        for (int i = 0; i < blocks; ++i) {
            left.fill(0.0f);
            right.fill(0.0f);
            module.processBlock(left.data(), right.data(), static_cast<int>(left.size()));
            for (float sample : left)
                energy += sample * sample;
        }
        return energy;
    };
    const double allLayers = renderEnergy(80);
    CHECK(allLayers > 1.0);
    for (int fader = 0; fader < 4; ++fader) {
        for (int i = 0; i < 4; ++i)
            board.setFader(i, 1.0f);
        renderEnergy(20);
        const double baseline = renderEnergy(40);
        board.setFader(fader, 0.0f);
        renderEnergy(20);
        const double mutedLayer = renderEnergy(40);
        CHECK(mutedLayer > 0.0);
        CHECK(mutedLayer < baseline * 0.9);
    }

    const auto replacement = folder.getChildFile("Another.sf2");
    const auto replacementBytes = synth({}, {}, loopedSine(44100, 660.0), 2);
    REQUIRE(replacement.replaceWithData(replacementBytes.data(), replacementBytes.size()));
    REQUIRE(engine.loadLibrary(replacement, 48000.0, error));
    module.tickUi();
    CHECK(module.presetCatalogVersion() != version);
    file.deleteFile();
    replacement.deleteFile();
    folder.deleteRecursively();
}

TEST_CASE("BIBLIOTECA pages non-GM banks and changes libraries from GLOBE in background",
          "[sf2][firmware][libraries]") {
    const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory)
                            .getChildFile("synthhub-biblioteca-libraries-" +
                                          juce::String(juce::Time::getHighResolutionTicks()));
    REQUIRE(folder.createDirectory());
    const auto firstFile = folder.getChildFile("A.sf2");
    const auto secondFile = folder.getChildFile("B.sf2");
    const auto firstBytes = synth({}, {}, loopedSine(), 10, 7);
    const auto secondBytes = synth({}, {}, loopedSine(44100, 660.0), 10, 7);
    REQUIRE(firstFile.replaceWithData(firstBytes.data(), firstBytes.size()));
    REQUIRE(secondFile.replaceWithData(secondBytes.data(), secondBytes.size()));

    cartucho::sf2::Sf2PlaybackEngine engine;
    juce::String error;
    REQUIRE(engine.loadLibrary(firstFile, 48000.0, error));
    engine.applyControlRequests();
    cartucho::Sf2PlayerModule module;
    module.setEngine(&engine);
    module.setLibraryFolder(folder);
    cartucho::VirtualBoard board;
    cartucho::FlashStore flash;
    module.init(board, flash);
    std::array<float, 128> left{}, right{};
    board.setPad(9, 1.0f); // Segunda página sequencial de timbres.
    module.processBlock(left.data(), right.data(), static_cast<int>(left.size()));
    board.setPad(9, 0.0f);
    module.processBlock(left.data(), right.data(), static_cast<int>(left.size()));
    board.setPad(0, 1.0f);
    module.processBlock(left.data(), right.data(), static_cast<int>(left.size()));
    CHECK(module.currentPreset() == 8);

    const auto version = engine.catalogVersion();
    board.setButton(cartucho::ButtonId::Glo, true);
    module.processBlock(left.data(), right.data(), static_cast<int>(left.size()));
    board.setButton(cartucho::ButtonId::Glo, false);
    module.processBlock(left.data(), right.data(), static_cast<int>(left.size()));
    module.tickUi();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
    while (engine.catalogVersion() == version && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        module.tickUi();
    }
    CHECK(engine.catalogVersion() != version);
    CHECK(engine.fileName() == "B");
    firstFile.deleteFile();
    secondFile.deleteFile();
    folder.deleteRecursively();
}

TEST_CASE("SF2 library loads bank zero program zero even when its catalog entry is late", "[sf2][catalog]") {
    const auto folder =
        juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("synthhub-sf2-late-gm-" + juce::String(juce::Time::getHighResolutionTicks()));
    REQUIRE(folder.createDirectory());
    const auto file = folder.getChildFile("Late Grand Piano.sf2");
    const auto bytes = synth({}, {}, loopedSine(), 20, 7, false, 19);
    REQUIRE(file.replaceWithData(bytes.data(), bytes.size()));
    cartucho::sf2::Sf2PlaybackEngine engine;
    juce::String error;
    REQUIRE(engine.loadLibrary(file, 48000.0, error));
    CHECK(engine.selectedPreset() == 19);
    CHECK(engine.isLoaded(19));
    engine.applyControlRequests();
    CHECK(engine.layerPreset(0) == 19);
    CHECK(engine.presets()[19].bank == 0);
    CHECK(engine.presets()[19].program == 0);
    file.deleteFile();
    folder.deleteRecursively();
}

TEST_CASE("SF2 velocity follows its modulator curve without a second linear gain", "[sf2][velocity]") {
    const auto root =
        juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("synthhub-sf2-velocity-" + juce::String(juce::Time::getHighResolutionTicks()));
    REQUIRE(root.createDirectory());
    const auto file = root.getChildFile("velocity.sf2");
    const auto bytes = synth({}, {{0x0102, 8, 0, 0x0c02, 0}});
    REQUIRE(file.replaceWithData(bytes.data(), bytes.size()));
    auto rmsAtVelocity = [&](int velocity) {
        cartucho::sf2::Library library;
        juce::String error;
        REQUIRE(cartucho::sf2::Library::open(file, library, error));
        cartucho::sf2::Synth voice;
        voice.prepare(44100.0);
        REQUIRE(voice.loadPreset(std::move(library), 0, 0, error));
        voice.noteOn(0, 60, velocity);
        std::array<float, 512> left{}, right{};
        voice.render(left.data(), right.data(), static_cast<int>(left.size()));
        double energy = 0.0;
        for (const auto sample : left)
            energy += sample * sample;
        return std::sqrt(energy / left.size());
    };
    const auto soft = rmsAtVelocity(100);
    const auto loud = rmsAtVelocity(127);
    const auto softIndex = 127.0 - 100.0;
    const auto softCurve = -400.0 / 960.0 * std::log10((127.0 - softIndex) / 127.0);
    const auto loudCurve = 0.0;
    const auto expectedRatio = std::pow(10.0, -(960.0 * (softCurve - loudCurve)) / 200.0);
    REQUIRE(loud > 0.0f);
    // The default velocity-to-filter modulator changes the measured energy as well.
    CHECK(soft / loud == Catch::Approx(expectedRatio).margin(0.04));
    file.deleteFile();
    root.deleteRecursively();
}

TEST_CASE("SF2 preset, layer and library transitions fade for 5 ms", "[sf2][transition]") {
    const auto folder =
        juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("synthhub-sf2-transition-" + juce::String(juce::Time::getHighResolutionTicks()));
    REQUIRE(folder.createDirectory());
    const auto file = folder.getChildFile("transition.sf2");
    const auto replacement = folder.getChildFile("replacement.sf2");
    const auto bytes = synth({}, {}, loopedSine());
    const auto replacementBytes = synth({}, {}, loopedSine(44100, 660.0));
    REQUIRE(file.replaceWithData(bytes.data(), bytes.size()));
    REQUIRE(replacement.replaceWithData(replacementBytes.data(), replacementBytes.size()));
    cartucho::sf2::Sf2PlaybackEngine engine;
    juce::String error;
    REQUIRE(engine.loadLibrary(file, 48000.0, error));
    engine.applyControlRequests();
    engine.noteOn(60, 100);
    std::array<float, 240> left{}, right{};
    std::vector<float> stable;
    for (int block = 0; block < 20; ++block) {
        engine.processBlock(left.data(), right.data(), static_cast<int>(left.size()));
        stable.insert(stable.end(), left.begin(), left.end());
    }
    std::vector<float> deltas;
    for (size_t i = 1; i < stable.size(); ++i)
        deltas.push_back(std::abs(stable[i] - stable[i - 1]));
    std::sort(deltas.begin(), deltas.end());
    const float p999 = deltas[static_cast<size_t>(deltas.size() * 0.999)];
    const float previous = stable.back();
    REQUIRE(engine.loadLibrary(replacement, 48000.0, error));
    engine.applyControlRequests();
    float maxDelta = 0.0f;
    float sampleBefore = previous;
    for (int block = 0; block < 2; ++block) {
        engine.processBlock(left.data(), right.data(), static_cast<int>(left.size()));
        for (float sample : left) {
            maxDelta = std::max(maxDelta, std::abs(sample - sampleBefore));
            sampleBefore = sample;
        }
    }
    INFO("p99.9=" << p999 << " transitionMax=" << maxDelta);
    REQUIRE(maxDelta < 10.0f * p999);

    auto stableThreshold = [&] {
        std::vector<float> samples;
        for (int block = 0; block < 20; ++block) {
            engine.processBlock(left.data(), right.data(), static_cast<int>(left.size()));
            samples.insert(samples.end(), left.begin(), left.end());
        }
        std::vector<float> differences;
        for (size_t i = 1; i < samples.size(); ++i)
            differences.push_back(std::abs(samples[i] - samples[i - 1]));
        std::sort(differences.begin(), differences.end());
        return std::pair<float, float>{samples.back(),
                                       differences[static_cast<size_t>(differences.size() * 0.999)]};
    };
    engine.noteOn(60, 100);
    auto [layerBefore, layerThreshold] = stableThreshold();
    engine.toggleLayer(0);
    maxDelta = 0.0f;
    sampleBefore = layerBefore;
    for (int block = 0; block < 2; ++block) {
        engine.processBlock(left.data(), right.data(), static_cast<int>(left.size()));
        for (float sample : left) {
            maxDelta = std::max(maxDelta, std::abs(sample - sampleBefore));
            sampleBefore = sample;
        }
    }
    CHECK(maxDelta < 10.0f * layerThreshold);

    REQUIRE(engine.loadLibrary(file, 48000.0, error));
    engine.applyControlRequests();
    engine.noteOn(60, 100);
    auto [libraryBefore, libraryThreshold] = stableThreshold();
    engine.clear();
    maxDelta = 0.0f;
    sampleBefore = libraryBefore;
    for (int block = 0; block < 2; ++block) {
        engine.processBlock(left.data(), right.data(), static_cast<int>(left.size()));
        for (float sample : left) {
            maxDelta = std::max(maxDelta, std::abs(sample - sampleBefore));
            sampleBefore = sample;
        }
    }
    CHECK(maxDelta < 10.0f * libraryThreshold);
    file.deleteFile();
    replacement.deleteFile();
    folder.deleteRecursively();
}

TEST_CASE("SF2 released notes finish within three seconds", "[sf2][release]") {
    const auto folder =
        juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("synthhub-sf2-release-" + juce::String(juce::Time::getHighResolutionTicks()));
    REQUIRE(folder.createDirectory());
    const auto file = folder.getChildFile("release.sf2");
    const auto bytes = synth({}, {}, loopedSine());
    REQUIRE(file.replaceWithData(bytes.data(), bytes.size()));
    cartucho::sf2::Library library;
    juce::String error;
    REQUIRE(cartucho::sf2::Library::open(file, library, error));
    cartucho::sf2::Synth synth;
    synth.prepare(48000.0);
    REQUIRE(synth.loadPreset(std::move(library), 0, 0, error));
    synth.noteOn(0, 60, 100);
    std::array<float, 256> left{}, right{};
    synth.render(left.data(), right.data(), static_cast<int>(left.size()));
    synth.noteOff(0, 60);
    int elapsed = 0;
    while (synth.activeVoices() != 0 && elapsed < 3 * 48000) {
        synth.render(left.data(), right.data(), static_cast<int>(left.size()));
        elapsed += static_cast<int>(left.size());
    }
    CHECK(elapsed <= 3 * 48000);
    CHECK(synth.activeVoices() == 0);
    file.deleteFile();
    folder.deleteRecursively();
}

TEST_CASE("SF2 quality sinc keeps an octave-up alias below -60 dB", "[sf2][interpolation][alias]") {
    const auto folder =
        juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("synthhub-sf2-alias-" + juce::String(juce::Time::getHighResolutionTicks()));
    REQUIRE(folder.createDirectory());
    const auto file = folder.getChildFile("alias.sf2");
    const auto bytes = synth({}, {}, loopedSine(44100, 14700.0));
    REQUIRE(file.replaceWithData(bytes.data(), bytes.size()));
    auto amplitudeAt = [&](int note, double frequency) {
        cartucho::sf2::Library library;
        juce::String error;
        REQUIRE(cartucho::sf2::Library::open(file, library, error));
        cartucho::sf2::Synth voice;
        voice.prepare(48000.0);
        REQUIRE(voice.loadPreset(std::move(library), 0, 0, error));
        REQUIRE(voice.interpolationMode() == cartucho::sf2::Synth::InterpolationMode::QualitySinc);
        voice.noteOn(0, note, 127);
        std::array<float, 8192> left{}, right{};
        voice.render(left.data(), right.data(), static_cast<int>(left.size()));
        double real = 0.0, imaginary = 0.0;
        constexpr int begin = 1024;
        constexpr int count = 6144;
        for (int i = 0; i < count; ++i) {
            const double phase = 2.0 * 3.141592653589793 * frequency * i / 48000.0;
            const auto sample = left[static_cast<size_t>(begin + i)];
            real += sample * std::cos(phase);
            imaginary -= sample * std::sin(phase);
        }
        return 2.0 * std::hypot(real, imaginary) / count;
    };
    const auto reference = amplitudeAt(60, 14700.0);
    const auto alias = amplitudeAt(72, 18600.0); // 29,4 kHz folds to 18,6 kHz at 48 kHz.
    INFO("fundamental=" << reference << " alias=" << alias);
    REQUIRE(reference > 0.01);
    REQUIRE(20.0 * std::log10(alias / reference) < -60.0);
    file.deleteFile();
    folder.deleteRecursively();
}

TEST_CASE("SF2 16-voice release stays below 15 percent of one CPU core", "[sf2][performance]") {
    const auto folder =
        juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("synthhub-sf2-cpu-" + juce::String(juce::Time::getHighResolutionTicks()));
    REQUIRE(folder.createDirectory());
    const auto file = folder.getChildFile("cpu.sf2");
    const auto bytes = synth({}, {}, loopedSine());
    REQUIRE(file.replaceWithData(bytes.data(), bytes.size()));
    cartucho::sf2::Library library;
    juce::String error;
    REQUIRE(cartucho::sf2::Library::open(file, library, error));
    cartucho::sf2::Synth voice;
    voice.prepare(48000.0);
    REQUIRE(voice.loadPreset(std::move(library), 0, 0, error));
    for (int note = 48; note < 64; ++note)
        voice.noteOn(0, note, 100);
    std::array<float, 256> left{}, right{};
    voice.allNotesOff(0);
    const auto start = std::chrono::steady_clock::now();
    for (int block = 0; block < 3 * 48000 / 256; ++block)
        voice.render(left.data(), right.data(), static_cast<int>(left.size()));
    const auto elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    const double cpuPercent = 100.0 * elapsed / 3.0;
    INFO("CPU one core=" << cpuPercent << "% for 16 voices during release");
    CHECK(cpuPercent < 15.0);
    CHECK(voice.activeVoices() == 0);
    file.deleteFile();
    folder.deleteRecursively();
}

TEST_CASE("SF2 volume and modulation envelopes honor DAHDSR timecents and release", "[sf2][envelope]") {
    constexpr int tc10ms = -7973;
    constexpr int tc50ms = -5186;
    const auto bytes = synth({{25, tc10ms},
                              {26, tc10ms},
                              {27, tc10ms},
                              {28, tc50ms},
                              {29, 200},
                              {30, tc50ms},
                              {33, tc10ms},
                              {34, tc10ms},
                              {35, tc10ms},
                              {36, tc50ms},
                              {37, 200},
                              {38, tc50ms}});
    const auto path = juce::File::getSpecialLocation(juce::File::tempDirectory)
                          .getChildFile("synthhub-sf2-envelope-" +
                                        juce::String(juce::Time::getHighResolutionTicks()) + ".sf2");
    REQUIRE(path.replaceWithData(bytes.data(), bytes.size()));
    cartucho::sf2::Library library;
    juce::String error;
    REQUIRE(cartucho::sf2::Library::open(path, library, error));
    cartucho::sf2::Synth synth;
    synth.prepare(44100.0);
    const bool loaded = synth.loadPreset(std::move(library), 0, 0, error);
    INFO(error.toStdString());
    REQUIRE(loaded);
    synth.noteOn(0, 60, 110);
    std::array<float, 128> left{}, right{};
    std::vector<float> captured;
    captured.reserve(4410);
    while (captured.size() < 4410) {
        synth.render(left.data(), right.data(), static_cast<int>(left.size()));
        for (float sample : left)
            captured.push_back(sample);
    }
    REQUIRE(std::all_of(captured.begin(), captured.begin() + 200, [](float s) { return s == 0.0f; }));
    const auto rms = [&captured](size_t begin, size_t end) {
        double sum = 0.0;
        for (size_t i = begin; i < end; ++i)
            sum += static_cast<double>(captured[i]) * captured[i];
        return std::sqrt(sum / static_cast<double>(end - begin));
    };
    const double earlyDecay = rms(1100, 1500);
    const double lateDecay = rms(3500, 3900);
    REQUIRE(earlyDecay > 0.005);
    REQUIRE(lateDecay < earlyDecay * 0.25);
    float preReleaseMaxDelta = 0.0f;
    for (size_t i = captured.size() - 256; i < captured.size(); ++i)
        preReleaseMaxDelta = std::max(preReleaseMaxDelta, std::abs(captured[i] - captured[i - 1]));
    synth.noteOff(0, 60);
    float previous = captured.back(), releaseMaxDelta = 0.0f;
    for (int i = 0; i < 48; ++i) {
        synth.render(left.data(), right.data(), static_cast<int>(left.size()));
        for (float sample : left) {
            releaseMaxDelta = std::max(releaseMaxDelta, std::abs(sample - previous));
            previous = sample;
        }
    }
    INFO("release_max_delta=" << releaseMaxDelta << " pre_release_max_delta=" << preReleaseMaxDelta);
    REQUIRE(releaseMaxDelta <= preReleaseMaxDelta + 0.05f);
    REQUIRE(synth.activeVoices() == 0);
    path.deleteFile();
}

TEST_CASE("SF2 default and instrument modulators affect CC attenuation and pan", "[sf2][modulator]") {
    const auto bytes = synth({}, {{0x028a, 17, 500, 0, 0}});
    const auto path = juce::File::getSpecialLocation(juce::File::tempDirectory)
                          .getChildFile("synthhub-sf2-modulator-" +
                                        juce::String(juce::Time::getHighResolutionTicks()) + ".sf2");
    REQUIRE(path.replaceWithData(bytes.data(), bytes.size()));
    cartucho::sf2::Library library;
    juce::String error;
    REQUIRE(cartucho::sf2::Library::open(path, library, error));
    cartucho::sf2::Synth panned;
    panned.prepare(44100.0);
    REQUIRE(panned.loadPreset(std::move(library), 0, 0, error));
    panned.controller(0, 10, 0);
    panned.noteOn(0, 60, 127);
    std::array<float, 128> left{}, right{};
    panned.render(left.data(), right.data(), static_cast<int>(left.size()));
    double leftEnergy = 0.0, rightEnergy = 0.0;
    for (size_t i = 0; i < left.size(); ++i) {
        leftEnergy += left[i] * left[i];
        rightEnergy += right[i] * right[i];
    }
    REQUIRE(leftEnergy > 0.0);
    REQUIRE(std::abs(rightEnergy / leftEnergy - 0.1716) < 0.04);

    cartucho::sf2::Library mutedLibrary;
    REQUIRE(cartucho::sf2::Library::open(path, mutedLibrary, error));
    cartucho::sf2::Synth muted;
    muted.prepare(44100.0);
    REQUIRE(muted.loadPreset(std::move(mutedLibrary), 0, 0, error));
    muted.controller(0, 7, 0);
    muted.noteOn(0, 60, 127);
    muted.render(left.data(), right.data(), static_cast<int>(left.size()));
    double mutedEnergy = 0.0;
    for (float sample : left)
        mutedEnergy += sample * sample;
    REQUIRE(mutedEnergy < leftEnergy * 1.0e-6);
    path.deleteFile();
}

TEST_CASE("SF2 voice stealing crossfades over adjacent audio samples", "[sf2][steal]") {
    const auto bytes = synth();
    const auto path = juce::File::getSpecialLocation(juce::File::tempDirectory)
                          .getChildFile("synthhub-sf2-steal-" +
                                        juce::String(juce::Time::getHighResolutionTicks()) + ".sf2");
    REQUIRE(path.replaceWithData(bytes.data(), bytes.size()));
    cartucho::sf2::Library library;
    juce::String error;
    REQUIRE(cartucho::sf2::Library::open(path, library, error));
    cartucho::sf2::Synth synth;
    synth.prepare(44100.0);
    REQUIRE(synth.loadPreset(std::move(library), 0, 0, error));
    for (int i = 0; i < cartucho::sf2::Synth::kVoices - 1; ++i)
        synth.noteOn(0, 60, 127);
    synth.noteOn(0, 67, 1);
    std::array<float, 128> left{}, right{};
    synth.render(left.data(), right.data(), static_cast<int>(left.size()));
    const auto maxDelta = [](const auto &samples, float previous) {
        float largest = 0.0f;
        for (float sample : samples) {
            largest = std::max(largest, std::abs(sample - previous));
            previous = sample;
        }
        return largest;
    };
    const float preStealDelta = maxDelta(left, 0.0f);
    const float previous = left.back();
    synth.noteOn(0, 60, 127);
    synth.render(left.data(), right.data(), static_cast<int>(left.size()));
    float afterStealDelta = std::abs(left.front() - previous);
    afterStealDelta = std::max(afterStealDelta, maxDelta(left, left.front()));
    INFO("pre=" << preStealDelta << " pos=" << afterStealDelta);
    REQUIRE(synth.activeVoices() == cartucho::sf2::Synth::kVoices);
    REQUIRE(afterStealDelta <= preStealDelta + 0.05f);
    path.deleteFile();
}

TEST_CASE("SF2 background loads, atomic swaps and queued MIDI are TSan clean", "[sf2][thread][tsan]") {
    const auto bytes = synth();
    const auto path = juce::File::getSpecialLocation(juce::File::tempDirectory)
                          .getChildFile("synthhub-sf2-thread-" +
                                        juce::String(juce::Time::getHighResolutionTicks()) + ".sf2");
    REQUIRE(path.replaceWithData(bytes.data(), bytes.size()));
    struct Event {
        bool noteOn = false;
        uint8_t key = 0, velocity = 0;
    };
    constexpr uint32_t capacity = 128;
    std::array<Event, capacity> events{};
    std::atomic<uint32_t> write{0}, read{0};
    std::atomic<bool> producerDone{false}, loaderDone{false}, audioStop{false}, finite{true}, loadOk{true};
    std::atomic<bool> reading{false};
    std::atomic<cartucho::sf2::Synth *> published{nullptr};
    std::vector<std::unique_ptr<cartucho::sf2::Synth>> owners;
    std::thread audio([&] {
        std::array<float, 128> left{}, right{};
        while (!audioStop.load(std::memory_order_acquire)) {
            reading.store(true, std::memory_order_release);
            if (auto *synth = published.load(std::memory_order_acquire)) {
                uint32_t r = read.load(std::memory_order_relaxed);
                const uint32_t w = write.load(std::memory_order_acquire);
                while (r != w) {
                    const auto event = events[r % capacity];
                    if (event.noteOn)
                        synth->noteOn(0, event.key, event.velocity);
                    else
                        synth->noteOff(0, event.key);
                    ++r;
                }
                read.store(r, std::memory_order_release);
                synth->render(left.data(), right.data(), static_cast<int>(left.size()));
                for (size_t i = 0; i < left.size(); ++i)
                    if (!std::isfinite(left[i]) || !std::isfinite(right[i]))
                        finite.store(false, std::memory_order_relaxed);
            }
            reading.store(false, std::memory_order_release);
        }
    });
    std::thread producer([&] {
        for (uint32_t i = 0; i < 2000; ++i) {
            uint32_t w = write.load(std::memory_order_relaxed);
            while (w - read.load(std::memory_order_acquire) >= capacity) {
                std::this_thread::yield();
                w = write.load(std::memory_order_relaxed);
            }
            events[w % capacity] = {i % 2 == 0, static_cast<uint8_t>(48 + (i % 24)),
                                    static_cast<uint8_t>(i % 2 == 0 ? 100 : 0)};
            write.store(w + 1, std::memory_order_release);
        }
        producerDone.store(true, std::memory_order_release);
    });
    std::thread loader([&] {
        for (int i = 0; i < 24; ++i) {
            cartucho::sf2::Library library;
            juce::String error;
            auto synth = std::make_unique<cartucho::sf2::Synth>();
            if (!cartucho::sf2::Library::open(path, library, error) ||
                !synth->loadPreset(std::move(library), 0, 0, error)) {
                loadOk.store(false, std::memory_order_relaxed);
                break;
            }
            synth->prepare(44100.0);
            auto *next = synth.get();
            owners.push_back(std::move(synth));
            published.store(next, std::memory_order_release);
            while (reading.load(std::memory_order_acquire))
                std::this_thread::yield();
            for (auto it = owners.begin(); it != owners.end();) {
                if (it->get() != next)
                    it = owners.erase(it);
                else
                    ++it;
            }
        }
        loaderDone.store(true, std::memory_order_release);
    });
    producer.join();
    loader.join();
    REQUIRE(producerDone.load(std::memory_order_acquire));
    REQUIRE(loaderDone.load(std::memory_order_acquire));
    audioStop.store(true, std::memory_order_release);
    audio.join();
    REQUIRE(loadOk.load(std::memory_order_relaxed));
    REQUIRE(finite.load(std::memory_order_relaxed));
    path.deleteFile();
}

TEST_CASE("Optional SF2 banks installed beside the user are mapped and parsed", "[sf2][optional]") {
    const auto root =
        juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("SoundFonts-teste");
    if (!root.isDirectory())
        SKIP("SoundFonts-teste não está instalado nesta máquina.");
    for (const auto &relative :
         {"musescore-general/MuseScore_General.sf2", "generaluser-gs/GeneralUser-GS.sf2"}) {
        const auto file = root.getChildFile(relative);
        if (!file.existsAsFile())
            continue;
        cartucho::sf2::Library library;
        juce::String error;
        const auto start = juce::Time::getMillisecondCounterHiRes();
        REQUIRE(cartucho::sf2::Library::open(file, library, error));
        const auto elapsed = juce::Time::getMillisecondCounterHiRes() - start;
        INFO("arquivo=" << file.getFileName().toStdString() << " ms=" << elapsed
                        << " mapeado=" << library.mappedBytes() << " presets=" << library.presets().size());
        REQUIRE(library.mappedBytes() == file.getSize());
        REQUIRE_FALSE(library.presets().empty());
    }
}

TEST_CASE("Optional real SF2 bank renders finite audio through the fixed voice pool",
          "[sf2][optional][render]") {
    const auto root =
        juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("SoundFonts-teste");
    if (!root.isDirectory())
        SKIP("SoundFonts-teste não está instalado nesta máquina.");
    for (const auto &relative :
         {"generaluser-gs/GeneralUser-GS.sf2", "musescore-general/MuseScore_General.sf2"}) {
        const auto file = root.getChildFile(relative);
        if (!file.existsAsFile())
            continue;
        const double rssCurrentBeforeMb = currentRssMb();
        rusage beforeUsage{};
        getrusage(RUSAGE_SELF, &beforeUsage);
#if JUCE_MAC
        const double rssBeforeMb = beforeUsage.ru_maxrss / (1024.0 * 1024.0);
#else
        const double rssBeforeMb = beforeUsage.ru_maxrss / 1024.0;
#endif
        const auto loadStart = std::chrono::steady_clock::now();
        cartucho::sf2::Library library;
        juce::String error;
        REQUIRE(cartucho::sf2::Library::open(file, library, error));
        REQUIRE_FALSE(library.presets().empty());
        const auto preset = library.presets().front();
        cartucho::sf2::Synth synth;
        synth.prepare(44100.0);
        REQUIRE(synth.loadPreset(std::move(library), preset.bank, preset.program, error));
        const auto loadMs =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - loadStart).count();
        int key = -1;
        for (int k = 36; k <= 84 && key < 0; ++k) {
            synth.noteOn(0, k, 100);
            if (synth.activeVoices() > 0)
                key = k;
        }
        REQUIRE(key >= 0);
        std::array<float, 256> l{}, r{};
        double square = 0.0;
        float peak = 0.0f;
        bool finite = true, unclipped = true;
        const auto renderStart = std::chrono::steady_clock::now();
        for (int block = 0; block < (44100 * 10) / 256; ++block) {
            synth.render(l.data(), r.data(), static_cast<int>(l.size()));
            for (size_t i = 0; i < l.size(); ++i) {
                finite = finite && std::isfinite(l[i]) && std::isfinite(r[i]);
                unclipped = unclipped && std::abs(l[i]) <= 1.0f && std::abs(r[i]) <= 1.0f;
                peak = std::max(peak, std::max(std::abs(l[i]), std::abs(r[i])));
                square += static_cast<double>(l[i]) * l[i] + static_cast<double>(r[i]) * r[i];
            }
            if (block == 100)
                synth.noteOff(0, key);
        }
        INFO("arquivo=" << file.getFileName().toStdString() << " preset=" << preset.name.toStdString()
                        << " pico=" << peak << " rms=" << std::sqrt(square / (2.0 * 44100 * 10)));
        REQUIRE(finite);
        REQUIRE(unclipped);
        REQUIRE(peak > 0.001f);
        REQUIRE(peak < 1.0f);
        rusage afterUsage{};
        getrusage(RUSAGE_SELF, &afterUsage);
#if JUCE_MAC
        const double rssMb = afterUsage.ru_maxrss / (1024.0 * 1024.0);
#else
        const double rssMb = afterUsage.ru_maxrss / 1024.0;
#endif
        const double renderMs =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - renderStart).count();
        std::cout << "SF2_RENDER file=" << file.getFileName().toStdString()
                  << " preset=" << preset.name.toStdString() << " load_ms=" << loadMs
                  << " render_10s_ms=" << renderMs << " peak=" << peak
                  << " rms=" << std::sqrt(square / (2.0 * 44100 * 10)) << " rss_peak_mb=" << rssMb
                  << " rss_before_mb=" << rssBeforeMb << " rss_current_before_mb=" << rssCurrentBeforeMb
                  << " rss_current_after_mb=" << currentRssMb() << '\n';
    }
}

TEST_CASE("LibraryStore copies, lists, remembers and removes a validated synthetic bank", "[sf2][store]") {
    auto bytes = synth();
    const auto root =
        juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("synthhub-sf2-store-" + juce::String(juce::Time::getHighResolutionTicks()));
    REQUIRE(root.createDirectory());
    const auto source = root.getChildFile("synthetic.sf2");
    REQUIRE(source.replaceWithData(bytes.data(), bytes.size()));
    cartucho::sf2::LibraryStore store(root);
    cartucho::sf2::Entry added;
    juce::String error;
    REQUIRE(store.add(source, added, error));
    REQUIRE(added.presets.size() == 1);
    REQUIRE(added.file.getParentDirectory() == store.folder());
    REQUIRE(store.list().size() == 1);
    store.setLastSelected(added.file.getFileName());
    REQUIRE(store.lastSelected() == added.file.getFileName());
    REQUIRE(store.remove(added.file, error));
    REQUIRE(store.list().empty());
    REQUIRE(store.lastSelected().isEmpty());
    root.deleteRecursively();
}

TEST_CASE("BIBLIOTECA keeps GM categories for libraries with GS/XG variation banks", "[sf2][catalog][pads]") {
    // Como GeneralUser GS / MuseScore: variações (bancos 8, 17...) e kits ANTES dos originais no arquivo.
    std::vector<cartucho::sf2::Preset> presets;
    presets.push_back({"Piano variação", 8, 0});
    presets.push_back({"Kit Standard", 128, 0});
    presets.push_back({"Kit GS", 120, 0});
    for (int program = 0; program < 128; ++program)
        presets.push_back({"GM " + juce::String(program), 0, program});
    presets.push_back({"Strings variação", 17, 48});
    using Module = cartucho::Sf2PlayerModule;
    REQUIRE(Module::isGmLibrary(presets));
    // Piano (categoria 0): pad k = programa k do banco 0, mesmo com a variação antes no arquivo.
    for (int pad = 0; pad < 8; ++pad) {
        const int index = Module::presetForPad(presets, 0, pad);
        REQUIRE(index >= 0);
        CHECK(presets[static_cast<size_t>(index)].bank == 0);
        CHECK(presets[static_cast<size_t>(index)].program == pad);
    }
    // Cordas (categoria 5): pad 0 = programa 40.
    CHECK(presets[static_cast<size_t>(Module::presetForPad(presets, 5, 0))].program == 40);
    // Percussão: kits primeiro.
    CHECK(presets[static_cast<size_t>(Module::presetForPad(presets, 14, 0))].bank >= 120);
    CHECK(presets[static_cast<size_t>(Module::presetForPad(presets, 14, 1))].bank >= 120);
    // Biblioteca pequena sem GM: modo de páginas.
    std::vector<cartucho::sf2::Preset> custom{{"A", 3, 0}, {"B", 3, 1}, {"C", 0, 5}};
    CHECK_FALSE(Module::isGmLibrary(custom));
}
