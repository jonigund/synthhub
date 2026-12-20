// Modo Live: o som editado volta só com a cópia da flash? Os testes [live] aprovam ou reprovam;
// a sonda [.live-sonda] (oculta) só mede.
#include "firmware/FirmwareRegistry.h"
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>
#include <juce_dsp/juce_dsp.h>
using namespace cartucho;
namespace {
struct Placa {
    VirtualBoard board;
    std::unique_ptr<FlashStore> flash;
    std::unique_ptr<FirmwareModule> m;
    double ms = 0;
    int clock = 0;
    Placa(const juce::String &id, const juce::File &f) {
        flash = std::make_unique<FlashStore>(f);
        m = FirmwareRegistry::instance().create(id);
        auto t = std::chrono::steady_clock::now();
        m->init(board, *flash);
        ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
    }
    ~Placa() {
        m.reset();
        flash.reset();
    }
    std::vector<float> toca(double seg) {
        // Blocos inteiros: nada do que foi gerado se perde, e dois trechos seguidos emendam sem salto.
        int n = (int(seg * 44100) + 255) / 256 * 256;
        std::vector<float> l(static_cast<size_t>(n)), r(static_cast<size_t>(n)), o;
        for (int at = 0; at < n; at += 256) {
            m->processBlock(l.data() + at, r.data() + at, 256);
            clock += 256 * 30;
            while (clock >= 44100) {
                clock -= 44100;
                m->tickUi();
            }
        }
        for (int i = 0; i < n; ++i)
            o.push_back(l[size_t(i)] + r[size_t(i)]);
        return o;
    }
    void gira(int k, float d) {
        int n = int(std::lround(std::abs(d)));
        for (int i = 0; i < n; ++i) {
            board.setKnob(k, d > 0 ? 1.f : -1.f, true);
            toca(0.02);
        }
        board.setKnob(k, 0.f, true);
        toca(0.1);
    }
    void aperta(int b) {
        board.setButton(ButtonId(b), true);
        toca(0.06);
        board.setButton(ButtonId(b), false);
        toca(0.15);
    }
    std::vector<float> nota() {
        if (m->info().id == "x0x") {
            for (int i : {0, 4, 8}) {
                board.setPad(i, .9f);
                toca(.1);
                board.setPad(i, 0);
                toca(.1);
            }
            aperta(10);
            auto a = toca(2.0);
            aperta(10);
            return a;
        }
        board.setKey(17, 0.8f);
        auto a = toca(1.0);
        board.setKey(17, 0);
        auto b = toca(1.5);
        a.insert(a.end(), b.begin(), b.begin() + 22050);
        return a;
    }
};
std::vector<double> bandas(const std::vector<float> &x) {
    static juce::dsp::FFT fft(13);
    std::vector<double> b(30, 1e-12);
    juce::dsp::WindowingFunction<float> w(8192, juce::dsp::WindowingFunction<float>::hann);
    for (size_t at = 0; at + 8192 <= x.size(); at += 4096) {
        std::vector<float> d(16384, 0.f);
        std::copy_n(x.begin() + long(at), 8192, d.begin());
        w.multiplyWithWindowingTable(d.data(), 8192);
        fft.performFrequencyOnlyForwardTransform(d.data());
        for (int i = 4; i < 4096; ++i) {
            int k = int(3 * std::log2(i * 44100.0 / 8192 / 20));
            if (k >= 0 && k < 30)
                b[size_t(k)] += double(d[size_t(i)]) * d[size_t(i)];
        }
    }
    for (auto &v : b)
        v = 10 * std::log10(v);
    return b;
}
double dif(const std::vector<float> &a, const std::vector<float> &b) {
    auto x = bandas(a), y = bandas(b);
    double m = std::max(*std::max_element(x.begin(), x.end()), *std::max_element(y.begin(), y.end())), s = 0;
    int n = 0;
    for (size_t i = 0; i < 30; ++i)
        if (std::max(x[i], y[i]) > m - 45) {
            s += std::abs(std::max(x[i], m - 60) - std::max(y[i], m - 60));
            ++n;
        }
    return n ? s / n : 0;
}
double rms(const std::vector<float> &a) {
    double s = 0;
    for (float v : a)
        s += double(v) * v;
    return std::sqrt(s / double(a.size()));
}
struct F {
    const char *id;
    std::array<int, 4> col;
    int passo, depois, pagina;
};
} // namespace
TEST_CASE("Sonda: o som volta igual so com a flash?", "[.live-sonda]") {
    const F fs[] = {{"atelier", {0, 4, 5, 7}, -1, -1, -1}, {"erik37", {0, 1, 2, 3}, 0, -1, 17},
                    {"fmini1", {0, 1, 2, 3}, -1, 17, 1},   {"smksynth", {5, 6, 7, 0}, 3, -1, 4},
                    {"snoop37", {0, 1, 2, 3}, 7, -1, 4},   {"skiff", {0, 1, 2, 3}, 7, -1, 4},
                    {"x0x", {0, 1, 2, 3}, 7, -1, 4},       {"zen1", {0, 1, 2, 3}, 7, -1, 0},
                    {"smktron", {5, 6, 7, 0}, -1, 6, 4}};
    auto dir = juce::File::createTempFile("live");
    dir.createDirectory();
    std::printf("%-9s %-8s | fabrica repete | so flash  flash+knobs | visor%% | rms | init ms | flash zip | "
                "gravar ms\n",
                "fw", "caso");
    for (auto &f : fs)
        for (int caso = 0; caso < 3; ++caso) {
            if (!FirmwareRegistry::instance().ids().contains(f.id))
                continue;
            auto arq = dir.getChildFile("a.bin"), copia = dir.getChildFile("b.bin");
            arq.deleteFile();
            copia.deleteFile();
            std::array<float, 8> k{};
            std::array<float, 8> k0{};
            std::vector<float> fab, orig, rep;
            std::array<float, 4> fd{};
            auto liga = [&](Placa &p) { p.toca(0.5); };
            {
                Placa p(f.id, dir.getChildFile("c.bin"));
                liga(p);
                fab = p.nota();
                for (int i = 0; i < 8; ++i)
                    k0[size_t(i)] = p.board.knob(i);
            }
            dir.getChildFile("c.bin").deleteFile();
            Framebuffer visor{};
            double ms = 0, gravou = 0;
            {
                Placa p(f.id, arq);
                liga(p);
                if (caso == 0) {
                    if (p.m->presetCount() > 0) {
                        p.m->requestPreset(9);
                        p.toca(.3);
                    } else
                        for (int i = 0; i < 3; ++i) {
                            if (f.passo >= 0)
                                p.gira(f.passo, 1.f);
                            else
                                p.aperta(f.depois);
                        }
                }
                if (caso == 2 && f.pagina >= 0)
                    p.aperta(f.pagina);
                if (caso >= 1 && p.m->presetCount() > 0) {
                    for (int i = 0; i < 4; ++i)
                        p.board.setKnob(f.col[size_t(i)], i % 2 ? 0.3f : 0.75f, false);
                } else if (caso >= 1) {
                    const float d[] = {20.f, -20.f, 15.f, -15.f};
                    for (int i = 0; i < 4; ++i)
                        p.gira(f.col[size_t(i)], d[i]);
                }
                p.toca(juce::SystemStats::getEnvironmentVariable("ESPERA", "0.2").getDoubleValue());
                visor = p.board.display();
                {
                    FlashStore fs;
                    fs.copyFrom(*p.flash);
                    auto t0 = std::chrono::steady_clock::now();
                    if (!p.m->storeState(fs))
                        std::printf("NAO GRAVOU ");
                    gravou = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0)
                                 .count();
                    auto im = fs.image();
                    copia.replaceWithData(im.getData(), im.getSize());
                }
                for (int i = 0; i < 8; ++i)
                    k[size_t(i)] = p.board.knob(i);
                orig = p.nota();
                rep = p.nota();
            }
            std::vector<float> so, com;
            double pix = 0;
            {
                Placa p(f.id, copia);
                liga(p);
                so = p.nota();
                ms = p.ms;
            }
            {
                auto c2 = dir.getChildFile("d.bin");
                arq.deleteFile();
                copia.copyFileTo(c2);
                Placa p(f.id, c2);
                p.toca(.1);
                for (int i = 0; i < 8; ++i)
                    if (std::abs(k[size_t(i)] - k0[size_t(i)]) > 1e-3f)
                        p.board.setKnob(i, k[size_t(i)], false);
                liga(p);
                int n = 0;
                for (size_t i = 0; i < visor.pixels.size(); ++i)
                    n += visor.pixels[i] != p.board.display().pixels[i];
                pix = 100.0 * n / double(visor.pixels.size());
                com = p.nota();
            }
            juce::MemoryBlock mb;
            copia.loadFileAsData(mb);
            juce::MemoryOutputStream z;
            {
                juce::GZIPCompressorOutputStream g(z);
                g.write(mb.getData(), mb.getSize());
            }
            std::printf("%-9s %-8s | %6.1f %6.1f | %6.1f %6.1f | %5.1f | %.4f | %.1f | %d | %.2f\n", f.id,
                        caso == 0   ? "preset"
                        : caso == 1 ? "knobs"
                                    : "pagina+k",
                        dif(orig, fab), dif(orig, rep), dif(orig, so), dif(orig, com), pix, rms(orig), ms,
                        int(z.getDataSize()), gravou);
            std::fflush(stdout);
        }
    dir.deleteRecursively();
}

namespace {
// Edita o som sem salvar nada pelo firmware.
void editaSom(Placa &p, const std::array<int, 4> &col) {
    if (p.m->presetCount() > 0) {
        p.m->requestPreset(9);
        p.toca(.3);
        for (int i = 0; i < 4; ++i)
            p.board.setKnob(col[size_t(i)], i % 2 ? .3f : .75f, false);
    } else {
        const float d[] = {20.f, -20.f, 15.f, -15.f};
        for (int i = 0; i < 4; ++i)
            p.gira(col[size_t(i)], d[i]);
    }
    p.toca(.2);
}
juce::MemoryBlock grava(Placa &p) {
    FlashStore copia;
    copia.copyFrom(*p.flash);
    REQUIRE(p.m->storeState(copia));
    return copia.image();
}
int bytesDiferentes(const juce::MemoryBlock &a, const juce::MemoryBlock &b) {
    int n = 0;
    for (size_t i = 0; i < a.getSize(); ++i)
        n += a[i] != b[i];
    return n;
}
// A gravação alterna entre setores: cada setor que mudou em `b` tem de ser o conteúdo de algum setor de `a`,
// fora o cabeçalho (contador e somas de verificação). Devolve a maior diferença encontrada, em bytes.
int conteudoDiferente(const juce::MemoryBlock &a, const juce::MemoryBlock &b) {
    constexpr size_t setor = 4096;
    int pior = 0;
    for (size_t at = 0; at < b.getSize(); at += setor) {
        const auto *novo = static_cast<const uint8_t *>(b.getData()) + at;
        if (std::memcmp(novo, static_cast<const uint8_t *>(a.getData()) + at, setor) == 0)
            continue;
        int menor = int(setor);
        for (size_t j = 0; j < a.getSize(); j += setor) {
            const auto *velho = static_cast<const uint8_t *>(a.getData()) + j;
            int n = 0;
            for (size_t i = 0; i < setor && n < menor; ++i)
                n += novo[i] != velho[i];
            menor = std::min(menor, n);
        }
        pior = std::max(pior, menor);
    }
    return pior;
}
const std::pair<const char *, std::array<int, 4>> kFirmwares[] = {
    {"atelier", {0, 4, 5, 7}},  {"erik37", {0, 1, 2, 3}},  {"fmini1", {0, 1, 2, 3}},
    {"smksynth", {5, 6, 7, 0}}, {"snoop37", {0, 1, 2, 3}}, {"skiff", {0, 1, 2, 3}},
    {"x0x", {0, 1, 2, 3}},      {"zen1", {0, 1, 2, 3}},    {"smktron", {5, 6, 7, 0}},
    {"obervave", {0, 1, 2, 3}}, {"s1vave", {0, 1, 2, 3}},  {"fomni", {0, 1, 2, 3}},
    {"fmel1", {0, 1, 2, 3}},    {"jr106", {0, 1, 2, 3}}};
} // namespace

TEST_CASE("Modo Live: o som editado volta so com a copia da flash", "[live][firmware]") {
    auto dir = juce::File::createTempFile("live");
    REQUIRE(dir.createDirectory());
    for (const auto &[id, col] : kFirmwares) {
        if (!FirmwareRegistry::instance().ids().contains(id))
            continue;
        INFO("firmware " << id);
        auto a = dir.getChildFile("a.bin"), b = dir.getChildFile("b.bin"), c = dir.getChildFile("c.bin");
        for (auto &f : {a, b, c})
            f.deleteFile();
        juce::MemoryBlock editado, voltou, fabrica;
        std::vector<float> somEditado, somVoltou, somFabrica;
        {
            Placa p(id, a);
            p.toca(.5);
            fabrica = grava(p);
            somFabrica = p.nota();
        }
        a.deleteFile();
        {
            Placa p(id, a);
            p.toca(.5);
            editaSom(p, col);
            editado = grava(p);
            somEditado = p.nota();
        }
        REQUIRE(b.replaceWithData(editado.getData(), editado.getSize()));
        { // Outra cena do mesmo firmware no meio, tocando, nao pode contaminar a volta.
            Placa p(id, c);
            p.toca(.2);
            for (int k = 0; k < 8; ++k)
                p.gira(k, k % 2 ? 9.f : -9.f);
            p.board.setKey(20, 1.f);
            p.board.setWheel(Wheel::Mod, 1.f);
            p.toca(.3);
        }
        {
            Placa p(id, b);
            p.toca(.5);
            voltou = grava(p);
            somVoltou = p.nota();
        }
        const double mudou = dif(somEditado, somFabrica), sobrou = dif(somEditado, somVoltou);
        const int conteudo = conteudoDiferente(editado, voltou),
                  bytesFabrica = bytesDiferentes(editado, fabrica);
        if (juce::SystemStats::getEnvironmentVariable("LIVE_VERBOSE", {}).isNotEmpty())
            std::printf("%-9s edicao %.1f dB, sobra %.1f dB; conteudo difere em %d bytes\n", id, mudou,
                        sobrou, conteudo);
        CHECK(bytesFabrica > 0);
        CHECK(conteudo <= 12);
        // O ZEN-1 gera musica sozinho e o Skiff varia de nota para nota: neles vale so o conteudo gravado.
        if (juce::String(id) != "zen1" && juce::String(id) != "skiff") {
            CHECK(mudou > 1.5);
            CHECK(sobrou < mudou / 3);
        }
    }
    dir.deleteRecursively();
}

TEST_CASE("Modo Live: gravar a cena nao muda o que soa", "[live][firmware][audio-thread]") {
    auto dir = juce::File::createTempFile("live");
    REQUIRE(dir.createDirectory());
    for (const auto &[id, col] : kFirmwares) {
        if (!FirmwareRegistry::instance().ids().contains(id))
            continue;
        INFO("firmware " << id);
        auto som = [&, &col = col, &id = id](bool gravar) {
            auto f = dir.getChildFile("s.bin");
            f.deleteFile();
            Placa p(id, f);
            p.toca(.3);
            editaSom(p, col);
            p.board.setKey(17, .8f);
            auto antes = p.toca(.4);
            if (gravar)
                (void)grava(p);
            auto depois = p.toca(.6);
            antes.insert(antes.end(), depois.begin(), depois.end());
            return antes;
        };
        const auto sem1 = som(false), sem2 = som(false), com = som(true);
        if (juce::SystemStats::getEnvironmentVariable("LIVE_VERBOSE", {}).isNotEmpty())
            std::printf("%-9s repetivel %d, igual com gravacao %d\n", id, int(sem1 == sem2),
                        int(sem2 == com));
        CHECK(sem1 == sem2); // Religar e ligar pela primeira vez sao a mesma coisa (FirmwareStatics.h).
        CHECK(sem2 == com);
    }
    dir.deleteRecursively();
}

#if JUCE_LINUX
#include <link.h>
// Sonda: despeja a memória estática do processo com o firmware recém-ligado e depois religado, para
// descobrir o que ele não zera (LIVE_DUMP=pasta LIVE_FW=id test_firmware "[.live-restos]"; comparar com nm).
TEST_CASE("Sonda: o que o firmware nao zera ao religar", "[.live-restos]") {
    const auto id = juce::SystemStats::getEnvironmentVariable("LIVE_FW", "x0x");
    const juce::File pasta(juce::SystemStats::getEnvironmentVariable("LIVE_DUMP", "/tmp"));
    auto despeja = [&](const char *nome) {
        struct Alvo {
            juce::File f;
        } alvo{pasta.getChildFile(nome)};
        dl_iterate_phdr(
            [](dl_phdr_info *info, size_t, void *ctx) {
                for (int i = 0; i < info->dlpi_phnum; ++i) {
                    const auto &h = info->dlpi_phdr[i];
                    if (h.p_type != PT_LOAD || !(h.p_flags & PF_W))
                        continue;
                    juce::FileOutputStream o(static_cast<Alvo *>(ctx)->f);
                    o.setPosition(0);
                    o.truncate();
                    o.writeInt64(int64_t(h.p_vaddr));
                    o.write(reinterpret_cast<const void *>(info->dlpi_addr + h.p_vaddr), h.p_memsz);
                }
                return 1; // só o executável
            },
            &alvo);
    };
    auto dir = juce::File::createTempFile("live");
    REQUIRE(dir.createDirectory());
    {
        Placa p(id, dir.getChildFile("a.bin"));
        despeja("novo.bin");
        p.toca(.2);
        for (int k = 0; k < 8; ++k)
            p.gira(k, k % 2 ? 9.f : -9.f);
        for (int b = 0; b < 18; ++b)
            p.aperta(b);
        p.board.setKey(20, 1.f);
        p.board.setPad(3, 1.f);
        p.board.setWheel(Wheel::Mod, 1.f);
        p.toca(.3);
    }
    {
        Placa p(id, dir.getChildFile("b.bin"));
        despeja("religado.bin");
    }
    dir.deleteRecursively();
}
#endif
