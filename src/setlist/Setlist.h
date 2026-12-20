#pragma once
#include <vector>

#include <juce_core/juce_core.h>

namespace cartucho {

// Uma pista de firmware de uma música (cartucho.setlist/1). Tipos legados são ignorados na leitura.
struct SongTrack {
    int slot = 1;          // 1..8
    juce::String type;     // "firmware"
    float volume = 1.0f;   // 0..1
    juce::String firmware; // firmware: id do firmware
};

struct Song {
    juce::String name;
    juce::String key = "C";      // tônica: C, Db, D, Eb, E, F, Gb, G, Ab, A, Bb ou B (aceita sustenidos)
    juce::String mode = "major"; // "major" ou "minor"
    double bpm = 120.0;          // 20..300
    std::vector<SongTrack> tracks;
    juce::String routing; // arquivo cartucho.routing/1 dentro da pasta de roteamentos; vazio = sem roteamento
};

struct Setlist {
    juce::String name;
    std::vector<Song> songs;
};

// Lê, valida e grava cartucho.setlist/1. Em erro, `out` fica intacto e a mensagem em português
// aponta o campo (ex.: "songs[1].tracks[0].slot").
class SetlistLoader {
  public:
    static constexpr const char *kSchema = "cartucho.setlist/1";

    static juce::Result parse(const juce::String &json, Setlist &out);
    static juce::Result loadFile(const juce::File &file, Setlist &out);
    static juce::String serialize(const Setlist &setlist);
    static juce::Result saveFile(const juce::File &file, const Setlist &setlist);

    // 0 = C ... 11 = B; -1 se a tônica não existe. Aceita os nomes bemol e sustenido.
    static int pitchClass(const juce::String &key);
};

} // namespace cartucho
