#include "../../src/audio/AudioSafety.h"
#include "../../src/audio/Mixer.h"
#include "../../src/firmware/sf2player/Sf2PlayerModule.h"
#include "../../src/sf2/Sf2PlaybackEngine.h"
#include "../../src/tracks/FirmwareTrack.h"
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <iostream>
#include <memory>
#include <vector>

namespace {
double rmsDb(const float *left, const float *right, int start, int end) {
    double energy = 0.0;
    for (int i = start; i < end; ++i)
        energy += (static_cast<double>(left[i]) * left[i] + static_cast<double>(right[i]) * right[i]) * 0.5;
    return 10.0 * std::log10(energy / (end - start));
}
} // namespace

TEST_CASE("SF2 reports levels at engine, module, track, mixer and master stages", "[sf2][chain][reference]") {
    const auto root =
        juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("SoundFonts-teste");
    const std::array<juce::File, 2> files{root.getChildFile("generaluser-gs/GeneralUser-GS.sf2"),
                                          root.getChildFile("musescore-general/MuseScore_General.sf2")};
    for (const auto &file : files) {
        if (!file.existsAsFile())
            continue;
        cartucho::sf2::Sf2PlaybackEngine raw;
        juce::String error;
        REQUIRE(raw.loadLibrary(file, 48000.0, error));
        const auto &presets = raw.presets();
        const auto found = std::find_if(presets.begin(), presets.end(),
                                        [](const auto &p) { return p.bank == 0 && p.program == 0; });
        REQUIRE(static_cast<bool>(found != presets.end()));
        const int index = static_cast<int>(std::distance(presets.begin(), found));
        raw.selectPreset(index);
        std::array<float, 96000> rawL{}, rawR{};
        for (const int note : {60, 64, 67, 72})
            raw.noteOn(note, 100);
        raw.processBlock(rawL.data(), rawR.data(), static_cast<int>(rawL.size()));
        const double rawDb = rmsDb(rawL.data(), rawR.data(), 14400, 86400);

        cartucho::sf2::Sf2PlaybackEngine moduleEngine;
        REQUIRE(moduleEngine.loadLibrary(file, 44100.0, error));
        const auto modulePreset = std::find_if(moduleEngine.presets().begin(), moduleEngine.presets().end(),
                                               [](const auto &p) { return p.bank == 0 && p.program == 0; });
        REQUIRE(static_cast<bool>(modulePreset != moduleEngine.presets().end()));
        moduleEngine.selectPreset(
            static_cast<int>(std::distance(moduleEngine.presets().begin(), modulePreset)));
        cartucho::Sf2PlayerModule directModule;
        directModule.setEngine(&moduleEngine);
        cartucho::VirtualBoard directBoard;
        cartucho::FlashStore directFlash;
        directModule.init(directBoard, directFlash);
        directModule.requestPreset(
            static_cast<int>(std::distance(moduleEngine.presets().begin(), modulePreset)));
        std::array<float, 128> silentL{}, silentR{};
        directModule.processBlock(silentL.data(), silentR.data(), static_cast<int>(silentL.size()));
        for (int fader = 0; fader < 4; ++fader)
            directBoard.setFader(fader, 1.0f);
        for (int knob = 0; knob < 8; ++knob)
            directBoard.setKnob(knob, 0.5f, false);
        for (const int key : {12, 16, 19, 24})
            directBoard.setKey(key, 100.0f / 127.0f);
        std::array<float, 96000> moduleL{}, moduleR{};
        directModule.processBlock(moduleL.data(), moduleR.data(), static_cast<int>(moduleL.size()));
        const double moduleDb = rmsDb(moduleL.data(), moduleR.data(), 14400, 86400);

        cartucho::sf2::Sf2PlaybackEngine trackEngine;
        REQUIRE(trackEngine.loadLibrary(file, 44100.0, error));
        const auto trackFound = std::find_if(trackEngine.presets().begin(), trackEngine.presets().end(),
                                             [](const auto &p) { return p.bank == 0 && p.program == 0; });
        REQUIRE(static_cast<bool>(trackFound != trackEngine.presets().end()));
        trackEngine.selectPreset(static_cast<int>(std::distance(trackEngine.presets().begin(), trackFound)));
        auto module = std::make_unique<cartucho::Sf2PlayerModule>();
        module->setEngine(&trackEngine);
        auto track = std::make_unique<cartucho::FirmwareTrack>(std::move(module), cartucho::Profile{},
                                                               cartucho::AutoFitResult{});
        track->prepare(48000.0, 128);
        auto *sf2Module = dynamic_cast<cartucho::Sf2PlayerModule *>(track->module());
        REQUIRE(sf2Module != nullptr);
        sf2Module->requestPreset(index);
        std::array<float, 128> initialL{}, initialR{};
        sf2Module->processBlock(initialL.data(), initialR.data(), static_cast<int>(initialL.size()));
        REQUIRE(sf2Module->currentPreset() >= 0);
        REQUIRE(sf2Module->currentPreset() == index);
        const auto selectedInfo = sf2Module->presetInfo(sf2Module->currentPreset());
        REQUIRE(selectedInfo.name.isNotEmpty());
        for (int fader = 0; fader < 4; ++fader)
            track->board().setFader(fader, 1.0f);
        for (int knob = 0; knob < 8; ++knob)
            track->board().setKnob(knob, 0.5f, false);
        for (const int key : {12, 16, 19, 24})
            track->board().setKey(key, 100.0f / 127.0f);

        constexpr int frames = 96000;
        std::vector<float> trackL(frames), trackR(frames);
        juce::AudioBuffer<float> block(2, 128);
        for (int pos = 0; pos < frames; pos += 128) {
            block.clear();
            track->process(block);
            for (int i = 0; i < 128 && pos + i < frames; ++i) {
                trackL[static_cast<size_t>(pos + i)] = block.getSample(0, i);
                trackR[static_cast<size_t>(pos + i)] = block.getSample(1, i);
            }
        }
        const double trackDb = rmsDb(trackL.data(), trackR.data(), 14400, 86400);
        cartucho::sf2::Sf2PlaybackEngine chainEngine;
        REQUIRE(chainEngine.loadLibrary(file, 44100.0, error));
        const auto chainPreset = std::find_if(chainEngine.presets().begin(), chainEngine.presets().end(),
                                              [](const auto &p) { return p.bank == 0 && p.program == 0; });
        REQUIRE(static_cast<bool>(chainPreset != chainEngine.presets().end()));
        chainEngine.selectPreset(static_cast<int>(std::distance(chainEngine.presets().begin(), chainPreset)));
        auto chainModule = std::make_unique<cartucho::Sf2PlayerModule>();
        chainModule->setEngine(&chainEngine);
        auto chainTrack = std::make_unique<cartucho::FirmwareTrack>(
            std::move(chainModule), cartucho::Profile{}, cartucho::AutoFitResult{});
        chainTrack->prepare(48000.0, 128);
        for (int fader = 0; fader < 4; ++fader)
            chainTrack->board().setFader(fader, 1.0f);
        for (int knob = 0; knob < 8; ++knob)
            chainTrack->board().setKnob(knob, 0.5f, false);
        for (const int key : {12, 16, 19, 24})
            chainTrack->board().setKey(key, 1.0f);
        cartucho::Mixer mixer;
        mixer.prepare(48000.0, 128);
        mixer.setTrack(0, chainTrack.get());
        std::vector<float> mixL(frames), mixR(frames);
        cartucho::MasterOutput master;
        master.prepare(48000.0);
        for (int pos = 0; pos < frames; pos += 128) {
            block.clear();
            mixer.process(block);
            float *channels[] = {block.getWritePointer(0), block.getWritePointer(1)};
            master.process(channels, 2, block.getNumSamples());
            for (int i = 0; i < 128 && pos + i < frames; ++i) {
                mixL[static_cast<size_t>(pos + i)] = block.getSample(0, i);
                mixR[static_cast<size_t>(pos + i)] = block.getSample(1, i);
            }
        }
        const double mixDb = rmsDb(mixL.data(), mixR.data(), 14400, 86400);
        cartucho::sf2::Sf2PlaybackEngine padEngine;
        REQUIRE(padEngine.loadLibrary(file, 44100.0, error));
        cartucho::Sf2PlayerModule padModule;
        padModule.setEngine(&padEngine);
        cartucho::VirtualBoard padBoard;
        cartucho::FlashStore padFlash;
        padModule.init(padBoard, padFlash);
        padBoard.setPad(0, 1.0f);
        padModule.processBlock(initialL.data(), initialR.data(), static_cast<int>(initialL.size()));
        padBoard.setPad(0, 0.0f);
        padModule.processBlock(initialL.data(), initialR.data(), static_cast<int>(initialL.size()));
        const int padSelected = padModule.currentPreset();
        REQUIRE(padSelected >= 0);
        REQUIRE(padSelected < static_cast<int>(padEngine.presets().size()));
        const auto &padPreset = padEngine.presets()[static_cast<size_t>(padSelected)];
        std::cout << "SF2_STAGE file=" << file.getFileName() << " preset=" << selectedInfo.name
                  << " bank=" << found->bank << " program=" << found->program
                  << " layers=" << trackEngine.layerCount() << " raw=" << rawDb << " module=" << moduleDb
                  << " track=" << trackDb << " mixer_master_127=" << mixDb << " dBFS"
                  << " PROBE_PAD0=" << padPreset.name << "/" << padPreset.bank << "/" << padPreset.program
                  << " layers=" << padEngine.layerCount() << '\n';
        REQUIRE(std::isfinite(rawDb));
        REQUIRE(std::isfinite(trackDb));
        REQUIRE(std::isfinite(moduleDb));
        REQUIRE(std::isfinite(mixDb));
        mixer.setTrack(0, nullptr);
    }
}
