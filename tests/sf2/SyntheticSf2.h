#pragma once
// Monta um arquivo SF2 pequeno na memória, para testes sem biblioteca real.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace {
using Bytes = std::vector<uint8_t>;
using ModRecord = std::tuple<uint16_t, uint16_t, int16_t, uint16_t, uint16_t>;
void put16(Bytes &b, uint16_t v) {
    b.push_back(v & 255);
    b.push_back(v >> 8);
}
void put32(Bytes &b, uint32_t v) {
    for (int i = 0; i < 4; ++i)
        b.push_back((v >> (8 * i)) & 255);
}
void tag(Bytes &b, const char *s) { b.insert(b.end(), s, s + 4); }
void chunk(Bytes &b, const char *id, const Bytes &body) {
    tag(b, id);
    put32(b, static_cast<uint32_t>(body.size()));
    b.insert(b.end(), body.begin(), body.end());
    if (body.size() & 1)
        b.push_back(0);
}
Bytes namedRecord(const char *name, size_t width) {
    Bytes b(width, 0);
    for (size_t i = 0; i < width && name[i]; ++i)
        b[i] = static_cast<uint8_t>(name[i]);
    return b;
}
Bytes list(const char *type, const Bytes &contents) {
    Bytes b;
    tag(b, type);
    b.insert(b.end(), contents.begin(), contents.end());
    return b;
}
Bytes synth(std::initializer_list<std::pair<uint16_t, int16_t>> generators = {},
            std::initializer_list<ModRecord> instrumentMods = {}, Bytes sampleData = {}, int presetCount = 1,
            int presetBank = 0, bool stereo = false, int gmProgramZeroIndex = -1) {
    if (sampleData.empty())
        sampleData = Bytes{0, 0, 0xff, 0x1f, 0, 0xe0, 0, 0};
    const auto sampleFrames = static_cast<uint32_t>(sampleData.size() / 2);
    if (stereo) {
        Bytes right = sampleData;
        for (size_t i = 0; i + 1 < right.size(); i += 2) {
            const auto inverted = static_cast<int16_t>(-static_cast<int16_t>(right[i] | (right[i + 1] << 8)));
            right[i] = static_cast<uint8_t>(inverted);
            right[i + 1] = static_cast<uint8_t>(static_cast<uint16_t>(inverted) >> 8);
        }
        sampleData.insert(sampleData.end(), right.begin(), right.end());
    }
    const auto totalSampleFrames = sampleFrames * (stereo ? 2u : 1u);
    Bytes info;
    chunk(info, "ifil", Bytes{2, 0, 1, 0});
    chunk(info, "INAM", Bytes{'T', 'e', 's', 't', 'e', 0});
    Bytes sdta;
    chunk(sdta, "smpl", sampleData);
    chunk(sdta, "sm24", Bytes(totalSampleFrames, 0));
    Bytes pdta;
    Bytes phdr;
    for (int preset = 0; preset < presetCount; ++preset) {
        const auto name = presetCount == 1 ? std::string("Piano") : "Piano" + std::to_string(preset);
        const auto record = namedRecord(name.c_str(), 20);
        phdr.insert(phdr.end(), record.begin(), record.end());
        put16(phdr, preset == gmProgramZeroIndex ? 0 : static_cast<uint16_t>(preset));
        put16(phdr, preset == gmProgramZeroIndex ? 0 : static_cast<uint16_t>(presetBank));
        put16(phdr, static_cast<uint16_t>(preset));
        put32(phdr, 0);
        put32(phdr, 0);
        put32(phdr, 0);
    }
    auto eop = namedRecord("EOP", 20);
    put16(eop, 0);
    put16(eop, 0);
    put16(eop, static_cast<uint16_t>(presetCount));
    put32(eop, 0);
    put32(eop, 0);
    put32(eop, 0);
    phdr.insert(phdr.end(), eop.begin(), eop.end());
    chunk(pdta, "phdr", phdr);
    Bytes pbag;
    for (int preset = 0; preset < presetCount; ++preset) {
        put16(pbag, static_cast<uint16_t>(preset));
        put16(pbag, 0);
    }
    put16(pbag, static_cast<uint16_t>(presetCount));
    put16(pbag, 0);
    chunk(pdta, "pbag", pbag);
    Bytes pmod(10, 0);
    chunk(pdta, "pmod", pmod);
    Bytes pgen;
    for (int preset = 0; preset < presetCount; ++preset) {
        put16(pgen, 41);
        put16(pgen, 0);
    }
    put16(pgen, 0);
    put16(pgen, 0);
    chunk(pdta, "pgen", pgen);
    Bytes inst = namedRecord("Piano", 20);
    put16(inst, 0);
    auto endInst = namedRecord("EOI", 20);
    put16(endInst, 1);
    inst.insert(inst.end(), endInst.begin(), endInst.end());
    chunk(pdta, "inst", inst);
    Bytes ibag;
    put16(ibag, 0);
    put16(ibag, 0);
    put16(ibag, static_cast<uint16_t>(2 + generators.size()));
    put16(ibag, static_cast<uint16_t>(instrumentMods.size()));
    chunk(pdta, "ibag", ibag);
    Bytes imod;
    for (const auto &[source, destination, amount, amountSource, transform] : instrumentMods) {
        put16(imod, source);
        put16(imod, destination);
        put16(imod, static_cast<uint16_t>(amount));
        put16(imod, amountSource);
        put16(imod, transform);
    }
    imod.resize(imod.size() + 10, 0);
    chunk(pdta, "imod", imod);
    Bytes igen;
    for (const auto &[op, amount] : generators) {
        put16(igen, op);
        put16(igen, static_cast<uint16_t>(amount));
    }
    put16(igen, 53);
    put16(igen, 0);
    put16(igen, 54);
    put16(igen, 1);
    put16(igen, 0);
    put16(igen, 0);
    chunk(pdta, "igen", igen);
    Bytes shdr;
    auto addSampleHeader = [&](const char *name, uint32_t start, uint32_t link, uint16_t type) {
        const auto headerName = namedRecord(name, 20);
        shdr.insert(shdr.end(), headerName.begin(), headerName.end());
        put32(shdr, start);
        put32(shdr, start + sampleFrames);
        put32(shdr, start);
        put32(shdr, start + sampleFrames);
        put32(shdr, 44100);
        shdr.push_back(60);
        shdr.push_back(0);
        put16(shdr, static_cast<uint16_t>(link));
        put16(shdr, type);
    };
    addSampleHeader("sample-L", 0, stereo ? 1 : 0, stereo ? 4 : 1);
    if (stereo)
        addSampleHeader("sample-R", sampleFrames, 0, 2);
    auto eos = namedRecord("EOS", 20);
    for (int i = 0; i < 4; ++i)
        put32(eos, 0);
    put32(eos, 44100);
    eos.push_back(0);
    eos.push_back(0);
    put16(eos, 0);
    put16(eos, 1);
    shdr.insert(shdr.end(), eos.begin(), eos.end());
    chunk(pdta, "shdr", shdr);
    Bytes body;
    auto i = list("INFO", info), s = list("sdta", sdta), p = list("pdta", pdta);
    chunk(body, "LIST", i);
    chunk(body, "LIST", s);
    chunk(body, "LIST", p);
    Bytes riff;
    tag(riff, "RIFF");
    put32(riff, static_cast<uint32_t>(body.size() + 4));
    tag(riff, "sfbk");
    riff.insert(riff.end(), body.begin(), body.end());
    return riff;
}
Bytes loopedSine(int frames = 44100, double frequency = 440.0) {
    Bytes samples;
    samples.reserve(static_cast<size_t>(frames) * 2);
    for (int i = 0; i < frames; ++i) {
        const auto sample =
            static_cast<int16_t>(std::sin(2.0 * 3.141592653589793 * frequency * i / 44100.0) * 24575.0);
        put16(samples, static_cast<uint16_t>(sample));
    }
    return samples;
}
} // namespace
