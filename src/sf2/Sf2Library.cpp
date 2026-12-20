#include "Sf2Library.h"
#include <array>
#include <cstring>
#include <limits>

namespace cartucho::sf2 {
namespace {
uint16_t u16(const uint8_t *p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint32_t u32(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}
bool tag(const uint8_t *p, const char *s) { return std::memcmp(p, s, 4) == 0; }
juce::String fixedText(const uint8_t *data, size_t length) {
    size_t end = 0;
    while (end < length && data[end] != 0)
        ++end;
    return juce::String::fromUTF8(reinterpret_cast<const char *>(data), static_cast<int>(end)).trim();
}
struct Chunk {
    const uint8_t *data;
    size_t size;
};

bool walkList(const uint8_t *data, size_t size, const char *wanted, Chunk &found, juce::String &error) {
    if (size < 4) {
        error = juce::String::fromUTF8("Lista RIFF truncada.");
        return false;
    }
    size_t at = 0;
    while (at < size) {
        if (size - at < 8) {
            error = juce::String::fromUTF8("Cabeçalho de bloco SF2 truncado.");
            return false;
        }
        const uint32_t length = u32(data + at + 4);
        const size_t body = at + 8;
        if (length > size - body) {
            error = juce::String::fromUTF8("Bloco SF2 excede os limites do arquivo.");
            return false;
        }
        const auto *chunk = data + body;
        if (tag(data + at, "LIST")) {
            if (length < 4) {
                error = juce::String::fromUTF8("Sublista SF2 sem identificador.");
                return false;
            }
            if (tag(chunk, wanted)) {
                found = {chunk, length};
                return true;
            }
        }
        const size_t padded = static_cast<size_t>(length) + (length & 1u);
        if (padded > size - body) {
            error = juce::String::fromUTF8("Alinhamento de bloco SF2 truncado.");
            return false;
        }
        at = body + padded;
    }
    error = juce::String::fromUTF8("Lista SF2 não encontrada: ") + wanted;
    return false;
}

bool findChunk(const Chunk &list, const char *wanted, Chunk &out, juce::String &error) {
    size_t at = 4;
    while (at < list.size) {
        if (list.size - at < 8) {
            error = juce::String::fromUTF8("pdta truncado.");
            return false;
        }
        const auto length = u32(list.data + at + 4);
        const size_t body = at + 8;
        if (length > list.size - body) {
            error = juce::String::fromUTF8("Tamanho inválido em pdta.");
            return false;
        }
        if (tag(list.data + at, wanted)) {
            out = {list.data + body, length};
            return true;
        }
        const size_t padded = static_cast<size_t>(length) + (length & 1u);
        if (padded > list.size - body) {
            error = juce::String::fromUTF8("Bloco pdta truncado.");
            return false;
        }
        at = body + padded;
    }
    error = juce::String::fromUTF8("Tabela SF2 ausente: ") + wanted;
    return false;
}
} // namespace

bool Library::parse(const void *raw, size_t size, Metadata &metadata, std::vector<Preset> &presets,
                    juce::String &error) {
    error.clear();
    metadata = {};
    presets.clear();
    if (!raw || size < 12 || size > static_cast<size_t>(std::numeric_limits<uint32_t>::max()) + 8u) {
        error = juce::String::fromUTF8("Arquivo SF2 vazio, grande demais ou inválido.");
        return false;
    }
    const auto *bytes = static_cast<const uint8_t *>(raw);
    if (!tag(bytes, "RIFF") || !tag(bytes + 8, "sfbk")) {
        error = juce::String::fromUTF8("O arquivo não é um banco SoundFont RIFF/sfbk.");
        return false;
    }
    const uint32_t riffLength = u32(bytes + 4);
    if (riffLength < 4 || static_cast<uint64_t>(riffLength) + 8u > size) {
        error = juce::String::fromUTF8("Arquivo SoundFont truncado: tamanho RIFF inconsistente.");
        return false;
    }
    const size_t riffSize = static_cast<size_t>(riffLength) + 8u;
    Chunk info{}, pdta{}, sdta{};
    if (!walkList(bytes + 12, riffSize - 12, "INFO", info, error) ||
        !walkList(bytes + 12, riffSize - 12, "pdta", pdta, error) ||
        !walkList(bytes + 12, riffSize - 12, "sdta", sdta, error))
        return false;

    // INFO values are length-delimited, not guaranteed to be NUL terminated.
    for (size_t at = 4; at + 8 <= info.size;) {
        const uint32_t length = u32(info.data + at + 4);
        const size_t body = at + 8;
        if (length > info.size - body) {
            error = juce::String::fromUTF8("Metadados INFO truncados.");
            return false;
        }
        const auto value = fixedText(info.data + body, length);
        if (tag(info.data + at, "INAM"))
            metadata.name = value;
        else if (tag(info.data + at, "IENG"))
            metadata.engineer = value;
        else if (tag(info.data + at, "IPRD"))
            metadata.product = value;
        else if (tag(info.data + at, "ICOP"))
            metadata.copyright = value;
        else if (tag(info.data + at, "ICMT"))
            metadata.comment = value;
        else if (tag(info.data + at, "ISFT"))
            metadata.software = value;
        const size_t padded = static_cast<size_t>(length) + (length & 1u);
        if (padded > info.size - body) {
            error = juce::String::fromUTF8("Bloco INFO desalinhado.");
            return false;
        }
        at = body + padded;
    }

    // SoundFont 2.01/2.04 tables, including terminal records.
    constexpr std::array<std::pair<const char *, size_t>, 8> tables{{{"phdr", 38},
                                                                     {"pbag", 4},
                                                                     {"pmod", 10},
                                                                     {"pgen", 4},
                                                                     {"inst", 22},
                                                                     {"ibag", 4},
                                                                     {"imod", 10},
                                                                     {"igen", 4}}};
    std::array<Chunk, 8> chunks{};
    for (size_t i = 0; i < tables.size(); ++i) {
        if (!findChunk(pdta, tables[i].first, chunks[i], error))
            return false;
        if (chunks[i].size == 0 || chunks[i].size % tables[i].second != 0) {
            error = juce::String::fromUTF8("Tabela SF2 inválida: ") + tables[i].first;
            return false;
        }
    }
    Chunk shdr{};
    if (!findChunk(pdta, "shdr", shdr, error))
        return false;
    if (shdr.size == 0 || shdr.size % 46 != 0) {
        error = juce::String::fromUTF8("Tabela shdr inválida.");
        return false;
    }
    Chunk smpl{};
    // sdta may hold smpl and optional sm24; ensure primary sample data exists.
    bool hasSamples = false;
    for (size_t at = 4; at + 8 <= sdta.size;) {
        const uint32_t n = u32(sdta.data + at + 4);
        const size_t body = at + 8;
        if (n > sdta.size - body) {
            error = juce::String::fromUTF8("Dados sdta truncados.");
            return false;
        }
        if (tag(sdta.data + at, "smpl")) {
            smpl = {sdta.data + body, n};
            hasSamples = true;
        }
        const size_t padded = static_cast<size_t>(n) + (n & 1u);
        if (padded > sdta.size - body) {
            error = juce::String::fromUTF8("Dados sdta desalinhados.");
            return false;
        }
        at = body + padded;
    }
    if (!hasSamples || (smpl.size % 2) != 0) {
        error = juce::String::fromUTF8("Amostras SF2 ausentes ou inválidas.");
        return false;
    }

    const size_t headerCount = chunks[0].size / 38;
    const size_t bagCount = chunks[1].size / 4;
    const size_t instrumentCount = chunks[4].size / 22;
    const size_t instrumentBagCount = chunks[5].size / 4;
    const size_t sampleCount = shdr.size / 46;
    if (headerCount < 1 || bagCount < 1 || instrumentCount < 1 || instrumentBagCount < 1 || sampleCount < 1) {
        error = juce::String::fromUTF8("Tabelas SF2 sem registros terminais.");
        return false;
    }
    const size_t samplePointCount = smpl.size / 2;
    for (size_t i = 0; i + 1 < sampleCount; ++i) {
        const auto *record = shdr.data + i * 46;
        const uint32_t start = u32(record + 20), end = u32(record + 24);
        const uint32_t loopStart = u32(record + 28), loopEnd = u32(record + 32);
        const uint32_t sampleRate = u32(record + 36);
        const uint16_t link = u16(record + 42), type = u16(record + 44);
        // Some real-world banks store an inclusive loop end one point past the
        // sample's exclusive end; playback clamps it to the mapped sample range.
        if (start > end || end > samplePointCount || loopStart < start || loopEnd < loopStart ||
            loopEnd > end + 1u || sampleRate == 0 || link >= sampleCount || ((type & 0x7fffu) < 1) ||
            ((type & 0x7fffu) > 8)) {
            error = juce::String::fromUTF8("Cabeçalho de amostra SF2 contém índices ou limites inválidos.");
            return false;
        }
    }
    auto validIndices = [](const Chunk &headers, size_t record, size_t indexOffset, size_t indexCount) {
        const size_t count = headers.size / record;
        uint16_t previous = 0;
        for (size_t i = 0; i < count; ++i) {
            const uint16_t index = u16(headers.data + i * record + indexOffset);
            if (index < previous || index >= indexCount)
                return false;
            previous = index;
        }
        return true;
    };
    if (!validIndices(chunks[0], 38, 24, bagCount) || !validIndices(chunks[4], 22, 20, instrumentBagCount)) {
        error = juce::String::fromUTF8("Índices de zonas SF2 fora de ordem ou fora dos limites.");
        return false;
    }
    auto validatePairIndices = [&](const Chunk &table, size_t recordSize, size_t firstOffset,
                                   size_t secondOffset, size_t firstLimit, size_t secondLimit) {
        const size_t count = table.size / recordSize;
        for (size_t i = 0; i < count; ++i) {
            const auto *r = table.data + i * recordSize;
            if (u16(r + firstOffset) > firstLimit || u16(r + secondOffset) > secondLimit)
                return false;
        }
        return true;
    };
    if (!validatePairIndices(chunks[1], 4, 0, 2, chunks[3].size / 4, chunks[2].size / 10) ||
        !validatePairIndices(chunks[5], 4, 0, 2, chunks[7].size / 4, chunks[6].size / 10)) {
        error = juce::String::fromUTF8("Índices de geradores/moduladores SF2 inválidos.");
        return false;
    }
    for (size_t i = 0; i < headerCount; ++i) {
        const auto *record = chunks[0].data + i * 38;
        if (i + 1 == headerCount)
            continue;
        Preset preset;
        preset.name = fixedText(record, 20);
        preset.program = u16(record + 20);
        preset.bank = u16(record + 22);
        if (preset.program > 127 || preset.bank > 16383) {
            error = juce::String::fromUTF8("Número de banco/programa SF2 inválido.");
            return false;
        }
        presets.push_back(std::move(preset));
    }
    if (presets.empty()) {
        error = juce::String::fromUTF8("O banco SF2 não contém presets.");
        return false;
    }
    if (metadata.name.isEmpty())
        metadata.name = presets.front().name;
    return true;
}

bool Library::open(const juce::File &file, Library &result, juce::String &error, int64_t maxBytes) {
    error.clear();
    const int64_t size = file.getSize();
    if (!file.existsAsFile() || size < 12) {
        error = juce::String::fromUTF8("O arquivo SoundFont não existe ou está vazio.");
        return false;
    }
    if (size > maxBytes) {
        error = juce::String::fromUTF8("A biblioteca excede o limite de tamanho permitido.");
        return false;
    }
    auto map = std::make_unique<juce::MemoryMappedFile>(file, juce::MemoryMappedFile::readOnly);
    if (map->getData() == nullptr || map->getSize() != static_cast<size_t>(size)) {
        error = juce::String::fromUTF8("Não foi possível mapear a biblioteca SoundFont.");
        return false;
    }
    Metadata metadata;
    std::vector<Preset> presets;
    if (!parse(map->getData(), map->getSize(), metadata, presets, error))
        return false;
    Library candidate;
    candidate.file_ = file;
    candidate.mapping_ = std::move(map);
    candidate.metadata_ = std::move(metadata);
    candidate.presets_ = std::move(presets);
    result = std::move(candidate);
    return true;
}

} // namespace cartucho::sf2
