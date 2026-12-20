#include "firmware/atelier/AtelierModule.h"
#include <algorithm>
#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <ctime>
#include <thread>
#include <vector>

TEST_CASE("Atelier renders each factory timbre without non-finite samples", "[atelier]") {
    cartucho::AtelierModule module;
    cartucho::VirtualBoard board;
    cartucho::FlashStore flash;
    module.init(board, flash);
    REQUIRE(module.info().id == "atelier");
    board.setKey(12, 1.0f);
    std::array<float, 128> left{}, right{};
    for (int program = 0; program < 32; ++program) {
        if (program == 16) {
            board.setButton(cartucho::ButtonId::KnobBank, true);
            module.processBlock(left.data(), right.data(), static_cast<int>(left.size()));
            board.setButton(cartucho::ButtonId::KnobBank, false);
        }
        board.setPad(program % 16, 1.0f);
        board.setKey(12, 0.0f);
        module.processBlock(left.data(), right.data(), static_cast<int>(left.size()));
        board.setKey(12, 1.0f);
        module.processBlock(left.data(), right.data(), static_cast<int>(left.size()));
        for (int i = 0; i < left.size(); ++i) {
            REQUIRE(std::isfinite(left[i]));
            REQUIRE(std::isfinite(right[i]));
            REQUIRE(std::abs(left[i]) <= 1.0f);
            REQUIRE(std::abs(right[i]) <= 1.0f);
        }
        double energy = 0.0;
        for (float sample : left)
            energy += sample * sample;
        REQUIRE(energy > 1.0e-12);
        board.setPad(program % 16, 0.0f);
    }
    module.tickUi();
    REQUIRE(board.display().writes > 0);
}

TEST_CASE("Atelier factory timbres are calibrated within three dB", "[atelier][levels]") {
    constexpr int blockSize = 128;
    constexpr int warmupBlocks = 132;
    constexpr int measureBlocks = 516;
    std::array<double, 32> rmsDb{}, dc{};
    std::array<float, blockSize> left{}, right{};
    for (int program = 0; program < 32; ++program) {
        cartucho::AtelierModule module;
        cartucho::VirtualBoard board;
        cartucho::FlashStore flash;
        module.init(board, flash);
        if (program >= 16) {
            board.setButton(cartucho::ButtonId::KnobBank, true);
            module.processBlock(left.data(), right.data(), blockSize);
            board.setButton(cartucho::ButtonId::KnobBank, false);
            module.processBlock(left.data(), right.data(), blockSize);
        }
        board.setPad(program % 16, 1.0f);
        for (int key : {12, 16, 19})
            board.setKey(key, 0.82f);
        module.processBlock(left.data(), right.data(), blockSize);
        for (int block = 1; block < warmupBlocks; ++block)
            module.processBlock(left.data(), right.data(), blockSize);
        double energy = 0.0, sum = 0.0;
        for (int block = 0; block < measureBlocks; ++block) {
            module.processBlock(left.data(), right.data(), blockSize);
            for (float sample : left) {
                energy += static_cast<double>(sample) * sample;
                sum += sample;
            }
        }
        const double rms = std::sqrt(energy / (measureBlocks * blockSize));
        rmsDb[static_cast<size_t>(program)] = 20.0 * std::log10(std::max(rms, 1.0e-15));
        dc[static_cast<size_t>(program)] = sum / (measureBlocks * blockSize);
    }
    const double targetDb = -36.0 + 20.0 * std::log10(2.68);
    const auto [minimum, maximum] = std::minmax_element(rmsDb.begin(), rmsDb.end());
    INFO("level span " << *maximum - *minimum << " dB, min " << *minimum << " dBFS max " << *maximum
                       << " dBFS");
    REQUIRE(*maximum - *minimum <= 3.0);
    for (int program = 0; program < 32; ++program) {
        INFO("program " << program << " RMS " << rmsDb[static_cast<size_t>(program)] << " dBFS");
        REQUIRE(std::abs(rmsDb[static_cast<size_t>(program)] - targetDb) <= 3.0);
        REQUIRE(std::abs(dc[static_cast<size_t>(program)]) < 0.001);
    }
}

TEST_CASE("Atelier produces a note and persists selected timbre", "[atelier]") {
    cartucho::AtelierModule module;
    cartucho::VirtualBoard board;
    cartucho::FlashStore flash;
    module.init(board, flash);
    board.setKey(12, 1.0f);
    std::array<float, 512> left{}, right{};
    module.processBlock(left.data(), right.data(), static_cast<int>(left.size()));
    double energy = 0.0;
    for (float sample : left)
        energy += sample * sample;
    REQUIRE(energy > 0.0);
    board.setPad(1, 1.0f);
    module.processBlock(left.data(), right.data(), 128);
    board.setKnob(2, 0.66f, false);
    module.processBlock(left.data(), right.data(), 128);
    module.tickUi();
    cartucho::VirtualBoard restoredBoard;
    cartucho::AtelierModule restored;
    restored.init(restoredBoard, flash);
    REQUIRE(restored.info().license == "AGPL-3.0");
    REQUIRE(restoredBoard.knob(2) == Catch::Approx(0.66f));
    REQUIRE(restoredBoard.leds().padRgb[1] != restoredBoard.leds().padRgb[0]);
}

TEST_CASE("Atelier crossfades between synthesis engines on a timbre change", "[atelier]") {
    cartucho::AtelierModule changed, reference;
    cartucho::VirtualBoard changedBoard, referenceBoard;
    cartucho::FlashStore changedFlash, referenceFlash;
    changed.init(changedBoard, changedFlash);
    reference.init(referenceBoard, referenceFlash);
    changedBoard.setKey(12, 1.0f);
    referenceBoard.setKey(12, 1.0f);
    std::array<float, 512> changedL{}, changedR{}, referenceL{}, referenceR{};
    changed.processBlock(changedL.data(), changedR.data(), static_cast<int>(changedL.size()));
    reference.processBlock(referenceL.data(), referenceR.data(), static_cast<int>(referenceL.size()));
    const float changedLast = changedL.back();
    const float referenceLast = referenceL.back();
    changedBoard.setPad(5, 1.0f); // Piano -> clavinet engine.
    changed.processBlock(changedL.data(), changedR.data(), static_cast<int>(changedL.size()));
    reference.processBlock(referenceL.data(), referenceR.data(), static_cast<int>(referenceL.size()));
    float changedStep = std::abs(changedL[0] - changedLast),
          referenceStep = std::abs(referenceL[0] - referenceLast);
    for (int i = 1; i < static_cast<int>(changedL.size()); ++i) {
        changedStep = std::max(changedStep, std::abs(changedL[static_cast<size_t>(i)] - changedL[i - 1]));
        referenceStep =
            std::max(referenceStep, std::abs(referenceL[static_cast<size_t>(i)] - referenceL[i - 1]));
    }
    INFO("changed max step " << changedStep << ", uninterrupted max step " << referenceStep);
    REQUIRE(changedStep < referenceStep + 1.0e-3f);
}

TEST_CASE("Atelier preset change within one synthesis engine has no extra click", "[atelier][switch]") {
    cartucho::AtelierModule changed, reference;
    cartucho::VirtualBoard changedBoard, referenceBoard;
    cartucho::FlashStore changedFlash, referenceFlash;
    changed.init(changedBoard, changedFlash);
    reference.init(referenceBoard, referenceFlash);
    changedBoard.setKey(12, 1.0f);
    referenceBoard.setKey(12, 1.0f);
    std::array<float, 512> changedL{}, changedR{}, referenceL{}, referenceR{};
    changed.processBlock(changedL.data(), changedR.data(), static_cast<int>(changedL.size()));
    reference.processBlock(referenceL.data(), referenceR.data(), static_cast<int>(referenceL.size()));
    const float changedLast = changedL.back();
    const float referenceLast = referenceL.back();
    changedBoard.setPad(1, 1.0f); // Concert Grand -> Bright Grand, both use PianoVoice.
    changed.processBlock(changedL.data(), changedR.data(), static_cast<int>(changedL.size()));
    reference.processBlock(referenceL.data(), referenceR.data(), static_cast<int>(referenceL.size()));
    float changedStep = std::abs(changedL[0] - changedLast);
    float referenceStep = std::abs(referenceL[0] - referenceLast);
    for (int i = 1; i < static_cast<int>(changedL.size()); ++i) {
        changedStep = std::max(changedStep, std::abs(changedL[static_cast<size_t>(i)] - changedL[i - 1]));
        referenceStep =
            std::max(referenceStep, std::abs(referenceL[static_cast<size_t>(i)] - referenceL[i - 1]));
    }
    INFO("same-engine preset max step " << changedStep << ", uninterrupted max step " << referenceStep);
    REQUIRE(changedStep < referenceStep + 1.0e-3f);
}

TEST_CASE("Atelier sustain pedal and SELECT hold organ notes until released", "[atelier][sustain]") {
    const auto tailEnergy = [](bool pedalSustain, bool buttonSustain) {
        cartucho::AtelierModule module;
        cartucho::VirtualBoard board;
        cartucho::FlashStore flash;
        module.init(board, flash);
        std::array<float, 128> left{}, right{};
        board.setButton(cartucho::ButtonId::KnobBank, true);
        module.processBlock(left.data(), right.data(), 128);
        board.setButton(cartucho::ButtonId::KnobBank, false);
        module.processBlock(left.data(), right.data(), 128);
        board.setPad(6, 1.0f); // Pipe Organ, bank B.
        if (pedalSustain)
            board.setPedal(1.0f);
        if (buttonSustain)
            board.setButton(cartucho::ButtonId::Select, true);
        board.setKey(12, 1.0f);
        module.processBlock(left.data(), right.data(), 128);
        if (buttonSustain) {
            board.setButton(cartucho::ButtonId::Select, false);
            module.processBlock(left.data(), right.data(), 128);
        }
        for (int block = 0; block < 24; ++block)
            module.processBlock(left.data(), right.data(), 128);
        board.setKey(12, 0.0f);
        double energy = 0.0;
        for (int block = 0; block < 40; ++block) {
            module.processBlock(left.data(), right.data(), 128);
            for (float sample : left)
                energy += static_cast<double>(sample) * sample;
        }
        return energy;
    };
    const double released = tailEnergy(false, false);
    const double pedalHeld = tailEnergy(true, false);
    const double buttonHeld = tailEnergy(false, true);
    INFO("released=" << released << " pedal=" << pedalHeld << " SELECT=" << buttonHeld);
    REQUIRE(pedalHeld > released * 2.0);
    REQUIRE(buttonHeld > released * 2.0);
}

TEST_CASE("Atelier meio-pedal abafa o piano em parte", "[atelier][sustain]") {
    // Concert Grand (programa 0): toca, solta a tecla com o pedal numa posição e mede a cauda de 0,4 a 1,4 s.
    const auto tail = [](float pedal) {
        cartucho::AtelierModule module;
        cartucho::VirtualBoard board;
        cartucho::FlashStore flash;
        module.init(board, flash);
        std::array<float, 128> left{}, right{};
        board.setFader(1, 0.0f); // sem reverb: mede só as cordas
        board.setPedal(pedal);
        board.setKey(12, 0.8f);
        for (int block = 0; block < 60; ++block)
            module.processBlock(left.data(), right.data(), 128);
        board.setKey(12, 0.0f);
        double energy = 0.0;
        for (int block = 0; block < 480; ++block) {
            module.processBlock(left.data(), right.data(), 128);
            if (block >= 140)
                for (float sample : left)
                    energy += static_cast<double>(sample) * sample;
        }
        return energy;
    };
    const double up = tail(0.0f), half = tail(0.5f), down = tail(1.0f);
    INFO("sem pedal=" << up << " meio=" << half << " fundo=" << down);
    REQUIRE(half > up * 4.0);   // meio-pedal ainda sustenta
    REQUIRE(down > half * 1.5); // mas menos que o pedal no fundo
    REQUIRE(std::isfinite(half));
}

TEST_CASE("Atelier pitch-to-output is below one block", "[atelier]") {
    cartucho::AtelierModule module;
    cartucho::VirtualBoard board;
    cartucho::FlashStore flash;
    module.init(board, flash);
    board.setKey(12, 1.0f);
    std::array<float, 128> left{}, right{};
    module.processBlock(left.data(), right.data(), static_cast<int>(left.size()));
    auto first =
        std::find_if(left.begin(), left.end(), [](float sample) { return std::abs(sample) > 1.0e-7f; });
    REQUIRE(first != left.end());
    REQUIRE(std::distance(left.begin(), first) < 128);
}

TEST_CASE("Atelier sustains 16 voices plus effects under a quarter core", "[atelier][cpu]") {
    cartucho::AtelierModule module;
    cartucho::VirtualBoard board;
    cartucho::FlashStore flash;
    module.init(board, flash);
    for (int key = 0; key < 16; ++key)
        board.setKey(key, 1.0f);
    std::array<float, 128> left{}, right{};
    constexpr int blockCount = 44100 * 2 / 128;
    const std::clock_t start = std::clock();
    for (int block = 0; block < blockCount; ++block)
        module.processBlock(left.data(), right.data(), static_cast<int>(left.size()));
    const double cpu = static_cast<double>(std::clock() - start) / CLOCKS_PER_SEC;
    const double audioSeconds = static_cast<double>(blockCount * 128) / 44100.0;
    const double percent = 100.0 * cpu / audioSeconds;
    INFO("Atelier 16 voice CPU: " << percent << "% of one core");
    REQUIRE(percent < 25.0);
}

TEST_CASE("Atelier audio is deterministic and UI snapshots are race-free", "[atelier][thread]") {
    cartucho::AtelierModule first, second;
    cartucho::VirtualBoard firstBoard, secondBoard;
    cartucho::FlashStore firstFlash, secondFlash;
    first.init(firstBoard, firstFlash);
    second.init(secondBoard, secondFlash);
    for (int key : {12, 16, 19}) {
        firstBoard.setKey(key, 0.8f);
        secondBoard.setKey(key, 0.8f);
    }
    std::array<float, 128> firstL{}, firstR{}, secondL{}, secondR{};
    for (int i = 0; i < 100; ++i) {
        first.processBlock(firstL.data(), firstR.data(), 128);
        second.processBlock(secondL.data(), secondR.data(), 128);
        REQUIRE(firstL == secondL);
        REQUIRE(firstR == secondR);
    }
    std::thread audio([&] {
        for (int i = 0; i < 2000; ++i)
            first.processBlock(firstL.data(), firstR.data(), 128);
    });
    std::thread ui([&] {
        for (int i = 0; i < 2000; ++i)
            first.tickUi();
    });
    audio.join();
    ui.join();
}

TEST_CASE("Atelier K2 liga o tremolo do piano elétrico sem mudar o som de fábrica", "[atelier][knobs]") {
    // Rhodes (programa 3): K2 no padrão (0,10) = sem tremolo; K2 no máximo = envelope de amplitude oscilando.
    const auto modulation = [](float k2) {
        cartucho::AtelierModule module;
        cartucho::VirtualBoard board;
        cartucho::FlashStore flash;
        module.init(board, flash);
        std::array<float, 128> left{}, right{};
        board.setPad(3, 1.0f);
        module.processBlock(left.data(), right.data(), 128);
        board.setPad(3, 0.0f);
        board.setKnob(1, k2, false);
        board.setFader(1, 0.0f);
        board.setKey(12, 0.9f);
        std::vector<double> rms;
        for (int block = 0; block < 520; ++block) {
            module.processBlock(left.data(), right.data(), 128);
            if (block >= 40 && block % 8 == 0) {
                double e = 0.0;
                for (float s : left)
                    e += static_cast<double>(s) * s;
                rms.push_back(std::sqrt(e / 128.0));
            }
        }
        // Oscilação relativa: soma das variações de sinal do RMS em relação à tendência local.
        double wobble = 0.0;
        for (size_t i = 1; i + 1 < rms.size(); ++i)
            wobble += std::abs(rms[i] - 0.5 * (rms[i - 1] + rms[i + 1])) / std::max(1.0e-9, rms[i]);
        return wobble / static_cast<double>(rms.size());
    };
    const double factory = modulation(0.1f), full = modulation(1.0f);
    INFO("padrão=" << factory << " K2 máximo=" << full);
    REQUIRE(full > factory * 3.0);
}

TEST_CASE("Atelier divide o teclado com PATCH + pad e PATCH + tecla", "[atelier][divisao]") {
    // Toca uma tecla num módulo novo e devolve o áudio; `split` liga a mão esquerda em RHODES (pad 4 do banco
    // A).
    const auto play = [](bool split, int key, int splitKey, cartucho::FlashStore &flash) {
        cartucho::AtelierModule module;
        cartucho::VirtualBoard board;
        module.init(board, flash);
        std::array<float, 128> left{}, right{};
        board.setFader(1, 0.0f);
        if (split) {
            board.setButton(cartucho::ButtonId::Home, true);
            module.processBlock(left.data(), right.data(), 128);
            board.setPad(3, 1.0f);
            module.processBlock(left.data(), right.data(), 128);
            board.setPad(3, 0.0f);
            if (splitKey >= 0) {
                board.setKey(splitKey, 1.0f);
                module.processBlock(left.data(), right.data(), 128);
                board.setKey(splitKey, 0.0f);
            }
            module.processBlock(left.data(), right.data(), 128);
            board.setButton(cartucho::ButtonId::Home, false);
        } else {
            for (int i = 0; i < (splitKey >= 0 ? 4 : 3); ++i) // mesma contagem de blocos (fase do chorus)
                module.processBlock(left.data(), right.data(), 128);
        }
        for (int i = 0; i < 40; ++i) // deixa caudas e transições assentarem
            module.processBlock(left.data(), right.data(), 128);
        board.setKey(key, 0.8f);
        std::vector<float> out;
        for (int block = 0; block < 60; ++block) {
            module.processBlock(left.data(), right.data(), 128);
            out.insert(out.end(), left.begin(), left.end());
        }
        module.tickUi(); // grava o estado na flash
        return out;
    };
    const auto difference = [](const std::vector<float> &a, const std::vector<float> &b) {
        double diff = 0.0, energy = 0.0;
        for (size_t i = 0; i < a.size(); ++i) {
            diff += static_cast<double>(a[i] - b[i]) * (a[i] - b[i]);
            energy += static_cast<double>(a[i]) * a[i];
        }
        return diff / std::max(1.0e-12, energy);
    };
    cartucho::FlashStore plain, flash;
    const auto pianoLow = play(false, 2, -1, plain);
    const auto pianoHigh = play(false, 30, -1, plain);
    cartucho::FlashStore splitFlash;
    const auto splitLow = play(true, 2, -1, splitFlash);
    cartucho::FlashStore splitFlash2;
    const auto splitHigh = play(true, 30, -1, splitFlash2);
    INFO("grave: diferença " << difference(splitLow, pianoLow)
                             << ", agudo: " << difference(splitHigh, pianoHigh));
    CHECK(difference(splitLow, pianoLow) > 0.5);      // abaixo da divisão (C4) toca o Rhodes
    CHECK(difference(splitHigh, pianoHigh) < 1.0e-6); // acima, o piano de sempre

    // PATCH + tecla 3 move a divisão: a tecla 2 continua no Rhodes, a 5 volta ao piano.
    cartucho::FlashStore moved;
    const auto movedHigh = play(true, 5, 3, moved);
    const auto pianoFive = play(false, 5, 3, plain);
    CHECK(difference(movedHigh, pianoFive) < 1.0e-6);

    // A divisão volta ao reabrir (flash).
    const auto reopened = play(false, 2, -1, splitFlash);
    CHECK(difference(reopened, pianoLow) > 0.5);
}
