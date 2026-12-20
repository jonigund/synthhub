// OberVave, S1VAVE, FoMni, Jr-106 e FMEL-1: a parte comum (src/firmware/Fm1HostModule.h) e a ponte de cada
// um.
#include "firmware/FirmwareRegistry.h"
#include "firmware/WheelReading.h"
#include "tracks/FirmwareTrack.h"
#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
using namespace cartucho;
namespace {
std::vector<const char *> hosted() {
    std::vector<const char *> ids{"obervave", "s1vave", "fomni", "jr106"};
    if (FirmwareRegistry::instance().ids().contains("fmel1"))
        ids.push_back("fmel1");
    return ids;
}
struct Rig {
    VirtualBoard board;
    FlashStore flash;
    std::unique_ptr<FirmwareModule> module;
    int clock = 0;
    explicit Rig(const char *id, const juce::MemoryBlock *image = nullptr)
        : module(FirmwareRegistry::instance().create(id)) {
        REQUIRE(module != nullptr);
        if (image != nullptr)
            REQUIRE(flash.loadImage(image->getData(), image->getSize()));
        module->init(board, flash);
    }
    std::vector<float> play(double seconds) {
        std::vector<float> out;
        float left[128], right[128];
        for (int n = static_cast<int>(seconds * 44100 / 128); n > 0; --n) {
            module->processBlock(left, right, 128);
            for (float s : left)
                out.push_back(s);
            clock += 128 * 30;
            if (clock >= 44100) {
                clock -= 44100;
                module->tickUi();
            }
        }
        return out;
    }
    void tap(ButtonId button) {
        board.setButton(button, true);
        play(0.06);
        board.setButton(button, false);
        play(0.1);
    }
};
double peak(const std::vector<float> &x, size_t from = 0) {
    double p = 0;
    for (size_t i = from; i < x.size(); ++i) {
        REQUIRE(std::isfinite(x[i]));
        p = std::max(p, std::abs(static_cast<double>(x[i])));
    }
    return p;
}
// Frequência da oitava grave dominante por autocorrelação, em Hz.
double pitch(const std::vector<float> &x, size_t from) {
    constexpr int window = 8192;
    double best = 0;
    std::vector<double> r(900);
    for (int lag = 40; lag < 900; ++lag) {
        double s = 0;
        for (int i = 0; i < window; ++i)
            s += static_cast<double>(x[from + static_cast<size_t>(i)]) *
                 x[from + static_cast<size_t>(i + lag)];
        r[static_cast<size_t>(lag)] = s;
        best = std::max(best, s);
    }
    for (size_t lag = 41; lag < 899; ++lag)
        if (r[lag] > 0.9 * best && r[lag] >= r[lag - 1] && r[lag] >= r[lag + 1]) {
            const double d = 0.5 * (r[lag - 1] - r[lag + 1]) / (r[lag - 1] - 2 * r[lag] + r[lag + 1]);
            return 44100.0 / (static_cast<double>(lag) + d);
        }
    return 0;
}
int painted(const Framebuffer &screen) {
    return static_cast<int>(std::count_if(screen.pixels.begin(), screen.pixels.end(),
                                          [&](uint16_t p) { return p != screen.pixels[0]; }));
}
} // namespace

TEST_CASE("Firmwares hospedados tocam, desenham e ficam em silêncio em repouso", "[firmware][fm1host]") {
    for (const char *id : hosted()) {
        INFO("firmware " << id);
        Rig rig(id);
        CHECK(peak(rig.play(2.0)) < 1e-4);
        CHECK(painted(rig.board.display()) > 800);
        rig.board.setKey(12, 0.8f);
        const auto note = rig.play(1.0);
        CHECK(peak(note) > 0.01);
        CHECK(peak(note) < 1.0);
        rig.board.setKey(12, 0.0f);
        rig.play(12.0);
        CHECK(peak(rig.play(1.0)) < 2e-3); // a cauda acaba
        if (const auto folder = juce::SystemStats::getEnvironmentVariable("FM1_TELAS", {});
            folder.isNotEmpty()) {
            juce::FileOutputStream out(juce::File(folder).getChildFile(juce::String(id) + ".ppm"));
            out << "P6\n240 240\n255\n";
            for (uint16_t p : rig.board.display().pixels) {
                const uint8_t rgb[3] = {static_cast<uint8_t>((p >> 11) << 3),
                                        static_cast<uint8_t>((p >> 5) << 2), static_cast<uint8_t>(p << 3)};
                out.write(rgb, 3);
            }
        }
    }
}

TEST_CASE("Firmwares hospedados religam no estado de fábrica", "[firmware][fm1host]") {
    for (const char *id : hosted()) {
        INFO("firmware " << id);
        const auto run = [&](bool disturb) {
            Rig rig(id);
            if (disturb) {
                for (int k : {0, 1, 2, 3, 5, 6, 7})
                    for (int i = 0; i < 9; ++i) {
                        rig.board.setKnob(k, 1.0f, true);
                        rig.play(0.01);
                    }
                rig.tap(ButtonId::Arp);
                rig.board.setKey(8, 1.0f);
                rig.board.setPad(3, 1.0f);
                rig.play(0.4);
                return std::vector<float>{};
            }
            rig.play(0.4);
            rig.board.setKey(12, 0.8f);
            return rig.play(0.7);
        };
        const auto first = run(false);
        run(true);
        CHECK(first == run(false));
    }
}

TEST_CASE("Firmwares hospedados: K5 é o volume, até o silêncio e sem estalo", "[firmware][fm1host]") {
    auto ids = hosted();
    ids.push_back("smksynth");
    for (const char *id : ids) {
        INFO("firmware " << id);
        Rig rig(id);
        rig.play(0.3);
        for (int key : {7, 12, 16})
            rig.board.setKey(key, 0.8f);
        const auto loud = rig.play(0.5);
        double step = 0;
        for (size_t i = 11025; i < loud.size(); ++i)
            step = std::max(step, std::abs(static_cast<double>(loud[i]) - loud[i - 1]));
        rig.board.setKnob(4, 0.0f, false); // de uma vez, o pior caso
        const auto fade = rig.play(0.3);
        double fadeStep = 0;
        for (size_t i = 1; i < fade.size(); ++i)
            fadeStep = std::max(fadeStep, std::abs(static_cast<double>(fade[i]) - fade[i - 1]));
        CHECK(fadeStep <= step * 1.5);
        CHECK(peak(fade, 8820) < 1e-5);
        rig.board.setKnob(4, 0.5f, false);
        const auto half = rig.play(0.5);
        CHECK(peak(half, 8820) > 0.0);
    }
}

TEST_CASE("Firmwares hospedados: rodas em repouso não desafinam, e cada uma faz a sua parte",
          "[firmware][fm1host]") {
    for (const char *id : hosted()) {
        INFO("firmware " << id);
        const auto sustained = [&](float bend, float mod) {
            Rig rig(id);
            rig.play(0.5); // as leituras assentam
            rig.board.setWheel(Wheel::Pitch, bend);
            rig.board.setWheel(Wheel::Mod, mod);
            rig.play(0.1);
            rig.board.setKey(12, 0.8f);
            return rig.play(1.0);
        };
        const auto rest = sustained(0.0f, 0.0f);
        const double base = pitch(rest, 3000), up = pitch(sustained(1.0f, 0.0f), 3000),
                     down = pitch(sustained(-1.0f, 0.0f), 3000);
        REQUIRE(base > 0);
        const auto semitones = [&](double f) { return 12.0 * std::log2(f / base); };
        INFO("base " << base << " Hz, acima " << semitones(up) << ", abaixo " << semitones(down));
        CHECK(std::abs(semitones(up) - 2.0) < 0.25);
        CHECK(std::abs(semitones(down) + 2.0) < 0.25);
        CHECK_FALSE(rest == sustained(0.0f, 1.0f));
    }
}

// Um motor que soma ao buffer anterior, ou um estado preso ao bloco, soa diferente conforme o buffer do
// sistema.
TEST_CASE("O som da nota não depende do tamanho do bloco de áudio", "[firmware][bloco]") {
    for (const auto &id : FirmwareRegistry::instance().ids()) {
        INFO("firmware " << id.toStdString());
        // Parte do som que se repete exatamente a cada 128 amostras, em relação ao total.
        Rig rig(id.toRawUTF8());
        rig.play(1.0);
        rig.board.setKey(13, 0.8f);
        rig.play(0.5);
        const auto note = rig.play(2.0);
        double locked = 0, total = 0;
        constexpr size_t kBlocks = 128;
        for (size_t from = 0; from + kBlocks * 128 <= note.size(); from += kBlocks * 128) {
            std::array<double, 128> mean{};
            double dc = 0;
            for (size_t i = 0; i < kBlocks * 128; ++i)
                mean[i % 128] += note[from + i] / double(kBlocks);
            for (double m : mean)
                dc += m / 128.0;
            for (double m : mean)
                locked += (m - dc) * (m - dc);
            for (size_t i = 0; i < kBlocks * 128; ++i)
                total += note[from + i] * note[from + i] / double(kBlocks);
        }
        const double share = std::sqrt(locked / (total + 1e-30));
        if (juce::SystemStats::getEnvironmentVariable("LIVE_VERBOSE", {}).isNotEmpty())
            std::printf("%-9s presa ao bloco: %.3f\n", id.toRawUTF8(), share);
        CHECK(share < 0.2);
    }
}

// Frequência perto da esperada (até 1,5 semitom); 0 se o som não estiver ali.
double pitchNear(const std::vector<float> &x, size_t from, double expected) {
    const int window =
        static_cast<int>(12 * 44100.0 / expected); // 12 ciclos: curto o bastante para o vibrato
    const int lo = static_cast<int>(44100.0 / expected / 1.0905),
              hi = static_cast<int>(44100.0 / expected * 1.0905) + 1;
    std::vector<double> r;
    for (int lag = lo; lag <= hi; ++lag) {
        double s = 0, a = 0, b = 0;
        for (int i = 0; i < window; ++i) {
            const double u = x[from + static_cast<size_t>(i)], v = x[from + static_cast<size_t>(i + lag)];
            s += u * v;
            a += u * u;
            b += v * v;
        }
        r.push_back(s / std::sqrt(a * b + 1e-30));
    }
    const auto at = static_cast<size_t>(std::max_element(r.begin(), r.end()) - r.begin());
    if (r[at] < 0.5 || at == 0 || at + 1 == r.size())
        return 0;
    const double d = 0.5 * (r[at - 1] - r[at + 1]) / (r[at - 1] - 2 * r[at] + r[at + 1]);
    return 44100.0 / (lo + static_cast<double>(at) + d);
}

TEST_CASE("Leitura das rodas como a do teclado", "[firmware][rodas]") {
    CHECK(rawPitchWheel(0.0f) == 511);
    CHECK(rawPitchWheel(1.0f) == 1022);
    CHECK(rawPitchWheel(-1.0f) == 0);
    CHECK(rawModWheel(0.0f) == 620);
    CHECK(rawModWheel(0.5f) < rawModWheel(0.1f)); // para cima = leitura menor
    CHECK(rawModWheel(1.0f) == 485);
}

// Estes leem as rodas pelo conversor analógico do teclado, em que a de modulação parada dá leitura alta.
TEST_CASE("Rodas lidas pelo conversor do teclado: paradas não mexem no som, e giram por igual",
          "[firmware][rodas]") {
    struct Kind {
        const char *id;
        double range;    // semitons da roda de afinação, de fábrica
        int key;         // a tecla que soa em C4
        int vibratoPad;  // pad que liga o vibrato da roda de modulação; -1 se já vem ligado
        bool hasVibrato; // no Skiff, de fábrica, a roda não está ligada a nada
    };
    const std::array<Kind, 5> kinds{{{"fmini1", 2, 12, -1, true},
                                     {"snoop37", 7, 36, -1, true},
                                     {"smksynth", 2, 12, -1, true},
                                     {"smktron", 2, 12, 9, true},
                                     {"skiff", 2, 12, -1, false}}};
    for (const auto &[id, range, key, vibratoPad, hasVibrato] : kinds) {
        if (!FirmwareRegistry::instance().ids().contains(id))
            continue;
        INFO("firmware " << id);
        const auto play = [&, id = id, key = key, vibratoPad = vibratoPad](float bend, float mod) {
            Rig rig(id);
            rig.play(0.6);
            if (vibratoPad >= 0) {
                rig.board.setPad(vibratoPad, 0.8f);
                rig.play(0.1);
                rig.board.setPad(vibratoPad, 0.0f);
                rig.play(0.1);
            }
            rig.board.setWheel(Wheel::Pitch, bend);
            rig.board.setWheel(Wheel::Mod, mod);
            rig.play(0.2);
            rig.board.setKey(key, 0.8f);
            return rig.play(2.2);
        };
        // Semitons da nota tocada em relação a C4, instante a instante, perto do valor esperado.
        const auto track = [&](const std::vector<float> &note, double expected) {
            std::vector<double> f;
            for (size_t at = 13000; at + 6400 < note.size(); at += 700) {
                const double hz = pitchNear(note, at, 261.626 * std::exp2(expected / 12.0));
                if (hz > 0)
                    f.push_back(12.0 * std::log2(hz / 261.626));
            }
            std::sort(f.begin(), f.end());
            return f;
        };
        const auto middle = [](const std::vector<double> &f) { return f.empty() ? 99.0 : f[f.size() / 2]; };
        const auto wobble = [](const std::vector<double> &f) {
            return f.empty() ? 0.0 : 100.0 * (f[f.size() * 9 / 10] - f[f.size() / 10]);
        };
        const auto still = play(0, 0), moved = play(0, 1);
        const auto rest = track(still, 0), turned = track(moved, 0);
        const double tuned = middle(rest); // há timbres levemente desafinados de propósito
        const double half = middle(track(play(0.5f, 0), range / 2)) - tuned,
                     up = middle(track(play(1, 0), range)) - tuned,
                     down = middle(track(play(-1, 0), -range)) - tuned;
        if (juce::SystemStats::getEnvironmentVariable("LIVE_VERBOSE", {}).isNotEmpty())
            std::printf("%-9s parada %.2f st, %.1f cents, girada %.1f; meio %.2f, acima %.2f, abaixo %.2f\n",
                        id, middle(rest), wobble(rest), wobble(turned), half, up, down);
        CHECK(std::abs(tuned) < 0.5);
        CHECK(std::abs(half - range / 2) < 0.25);
        CHECK(std::abs(up - range) < 0.25);
        CHECK(std::abs(down + range) < 0.25);
        CHECK(wobble(rest) < 50.0);
        if (hasVibrato)
            CHECK(wobble(turned) > wobble(rest) + 5.0);
    }
}

TEST_CASE("Firmwares hospedados guardam o que o usuário salvou", "[firmware][fm1host]") {
    for (const char *id : hosted()) {
        INFO("firmware " << id);
        juce::MemoryBlock saved;
        {
            Rig rig(id);
            const auto factory = rig.flash.image();
            rig.play(0.3);
            rig.board.setKnob(0, 5.0f, true);
            rig.play(0.2);
            rig.tap(ButtonId::Save);
            if (std::strcmp(id, "jr106") == 0) { // SAVE e depois o número, num pad de baixo
                rig.board.setPad(8, 1.0f);
                rig.play(0.06);
                rig.board.setPad(8, 0.0f);
                rig.play(0.1);
            } else
                rig.tap(ButtonId::Save);
            rig.play(8.0); // gravam sozinhos depois do silêncio
            saved = rig.flash.image();
            CHECK_FALSE(saved == factory);
        }
        Rig again(id, &saved);
        again.play(8.0);
        // O que foi salvo continua lá ao religar, sem gravar por cima.
        CHECK(again.flash.image() == saved);
    }
}

TEST_CASE("Firmwares hospedados respondem à tecla em até 6 ms e um acorde cabe na escala",
          "[firmware][fm1host]") {
    for (const char *id : hosted()) {
        INFO("firmware " << id);
        Rig rig(id);
        rig.play(0.5);
        rig.board.setKey(12, 0.85f);
        const auto note = rig.play(0.5);
        const auto first =
            std::find_if(note.begin(), note.end(), [](float s) { return std::abs(s) > 1e-4f; });
        CHECK(static_cast<double>(first - note.begin()) * 1000.0 / 44100.0 <= 6.0);
        for (int key : {7, 16, 19})
            rig.board.setKey(key, 0.85f);
        CHECK(peak(rig.play(1.0)) * FirmwareTrack::firmwareLevelGain(id) < 1.0);
    }
}

// O app do Android usa essa luz para saber se a tela mostra as oito barras ou uma página de quatro controles.
TEST_CASE("Jr-106: a luz de PATCH fica acesa só no painel principal", "[firmware][fm1host]") {
    const auto onPanel = [](Rig &rig) {
        rig.play(0.2);
        return (rig.board.mutableLeds().buttons >> static_cast<unsigned>(ButtonId::Home) & 1u) != 0;
    };
    Rig rig("jr106");
    CHECK(onPanel(rig));
    for (auto button : {ButtonId::Fx, ButtonId::Select, ButtonId::Arp, ButtonId::Seq, ButtonId::Glo}) {
        INFO("botão " << static_cast<int>(button));
        rig.tap(button);
        CHECK_FALSE(onPanel(rig));
        rig.tap(ButtonId::Home);
        CHECK(onPanel(rig));
    }
}

// O limitador do firmware ficou de fora (prepare_jr106.py): nenhum timbre pode precisar dele.
TEST_CASE("Jr-106: os 256 timbres com seis notas em força máxima cabem na escala", "[firmware][fm1host]") {
    Rig rig("jr106");
    double loudest = 0, quietest = 1;
    for (int patch = 0; patch < 256; ++patch) {
        INFO("timbre " << patch);
        rig.play(0.1);
        for (int key : {0, 7, 12, 16, 19, 24})
            rig.board.setKey(key, 1.0f);
        const double p = peak(rig.play(1.2));
        CHECK(p < 1.0);
        loudest = std::max(loudest, p);
        quietest = std::min(quietest, p);
        for (int key : {0, 7, 12, 16, 19, 24})
            rig.board.setKey(key, 0.0f);
        rig.play(0.1);
        rig.tap(ButtonId::Right);
    }
    if (juce::SystemStats::getEnvironmentVariable("LIVE_VERBOSE", {}).isNotEmpty())
        std::printf("jr106: pico de %.1f a %.1f dBFS\n", 20 * std::log10(quietest + 1e-9),
                    20 * std::log10(loudest));
}

// Sonda: pico e RMS de um acorde em cada timbre, para escolher o ganho da pista (FirmwareTrack).
TEST_CASE("Sonda: nível de cada timbre dos firmwares hospedados", "[.fm1-niveis]") {
    auto ids = hosted();
    ids.push_back("smksynth");
    for (const char *id : ids) {
        const int knob = std::strcmp(id, "fomni") == 0 ? 0 : 7;
        const int steps = std::strcmp(id, "fmel1") == 0 ? 6 : std::strcmp(id, "fomni") == 0 ? 1 : 64;
        Rig rig(id);
        std::vector<double> peaks;
        for (int program = 0; program < steps; ++program) {
            rig.play(0.2);
            for (int key : {7, 12, 16, 19})
                rig.board.setKey(key, 0.85f);
            peaks.push_back(20 * std::log10(peak(rig.play(1.0)) + 1e-9));
            for (int key : {7, 12, 16, 19})
                rig.board.setKey(key, 0.0f);
            rig.play(0.5);
            rig.board.setKnob(knob, 1.0f, true);
        }
        std::printf("%s:", id);
        for (double p : peaks)
            std::printf(" %.0f", p);
        std::puts("");
    }
}

// Sonda: uma tela por knob girado e por botão apertado (FM1_TELAS=pasta), para montar Mundos.kt.
TEST_CASE("Sonda: o que cada knob e cada botão faz na tela", "[.fm1-mapa]") {
    const juce::File folder(juce::SystemStats::getEnvironmentVariable("FM1_TELAS", "."));
    for (const char *id : hosted())
        for (int what = -1; what < 26; ++what) {
            Rig rig(id);
            rig.play(0.6);
            if (what >= 0 && what < 8)
                for (int i = 0; i < 4; ++i) {
                    rig.board.setKnob(what, 1.0f, true);
                    rig.play(0.05);
                }
            else if (what >= 8)
                rig.tap(static_cast<ButtonId>(what - 8));
            rig.play(0.3);
            juce::FileOutputStream out(folder.getChildFile(
                juce::String(id) + "-" + juce::String(what + 1).paddedLeft('0', 2) + ".raw"));
            out.setPosition(0);
            out.write(rig.board.display().pixels.data(), rig.board.display().pixels.size() * 2);
        }
}
