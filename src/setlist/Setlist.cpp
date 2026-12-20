#include "setlist/Setlist.h"

#include <cmath>

namespace cartucho {
namespace {

juce::Result fail(const juce::String &message) { return juce::Result::fail(message); }

bool asInt(const juce::var &value, int &out) {
    if (value.isInt() || value.isInt64()) {
        out = static_cast<int>(static_cast<juce::int64>(value));
        return true;
    }
    if (value.isDouble()) {
        const double d = value;
        if (d == std::floor(d) && d > -1e9 && d < 1e9) {
            out = static_cast<int>(d);
            return true;
        }
    }
    return false;
}

juce::Result parseTrack(const juce::var &item, const juce::String &where, SongTrack &track) {
    if (!item.isObject())
        return fail(where + " deve ser um objeto.");

    if (!asInt(item["slot"], track.slot) || track.slot < 1 || track.slot > 8)
        return fail(where + juce::String::fromUTF8(".slot deve ser um número de 1 a 8."));

    track.type = item["type"].toString();
    if (track.type != "firmware")
        return fail(where + ".type deve ser firmware; valor recebido: \"" + track.type + "\".");

    const juce::var volume = item["volume"];
    track.volume = 1.0f;
    if (!volume.isVoid()) {
        const double v = volume;
        if (!volume.isDouble() && !volume.isInt() && !volume.isInt64())
            return fail(where + juce::String::fromUTF8(".volume deve ser um número de 0 a 1."));
        if (v < 0.0 || v > 1.0)
            return fail(where + ".volume deve estar entre 0 e 1.");
        track.volume = static_cast<float>(v);
    }

    track.firmware = item["firmware"].toString();
    if (track.firmware.isEmpty())
        return fail(where + juce::String::fromUTF8(".firmware é obrigatório para tipo firmware."));
    return juce::Result::ok();
}

juce::Result parseSong(const juce::var &item, int index, Song &song) {
    const juce::String where = "songs[" + juce::String(index) + "]";
    if (!item.isObject())
        return fail(where + " deve ser um objeto.");

    song = Song{};
    song.name = item["name"].toString();
    if (song.name.isEmpty())
        return fail(where + juce::String::fromUTF8(".name é obrigatório."));

    song.key = item["key"].toString();
    if (SetlistLoader::pitchClass(song.key) < 0)
        return fail(
            where +
            juce::String::fromUTF8(".key deve ser uma tônica como C, Db, G ou B; valor recebido: \"") +
            song.key + "\".");

    song.mode = item["mode"].isVoid() ? juce::String("major") : item["mode"].toString();
    if (song.mode != "major" && song.mode != "minor")
        return fail(where + ".mode deve ser major ou minor.");

    if (item["bpm"].isVoid())
        song.bpm = 120.0;
    else {
        const juce::var bpm = item["bpm"];
        if (!bpm.isDouble() && !bpm.isInt() && !bpm.isInt64())
            return fail(where + juce::String::fromUTF8(".bpm deve ser um número."));
        const double value = bpm;
        if (value < 20.0 || value > 300.0)
            return fail(where + ".bpm deve estar entre 20 e 300.");
        song.bpm = value;
    }

    song.routing = item["routing"].toString();

    const juce::var tracks = item["tracks"];
    if (!tracks.isArray())
        return fail(where + ".tracks deve ser uma lista.");
    std::vector<int> slots;
    for (int i = 0; i < tracks.size(); ++i) {
        // Compatibilidade: somente firmware continua disponível; fontes de som legadas ficam vazias.
        if (tracks[i].isObject()) {
            const auto legacyType = tracks[i]["type"].toString();
            if (legacyType == "sf2" || legacyType == "pads" || legacyType == "drums")
                continue;
        }
        SongTrack track;
        const juce::String trackWhere = where + ".tracks[" + juce::String(i) + "]";
        if (auto r = parseTrack(tracks[i], trackWhere, track); r.failed())
            return r;
        for (int used : slots) {
            if (used == track.slot)
                return fail(trackWhere + ".slot " + juce::String(track.slot) +
                            juce::String::fromUTF8(" já está em uso nesta música."));
        }
        slots.push_back(track.slot);
        song.tracks.push_back(track);
    }
    return juce::Result::ok();
}

} // namespace

int SetlistLoader::pitchClass(const juce::String &key) {
    static const char *const names[] = {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"};
    static const char *const sharps[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    for (int i = 0; i < 12; ++i) {
        if (key == names[i] || key == sharps[i])
            return i;
    }
    return -1;
}

juce::Result SetlistLoader::parse(const juce::String &json, Setlist &out) {
    juce::var root;
    if (auto r = juce::JSON::parse(json, root); r.failed())
        return fail(juce::String::fromUTF8("JSON inválido: ") + r.getErrorMessage());
    if (!root.isObject())
        return fail("A raiz do arquivo deve ser um objeto JSON.");
    if (root["schema"].toString() != kSchema)
        return fail("schema deve ser \"cartucho.setlist/1\".");

    const juce::var songs = root["songs"];
    if (!songs.isArray() || songs.size() == 0)
        return fail(juce::String::fromUTF8("songs deve ser uma lista com pelo menos uma música."));

    Setlist result;
    result.name = root["name"].toString();
    for (int i = 0; i < songs.size(); ++i) {
        Song song;
        if (auto r = parseSong(songs[i], i, song); r.failed())
            return r;
        result.songs.push_back(song);
    }
    out = result;
    return juce::Result::ok();
}

juce::Result SetlistLoader::loadFile(const juce::File &file, Setlist &out) {
    if (!file.existsAsFile())
        return fail(juce::String::fromUTF8("arquivo de setlist não encontrado: ") + file.getFullPathName());
    return parse(file.loadFileAsString(), out);
}

juce::String SetlistLoader::serialize(const Setlist &setlist) {
    auto *root = new juce::DynamicObject();
    root->setProperty("schema", kSchema);
    root->setProperty("name", setlist.name);

    juce::Array<juce::var> songs;
    for (const auto &song : setlist.songs) {
        auto *s = new juce::DynamicObject();
        s->setProperty("name", song.name);
        s->setProperty("key", song.key);
        s->setProperty("mode", song.mode);
        s->setProperty("bpm", song.bpm);

        juce::Array<juce::var> tracks;
        for (const auto &track : song.tracks) {
            if (track.type != "firmware")
                continue;
            auto *t = new juce::DynamicObject();
            t->setProperty("slot", track.slot);
            t->setProperty("type", track.type);
            t->setProperty("volume", track.volume);
            t->setProperty("firmware", track.firmware);
            tracks.add(juce::var(t));
        }
        s->setProperty("tracks", tracks);
        if (song.routing.isNotEmpty())
            s->setProperty("routing", song.routing);
        songs.add(juce::var(s));
    }
    root->setProperty("songs", songs);
    return juce::JSON::toString(juce::var(root));
}

juce::Result SetlistLoader::saveFile(const juce::File &file, const Setlist &setlist) {
    file.getParentDirectory().createDirectory();
    if (!file.replaceWithText(serialize(setlist)))
        return fail(juce::String::fromUTF8("não foi possível gravar ") + file.getFullPathName());
    return juce::Result::ok();
}

} // namespace cartucho
