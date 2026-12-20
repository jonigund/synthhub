// Regras de combinação de zonas e moduladores do SF2 2.04 (seções 9.4 e 9.5), com bancos sintéticos.
// Regressão de 2026-12-03: global e local eram somadas, valores do preset viravam absolutos (filtro a 18 Hz,
// ataques de segundos), overridingRootKey somava à nota original, a correção de afinação era lida em semitons
// e moduladores do preset substituíam (em vez de somar) os do instrumento.
#include "../../src/sf2/Sf2Library.h"
#include "../../src/sf2/Sf2Synth.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace {
using Bytes = std::vector<uint8_t>;
using Gens = std::vector<std::pair<uint16_t, int16_t>>;
struct Mod {
    uint16_t source, destination;
    int16_t amount;
    uint16_t amountSource, transform;
};
using Mods = std::vector<Mod>;
struct ZoneSpec {
    Gens gens;
    Mods mods;
};

void put16(Bytes &b, uint16_t v) {
    b.push_back(static_cast<uint8_t>(v));
    b.push_back(static_cast<uint8_t>(v >> 8));
}
void put32(Bytes &b, uint32_t v) {
    put16(b, static_cast<uint16_t>(v));
    put16(b, static_cast<uint16_t>(v >> 16));
}
void name(Bytes &b, const char *text, size_t width) {
    for (size_t i = 0; i < width; ++i)
        b.push_back(i < std::char_traits<char>::length(text) ? static_cast<uint8_t>(text[i]) : 0);
}
void chunk(Bytes &b, const char *id, const Bytes &body) {
    b.insert(b.end(), id, id + 4);
    put32(b, static_cast<uint32_t>(body.size()));
    b.insert(b.end(), body.begin(), body.end());
    if (body.size() & 1)
        b.push_back(0);
}
Bytes list(const char *type, const Bytes &contents) {
    Bytes b(type, type + 4);
    b.insert(b.end(), contents.begin(), contents.end());
    return b;
}
void putGens(Bytes &out, const Gens &gens) {
    for (const auto &[op, amount] : gens) {
        put16(out, op);
        put16(out, static_cast<uint16_t>(amount));
    }
}
void putMods(Bytes &out, const Mods &mods) {
    for (const auto &m : mods) {
        put16(out, m.source);
        put16(out, m.destination);
        put16(out, static_cast<uint16_t>(m.amount));
        put16(out, m.amountSource);
        put16(out, m.transform);
    }
}

// Seno de 441 Hz em 44,1 kHz, em laço (100 amostras por ciclo, 10 ciclos).
Bytes sine() {
    Bytes data;
    for (int i = 0; i < 1000; ++i)
        put16(data, static_cast<uint16_t>(static_cast<int16_t>(
                        std::lround(std::sin(2.0 * 3.141592653589793 * i / 100.0) * 16000.0))));
    return data;
}

// Um preset (banco 0, programa 0) -> um instrumento -> uma amostra. Zonas globais só entram se não forem
// vazias.
Bytes bank(const ZoneSpec &presetGlobal, const ZoneSpec &presetLocal, const ZoneSpec &instGlobal,
           const ZoneSpec &instLocal, int8_t pitchCorrection = 0) {
    const auto samples = sine();
    const auto frames = static_cast<uint32_t>(samples.size() / 2);
    Bytes info, sdta, pdta;
    chunk(info, "ifil", Bytes{2, 0, 4, 0});
    chunk(info, "INAM", Bytes{'Z', 0});
    chunk(sdta, "smpl", samples);

    const bool hasPresetGlobal = !presetGlobal.gens.empty() || !presetGlobal.mods.empty();
    const bool hasInstGlobal = !instGlobal.gens.empty() || !instGlobal.mods.empty();
    Bytes phdr;
    name(phdr, "Teste", 20);
    put16(phdr, 0);
    put16(phdr, 0);
    put16(phdr, 0);
    put32(phdr, 0);
    put32(phdr, 0);
    put32(phdr, 0);
    name(phdr, "EOP", 20);
    put16(phdr, 0);
    put16(phdr, 0);
    put16(phdr, hasPresetGlobal ? 2 : 1);
    put32(phdr, 0);
    put32(phdr, 0);
    put32(phdr, 0);
    chunk(pdta, "phdr", phdr);

    Bytes pbag, pmod, pgen;
    uint16_t genIndex = 0, modIndex = 0;
    if (hasPresetGlobal) {
        put16(pbag, genIndex);
        put16(pbag, modIndex);
        putGens(pgen, presetGlobal.gens);
        putMods(pmod, presetGlobal.mods);
        genIndex = static_cast<uint16_t>(genIndex + presetGlobal.gens.size());
        modIndex = static_cast<uint16_t>(modIndex + presetGlobal.mods.size());
    }
    put16(pbag, genIndex);
    put16(pbag, modIndex);
    putGens(pgen, presetLocal.gens);
    putGens(pgen, {{41, 0}}); // instrumento: sempre o último gerador da zona
    putMods(pmod, presetLocal.mods);
    genIndex = static_cast<uint16_t>(genIndex + presetLocal.gens.size() + 1);
    modIndex = static_cast<uint16_t>(modIndex + presetLocal.mods.size());
    put16(pbag, genIndex);
    put16(pbag, modIndex);
    putGens(pgen, {{0, 0}});
    putMods(pmod, {{0, 0, 0, 0, 0}});
    chunk(pdta, "pbag", pbag);
    chunk(pdta, "pmod", pmod);
    chunk(pdta, "pgen", pgen);

    Bytes inst;
    name(inst, "Inst", 20);
    put16(inst, 0);
    name(inst, "EOI", 20);
    put16(inst, hasInstGlobal ? 2 : 1);
    chunk(pdta, "inst", inst);
    Bytes ibag, imod, igen;
    genIndex = modIndex = 0;
    if (hasInstGlobal) {
        put16(ibag, genIndex);
        put16(ibag, modIndex);
        putGens(igen, instGlobal.gens);
        putMods(imod, instGlobal.mods);
        genIndex = static_cast<uint16_t>(genIndex + instGlobal.gens.size());
        modIndex = static_cast<uint16_t>(modIndex + instGlobal.mods.size());
    }
    put16(ibag, genIndex);
    put16(ibag, modIndex);
    putGens(igen, instLocal.gens);
    const auto hasMode = [](const Gens &gens) {
        return std::any_of(gens.begin(), gens.end(), [](const auto &g) { return g.first == 54; });
    };
    const bool loopGiven = hasMode(instLocal.gens) || hasMode(instGlobal.gens);
    if (!loopGiven)
        putGens(igen, {{54, 1}}); // amostra curta em laço contínuo
    putGens(igen, {{53, 0}});     // amostra: sempre o último gerador da zona
    putMods(imod, instLocal.mods);
    genIndex = static_cast<uint16_t>(genIndex + instLocal.gens.size() + (loopGiven ? 1 : 2));
    modIndex = static_cast<uint16_t>(modIndex + instLocal.mods.size());
    put16(ibag, genIndex);
    put16(ibag, modIndex);
    putGens(igen, {{0, 0}});
    putMods(imod, {{0, 0, 0, 0, 0}});
    chunk(pdta, "ibag", ibag);
    chunk(pdta, "imod", imod);
    chunk(pdta, "igen", igen);

    Bytes shdr;
    name(shdr, "seno", 20);
    put32(shdr, 0);
    put32(shdr, frames);
    put32(shdr, 0);
    put32(shdr, frames);
    put32(shdr, 44100);
    shdr.push_back(69); // A4: com tom 441 Hz a nota 69 toca na altura original
    shdr.push_back(static_cast<uint8_t>(pitchCorrection));
    put16(shdr, 0);
    put16(shdr, 1);
    name(shdr, "EOS", 20);
    for (int i = 0; i < 5; ++i)
        put32(shdr, 0);
    shdr.push_back(0); // nota original
    shdr.push_back(0); // correção
    put16(shdr, 0);
    put16(shdr, 0);
    chunk(pdta, "shdr", shdr);

    Bytes body;
    chunk(body, "LIST", list("INFO", info));
    chunk(body, "LIST", list("sdta", sdta));
    chunk(body, "LIST", list("pdta", pdta));
    Bytes riff{'R', 'I', 'F', 'F'};
    put32(riff, static_cast<uint32_t>(body.size() + 4));
    riff.insert(riff.end(), {'s', 'f', 'b', 'k'});
    riff.insert(riff.end(), body.begin(), body.end());
    return riff;
}

struct Render {
    double rmsDb = -300.0;
    double hz = 0.0; // frequência estimada por cruzamentos de zero (canal esquerdo)
};

// Toca uma nota sem reverb/chorus (macros 4 e 5 em 0) e mede de 0,1 s a 0,5 s.
Render play(const Bytes &bytes, int key = 69, int velocity = 127) {
    const auto file = juce::File::createTempFile(".sf2");
    REQUIRE(file.replaceWithData(bytes.data(), bytes.size()));
    cartucho::sf2::Library library;
    juce::String error;
    const bool opened = cartucho::sf2::Library::open(file, library, error);
    INFO(error.toStdString());
    REQUIRE(opened);
    cartucho::sf2::Synth synth;
    synth.prepare(44100.0);
    REQUIRE(synth.loadPreset(std::move(library), 0, 0, error));
    synth.setMacro(4, 0.0f);
    synth.setMacro(5, 0.0f);
    synth.noteOn(0, key, velocity);
    std::array<float, 441> left{}, right{};
    double square = 0.0;
    int count = 0, crossings = 0;
    float previous = 0.0f;
    for (int block = 0; block < 50; ++block) {
        left.fill(0.0f);
        right.fill(0.0f);
        synth.render(left.data(), right.data(), static_cast<int>(left.size()));
        if (block < 10)
            continue;
        for (size_t i = 0; i < left.size(); ++i) {
            square +=
                (static_cast<double>(left[i]) * left[i] + static_cast<double>(right[i]) * right[i]) * 0.5;
            if ((previous < 0.0f) != (left[i] < 0.0f))
                ++crossings;
            previous = left[i];
            ++count;
        }
    }
    file.deleteFile();
    Render result;
    if (square > 0.0)
        result.rmsDb = 10.0 * std::log10(square / count);
    result.hz = crossings / 2.0 / (count / 44100.0);
    return result;
}
} // namespace

TEST_CASE("SF2: na mesma camada a zona local substitui a global", "[sf2][zonas]") {
    const double reference = play(bank({}, {}, {}, {{{48, 100}}})).rmsDb;
    REQUIRE(reference > -40.0); // há som: comparações abaixo não são silêncio contra silêncio
    // Instrumento: global 300 cB, local 100 cB -> vale 100 (antes: 400).
    CHECK(play(bank({}, {}, {{{48, 300}}}, {{{48, 100}}})).rmsDb == Catch::Approx(reference).margin(0.1));
    // Preset: global 300, local 100 -> vale 100, somado ao instrumento (0).
    CHECK(play(bank({{{48, 300}}}, {{{48, 100}}}, {}, {})).rmsDb == Catch::Approx(reference).margin(0.1));
    // Preset global sem local: vale a global.
    CHECK(play(bank({{{48, 100}}}, {}, {}, {})).rmsDb == Catch::Approx(reference).margin(0.1));
    // sampleModes 1 na global e na local continua sendo laço (antes virava 2 e a nota acabava).
    const auto looped = bank({}, {}, {{{54, 1}}}, {{{54, 1}}});
    CHECK(play(looped).rmsDb > reference - 1.0);
}

TEST_CASE("SF2: valores do preset são relativos ao instrumento", "[sf2][zonas]") {
    const double open = play(bank({}, {}, {}, {})).rmsDb;
    REQUIRE(open > -40.0);
    // +814 cents no corte do preset somam ao padrão do instrumento (13500 cents): filtro continua aberto.
    // Antes o 814 virava absoluto (~18 Hz) e a nota ficava ~50 dB mais baixa.
    CHECK(play(bank({}, {{{8, 814}}}, {}, {})).rmsDb == Catch::Approx(open).margin(0.5));
    // Ataque do preset +3102 timecents soma ao padrão -12000: ataque de ~6 ms, não de 6 s.
    CHECK(play(bank({}, {{{34, 3102}}}, {}, {})).rmsDb == Catch::Approx(open).margin(0.5));
}

TEST_CASE("SF2: nota raiz e correção de afinação", "[sf2][zonas]") {
    // Sem nada: nota 69 toca a amostra na altura original (441 Hz).
    CHECK(play(bank({}, {}, {}, {})).hz == Catch::Approx(441.0).margin(3.0));
    // overridingRootKey 81 substitui a nota original: tocar 81 dá 441 Hz (antes 69+81).
    CHECK(play(bank({}, {}, {}, {{{58, 81}}}), 81).hz == Catch::Approx(441.0).margin(3.0));
    // Correção de +50 cents na amostra: 441 Hz -> 441 * 2^(-50/1200) (a amostra está 50 cents acima do nome).
    // Em semitons (bug antigo) seriam 50 semitons de erro.
    const double corrected = play(bank({}, {}, {}, {}, 50)).hz;
    CHECK(std::abs(1200.0 * std::log2(corrected / 441.0)) == Catch::Approx(50.0).margin(5.0));
}

TEST_CASE("SF2: modulador do preset soma ao do instrumento", "[sf2][zonas][velocity]") {
    // Como na MuseScore/GeneralUser: o instrumento zera velocidade->atenuação e o preset põe 800.
    const Mod instrumentOff{0x0502, 48, 0, 0, 0};
    const Mod presetAmount{0x0502, 48, 800, 0, 0};
    const auto file = bank(ZoneSpec{{}, {presetAmount}}, {}, {}, ZoneSpec{{}, {instrumentOff}});
    const double loud = play(file, 69, 127).rmsDb;
    REQUIRE(loud > -40.0);
    const double soft = play(file, 69, 64).rmsDb;
    // Efetivo 0 + 800: curva côncava em vel 64 -> 800/960 de 40*log10(127/64) dB.
    const double expected = -800.0 / 960.0 * 40.0 * std::log10(127.0 / 64.0);
    CHECK(soft - loud == Catch::Approx(expected).margin(0.6));
}
