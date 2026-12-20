#include "setlist/SceneLoader.h"

#include <algorithm>

namespace cartucho {
namespace {

// Quantas instâncias de um firmware podem estar vivas. Os ports usam estado global do projeto original,
// por isso o padrão é uma; o Erik37 é ligado em duas cópias.
int firmwareInstanceLimit(const juce::String &id) { return id == "erik37" ? 2 : 1; }

} // namespace

SceneLoader::SceneLoader(Mixer &mixer, Router &router, SceneLibrary library, FirmwareTrackFactory firmware,
                         double sampleRate, int maxBlock)
    : mixer_(mixer), router_(router), library_(std::move(library)), firmware_(std::move(firmware)),
      sampleRate_(sampleRate > 0.0 ? sampleRate : 48000.0), maxBlock_(std::max(1, maxBlock)) {}

SceneLoader::~SceneLoader() {
    // Quem destrói a cena já parou o áudio: os slots deixam de apontar para as pistas antes de sumirem.
    for (int slot = 0; slot < Mixer::kTrackCount; ++slot)
        mixer_.setTrack(slot, nullptr);
}

void SceneLoader::setDevices(const std::map<juce::String, uint16_t> &devices) {
    std::lock_guard<std::mutex> lock(mutex_);
    devices_ = devices;
}

// Identidade de uma pista: se a assinatura não muda, a pista atual segue e não é recriada.
juce::String SceneLoader::signatureOf(const SongTrack &track) { return "firmware|" + track.firmware; }

SceneLoader::Snapshot SceneLoader::snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    Snapshot snap;
    snap.signatures = signatures_;
    snap.types = types_;
    for (size_t slot = 0; slot < tracks_.size(); ++slot) {
        if (types_[slot] == "firmware") {
            const auto id = signatures_[slot].fromFirstOccurrenceOf("firmware|", false, false);
            ++snap.liveFirmwareInstances[id];
        }
        if (retiring_[slot] != nullptr && retiringFirmwareIds_[slot].isNotEmpty())
            ++snap.liveFirmwareInstances[retiringFirmwareIds_[slot]];
    }
    return snap;
}

std::unique_ptr<SceneLoader::Prepared> SceneLoader::prepare(const Song &song, juce::String &error) const {
    error.clear();
    const Snapshot current = snapshot();
    auto prepared = std::make_unique<Prepared>();
    prepared->song = song;

    std::map<juce::String, int> pendingFirmwareCreates;
    std::map<juce::String, int> requestedFirmwareInstances;
    for (const auto &spec : song.tracks)
        if (spec.type == "firmware")
            ++requestedFirmwareInstances[spec.firmware];
    for (const auto &[id, count] : requestedFirmwareInstances) {
        const int limit = firmwareInstanceLimit(id);
        if (count > limit) {
            error = juce::String::fromUTF8("esta música pede ") + juce::String(count) +
                    juce::String::fromUTF8(" instâncias do firmware ") + id +
                    juce::String::fromUTF8(", que suporta até ") + juce::String(limit);
            return nullptr;
        }
    }

    for (const auto &spec : song.tracks) {
        if (spec.type != "firmware")
            continue;
        const int index = spec.slot - 1;
        prepared->specs[static_cast<size_t>(index)] = spec;

        // Pista mantida: mesma assinatura no mesmo slot. Não cria nada.
        if (current.signatures[static_cast<size_t>(index)] == signatureOf(spec) &&
            current.types[static_cast<size_t>(index)] == spec.type)
            continue;

        if (spec.type == "firmware") {
            const int limit = firmwareInstanceLimit(spec.firmware);
            const auto existing = current.liveFirmwareInstances.find(spec.firmware);
            const int alive = (existing == current.liveFirmwareInstances.end() ? 0 : existing->second) +
                              pendingFirmwareCreates[spec.firmware];
            if (alive >= limit) {
                error =
                    "o firmware " + spec.firmware + juce::String::fromUTF8(" suporta até ") +
                    juce::String(limit) +
                    juce::String::fromUTF8(" instância(s) e há uma ativa ou ainda saindo no fade: mantenha-o "
                                           "na mesma pista ou tente de novo depois do fade");
                return nullptr;
            }
            ++pendingFirmwareCreates[spec.firmware];
        }

        juce::String trackError;
        if (!firmware_) {
            error = juce::String::fromUTF8("nenhuma fábrica de firmware foi fornecida");
            return nullptr;
        }
        auto track = firmware_(spec, trackError);
        if (track == nullptr) {
            error = "firmware \"" + spec.firmware + "\": " + trackError;
            return nullptr;
        }
        track->prepare(sampleRate_, maxBlock_);
        prepared->tracks[static_cast<size_t>(index)] = std::move(track);
    }

    if (!song.routing.isEmpty()) {
        juce::String routingError;
        auto file = library_.userRouting.getChildFile(song.routing);
        if (!file.existsAsFile())
            file = library_.routing.getChildFile(song.routing);
        if (auto r = RoutingLoader::loadFile(file, prepared->routing); r.failed()) {
            error = "roteamento \"" + song.routing + "\": " + r.getErrorMessage();
            return nullptr;
        }
    }
    return prepared;
}

bool SceneLoader::commit(std::unique_ptr<Prepared> prepared, juce::String &error) {
    error.clear();
    if (prepared == nullptr) {
        error = juce::String::fromUTF8("não há música preparada");
        return false;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    collectRetiredLocked();

    // Primeiro confere tudo; só depois mexe no áudio. Assim uma falha não deixa a cena pela metade.
    std::array<bool, Mixer::kTrackCount> swaps{};
    for (int slot = 0; slot < Mixer::kTrackCount; ++slot) {
        const auto &spec = prepared->specs[static_cast<size_t>(slot)];
        const auto s = static_cast<size_t>(slot);
        if (!spec) {
            swaps[s] = tracks_[s] != nullptr; // slot vazio na música nova: a pista atual sai com fade
            continue;
        }
        if (tracks_[s] != nullptr && signatures_[s] == signatureOf(*spec) && types_[s] == spec->type)
            continue; // mantida
        if (prepared->tracks[s] == nullptr) {
            error = juce::String::fromUTF8("preparação desatualizada no slot ") + juce::String(slot + 1) +
                    ": prepare de novo";
            return false;
        }
        swaps[s] = true;
    }
    for (int slot = 0; slot < Mixer::kTrackCount; ++slot) {
        if (swaps[static_cast<size_t>(slot)] && mixer_.swapBusy(slot)) {
            error = "troca anterior do slot " + juce::String(slot + 1) +
                    juce::String::fromUTF8(" ainda está em andamento: tente de novo depois do fade");
            return false;
        }
    }

    for (int slot = 0; slot < Mixer::kTrackCount; ++slot) {
        const auto s = static_cast<size_t>(slot);
        const auto &spec = prepared->specs[s];
        if (!spec) {
            mixer_.setVolume(slot, 1.0f);
            if (swaps[s]) {
                retiringFirmwareIds_[s] =
                    types_[s] == "firmware" ? signatures_[s].fromFirstOccurrenceOf("firmware|", false, false)
                                            : juce::String{};
                mixer_.beginTrackSwap(slot, nullptr, prepared->fadeSeconds);
                retiring_[s] = std::move(tracks_[s]);
                signatures_[s].clear();
                types_[s].clear();
            }
            continue;
        }

        mixer_.setVolume(slot, spec->volume);
        if (!swaps[s])
            continue; // mantida: segue como está

        const auto retiringFirmwareId = types_[s] == "firmware"
                                            ? signatures_[s].fromFirstOccurrenceOf("firmware|", false, false)
                                            : juce::String{};
        auto next = std::move(prepared->tracks[s]);
        signatures_[s] = signatureOf(*spec);
        types_[s] = spec->type;
        mixer_.beginTrackSwap(slot, next.get(), prepared->fadeSeconds);
        retiringFirmwareIds_[s] = retiringFirmwareId;
        retiring_[s] = std::move(tracks_[s]); // a antiga segue viva até o fade acabar
        tracks_[s] = std::move(next);
    }

    state_.name = prepared->song.name;
    state_.key = prepared->song.key;
    state_.minor = prepared->song.mode == "minor";
    state_.bpm = prepared->song.bpm;
    state_.tonic = std::max(0, SetlistLoader::pitchClass(prepared->song.key));
    hasScene_ = true;

    router_.publish(prepared->routing.zones, devices_);
    return true;
}

void SceneLoader::collectRetired() {
    std::lock_guard<std::mutex> lock(mutex_);
    collectRetiredLocked();
}

// Thread de controle: só destrói pista que o Mixer já devolveu como retirada, ou seja, que o áudio soltou.
void SceneLoader::collectRetiredLocked() {
    router_.collectRetired();
    for (int slot = 0; slot < Mixer::kTrackCount; ++slot) {
        const auto s = static_cast<size_t>(slot);
        Track *retired = mixer_.takeRetired(slot);
        if (retired == nullptr)
            continue;
        if (retiring_[s] != nullptr && retiring_[s].get() == retired) {
            retiring_[s].reset();
            retiringFirmwareIds_[s].clear();
        } else
            delete retired;
    }
}

SceneLoader::State SceneLoader::state() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_;
}

bool SceneLoader::hasScene() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return hasScene_;
}

void SceneLoader::prepareAudio(double sampleRate, int maxBlock) {
    std::lock_guard<std::mutex> lock(mutex_);
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    maxBlock_ = std::max(1, maxBlock);
    mixer_.prepare(sampleRate_, maxBlock_);
    for (auto &track : tracks_)
        if (track)
            track->prepare(sampleRate_, maxBlock_);
    for (auto &track : retiring_)
        if (track)
            track->prepare(sampleRate_, maxBlock_);
}

bool SceneLoader::firmwareOn(int slot, const juce::String &id) const {
    if (slot < 1 || slot > Mixer::kTrackCount)
        return false;
    std::lock_guard<std::mutex> lock(mutex_);
    const auto s = static_cast<size_t>(slot - 1);
    return (types_[s] == "firmware" &&
            signatures_[s].fromFirstOccurrenceOf("firmware|", false, false) == id) ||
           (retiring_[s] != nullptr && retiringFirmwareIds_[s] == id);
}

bool SceneLoader::roomFor(int slot, const juce::String &id) const {
    int others = 0;
    for (int other = 1; other <= Mixer::kTrackCount; ++other)
        others += other != slot && firmwareOn(other, id) ? 1 : 0;
    return others < firmwareInstanceLimit(id);
}

void SceneLoader::prepareTrack(Track &track) const {
    double sampleRate;
    int maxBlock;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        sampleRate = sampleRate_;
        maxBlock = maxBlock_;
    }
    track.prepare(sampleRate, maxBlock);
}

bool SceneLoader::changeTrack(int slot, const juce::String &firmware, const juce::String &scene,
                              std::unique_ptr<Track> next, bool letRing, float fadeSeconds) {
    if (slot < 1 || slot > Mixer::kTrackCount)
        return false;
    std::lock_guard<std::mutex> lock(mutex_);
    collectRetiredLocked();
    if (!mixer_.beginTrackChange(slot - 1, next.get(), letRing, fadeSeconds))
        return false;
    const auto s = static_cast<size_t>(slot - 1);
    retiringFirmwareIds_[s] = signatures_[s].fromFirstOccurrenceOf("firmware|", false, false);
    retiring_[s] = std::move(tracks_[s]);
    tracks_[s] = std::move(next);
    types_[s] = tracks_[s] != nullptr ? "firmware" : "";
    signatures_[s] = tracks_[s] == nullptr ? juce::String{}
                     : scene.isEmpty()     ? "firmware|" + firmware
                                           : "cena|" + scene + "|firmware|" + firmware;
    return true;
}

Track *SceneLoader::track(int slot) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (slot < 1 || slot > Mixer::kTrackCount)
        return nullptr;
    return tracks_[static_cast<size_t>(slot - 1)].get();
}

} // namespace cartucho
