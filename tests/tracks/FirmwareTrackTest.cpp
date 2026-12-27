#include "../../src/tracks/FirmwareTrack.h"
#include "../../src/firmware/atelier/AtelierModule.h"

#include <array>
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cmath>
#include <thread>

namespace {
cartucho::Profile profile37() {
    cartucho::Profile profile;
    profile.keys.count = 37;
    return profile;
}

cartucho::AutoFitResult mapKey12() {
    cartucho::AutoFitResult map;
    map.rotas.push_back({cartucho::RouteType::Direct,
                         {cartucho::ControlKind::Key, 12},
                         {cartucho::ControlKind::Key, 12},
                         -1,
                         0});
    return map;
}
} // namespace

TEST_CASE("FirmwareTrack roteia, reamostra e solta notas", "[F5.2]") {
    auto firmware = std::make_unique<cartucho::AtelierModule>();
    cartucho::FirmwareTrack track(std::move(firmware), profile37(), mapKey12());
    track.prepare(48000.0, 512);
    track.handle({0, cartucho::ControlKind::Key, 12, 60, 1, 0.8f, false, 0});

    double energy = 0.0;
    constexpr int kBlock = 512;
    juce::AudioBuffer<float> buffer(2, kBlock);
    for (int block = 0; block < 48000 / kBlock; ++block) {
        buffer.clear();
        track.process(buffer);
        for (int i = 0; i < kBlock; ++i) {
            const float sample = buffer.getSample(0, i);
            REQUIRE(std::isfinite(sample));
            energy += sample * sample;
        }
    }
    REQUIRE(std::sqrt(energy / 48000.0) > 0.01);
    track.allNotesOff();
    REQUIRE(track.board().keysHeld() == 0);
    buffer.clear();
    track.process(buffer);
    for (int i = 0; i < kBlock; ++i)
        REQUIRE(std::isfinite(buffer.getSample(0, i)));
    track.tickUi();
    REQUIRE(track.board().display().writes > 0);
}

TEST_CASE("FirmwareTrack guarda o som com o áudio rodando em outra thread", "[live]") {
    cartucho::FirmwareTrack track(std::make_unique<cartucho::AtelierModule>(), profile37(), mapKey12());
    track.prepare(48000.0, 256);
    std::atomic<bool> tocando{true};
    std::thread audio([&] {
        juce::AudioBuffer<float> buffer(2, 256);
        while (tocando.load()) {
            buffer.clear();
            track.process(buffer);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    });
    cartucho::FlashStore vazia, guardada;
    bool tudo = true;
    for (int i = 0; i < 20; ++i)
        tudo = track.captureState(guardada, true) && tudo;
    tocando.store(false);
    audio.join();
    CHECK(tudo);
    CHECK(guardada.image() != vazia.image());

    // O aparelho de áudio sumiu: desiste em meio segundo e não deixa pedido pendurado na cópia que vai sumir.
    {
        cartucho::FlashStore passageira;
        CHECK_FALSE(track.captureState(passageira, true));
    }
    juce::AudioBuffer<float> buffer(2, 256);
    buffer.clear();
    track.process(buffer);

    // E a cena volta em outra pista, sem tocar no arquivo da flash normal.
    const auto pasta = juce::File::createTempFile("cartucho-cena-pista");
    REQUIRE(pasta.createDirectory());
    {
        cartucho::FirmwareTrack outra(std::make_unique<cartucho::AtelierModule>(), profile37(), mapKey12(),
                                      {}, pasta);
        const auto imagem = guardada.image();
        CHECK_FALSE(outra.useScene(imagem.getData(), 10, track.panelPosition()));
        REQUIRE(outra.useScene(imagem.getData(), imagem.getSize(), track.panelPosition()));
        outra.prepare(48000.0, 256);
        cartucho::FlashStore copia;
        CHECK(outra.captureState(copia, false));
    }
    CHECK(pasta.findChildFiles(juce::File::findFiles, true).isEmpty());
    pasta.deleteRecursively();
}
