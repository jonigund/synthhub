#include "routing/Router.h"

namespace cartucho {
namespace {

constexpr int kChannels = 16;
constexpr int kNotes = 128;

uint32_t kindBit(ControlKind kind) { return 1u << static_cast<int>(kind); }

bool isNoteKind(ControlKind kind) { return kind == ControlKind::Key || kind == ControlKind::Pad; }

} // namespace

Router::Router() : notes_(static_cast<size_t>(kMaxDevices * kChannels * kNotes)) { current_ = new Compiled; }

Router::~Router() {
    delete current_;
    delete pending_.exchange(nullptr);
    for (auto &slot : retired_)
        delete slot.exchange(nullptr);
}

void Router::publish(const std::vector<RoutingZone> &zones, const std::map<juce::String, uint16_t> &devices) {
    publishAll(zones, std::multimap<juce::String, uint16_t>(devices.begin(), devices.end()));
}

void Router::publishAll(const std::vector<RoutingZone> &zones,
                        const std::multimap<juce::String, uint16_t> &devices) {
    auto *next = new Compiled;
    for (const auto &zone : zones) {
        const auto [first, last] = devices.equal_range(zone.device);
        for (auto found = first; found != last; ++found) {
            if (found->second >= kMaxDevices)
                continue; // índice fora do roteável
            if (zone.channel < 0 || zone.channel > kChannels)
                continue;

            CompiledZone c;
            c.device = found->second;
            c.channel = zone.channel;
            c.noteLow = zone.noteLow;
            c.noteHigh = zone.noteHigh;
            c.transpose = zone.transpose;
            for (ControlKind kind : zone.kinds)
                c.kindMask |= kindBit(kind);
            for (int track : zone.tracks) {
                if (track < 1 || track > kMaxTracks || c.trackCount >= kMaxTracks)
                    continue;
                c.tracks[static_cast<size_t>(c.trackCount++)] = static_cast<uint8_t>(track);
            }
            if (c.trackCount > 0 && c.kindMask != 0)
                next->zones.push_back(c);
        }
    }

    // Uma versão ainda não adotada pela thread de áudio pode ser descartada aqui sem risco.
    delete pending_.exchange(next, std::memory_order_acq_rel);
}

void Router::collectRetired() {
    for (auto &slot : retired_)
        delete slot.exchange(nullptr, std::memory_order_acq_rel);
}

void Router::adoptPending() noexcept {
    if (pending_.load(std::memory_order_acquire) == nullptr)
        return;

    // Só adota se houver espaço para guardar a versão substituída; senão espera a coleta.
    size_t freeSlot = retired_.size();
    for (size_t i = 0; i < retired_.size(); ++i) {
        if (retired_[i].load(std::memory_order_acquire) == nullptr) {
            freeSlot = i;
            break;
        }
    }
    if (freeSlot == retired_.size())
        return;

    Compiled *next = pending_.exchange(nullptr, std::memory_order_acq_rel);
    if (next == nullptr)
        return;
    Compiled *old = current_;
    current_ = next;
    retired_[freeSlot].store(old, std::memory_order_release);
}

size_t Router::memoryIndex(int device, int channel, int note) noexcept {
    return static_cast<size_t>((device * kChannels + (channel - 1)) * kNotes + note);
}

// [audio-thread] Note off das pistas e notas guardadas no note on.
int Router::releaseMemory(size_t index, const ControlEvent &in, RoutedEvent *out) noexcept {
    NoteMemory &memory = notes_[index];
    int written = 0;
    for (uint8_t i = 0; i < memory.count; ++i) {
        RoutedEvent r;
        r.track = memory.track[i];
        r.event = memory.origin;
        r.event.value = 0.0f;
        r.event.relative = false;
        r.event.note = memory.note[i];
        r.event.sampleOffset = in.sampleOffset;
        out[written++] = r;
    }
    memory.count = 0;
    return written;
}

int Router::route(const ControlEvent &in, RoutedEvent *out, int maxOut) {
    if (out == nullptr || maxOut < kMaxOutputs)
        return 0;
    adoptPending();
    if (in.device >= kMaxDevices || in.channel < 1 || in.channel > kChannels)
        return 0;

    const bool noteBased = isNoteKind(in.kind);
    const int note = in.note & 0x7F;
    const size_t memory = noteBased ? memoryIndex(in.device, in.channel, note) : 0;

    if (noteBased && in.value <= 0.0f)
        return releaseMemory(memory, in, out);

    int written = 0;
    if (noteBased)
        written = releaseMemory(memory, in, out); // note on repetido sem note off: solta a anterior

    const uint32_t bit = kindBit(in.kind);
    bool hasSpecificChannelZone = false;
    for (const CompiledZone &zone : current_->zones)
        if (zone.device == in.device && zone.channel == in.channel && (zone.kindMask & bit) != 0 &&
            (!noteBased || (note >= zone.noteLow && note <= zone.noteHigh))) {
            hasSpecificChannelZone = true;
            break;
        }
    uint32_t seenTracks = 0;
    for (const CompiledZone &zone : current_->zones) {
        if (zone.device != in.device || (zone.kindMask & bit) == 0)
            continue;
        if (zone.channel != 0 && zone.channel != in.channel)
            continue;
        if (hasSpecificChannelZone && zone.channel == 0)
            continue;
        if (noteBased && (note < zone.noteLow || note > zone.noteHigh))
            continue;
        const int outNote = note + zone.transpose;
        if (noteBased && (outNote < 0 || outNote > 127))
            continue;

        for (int i = 0; i < zone.trackCount; ++i) {
            const int track = zone.tracks[static_cast<size_t>(i)];
            const uint32_t trackBit = 1u << track;
            if ((seenTracks & trackBit) != 0)
                continue; // camadas: a primeira zona que chega a uma pista vale
            seenTracks |= trackBit;
            if (written >= maxOut)
                return written;

            RoutedEvent r;
            r.track = track;
            r.event = in;
            if (noteBased) {
                r.event.note = static_cast<uint8_t>(outNote);
                NoteMemory &m = notes_[memory];
                m.origin = in;
                m.track[m.count] = static_cast<uint8_t>(track);
                m.note[m.count] = static_cast<uint8_t>(outNote);
                ++m.count;
            }
            out[written++] = r;
        }
    }
    return written;
}

int Router::releaseAll(RoutedEvent *out, int maxOut) {
    if (out == nullptr || maxOut < kMaxOutputs)
        return 0;
    adoptPending();
    int written = 0;
    for (size_t index = 0; index < notes_.size(); ++index) {
        const int pending = notes_[index].count;
        if (pending == 0)
            continue;
        if (written + pending > maxOut)
            break;
        ControlEvent silent{};
        written += releaseMemory(index, silent, out + written);
    }
    return written;
}

int Router::releaseDevice(uint16_t device, RoutedEvent *out, int maxOut) {
    if (out == nullptr || maxOut < kMaxOutputs || device >= kMaxDevices)
        return 0;
    int written = 0;
    const size_t begin = static_cast<size_t>(device * kChannels * kNotes);
    const size_t end = begin + static_cast<size_t>(kChannels * kNotes);
    for (size_t index = begin; index < end; ++index) {
        const int pending = notes_[index].count;
        if (pending == 0)
            continue;
        if (written + pending > maxOut)
            break;
        ControlEvent silent{};
        written += releaseMemory(index, silent, out + written);
    }
    return written;
}

} // namespace cartucho
