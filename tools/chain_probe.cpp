// Sonda da cadeia de áudio real do app: FirmwareTrack (resampler + ganho por firmware + DC) -> Mixer ->
// MasterOutput, como no callback. Toca acordes no painel virtual e mede o nível antes e depois do limitador
// de saída, quanto tempo o limitador fica atuando e o ruído que sobra depois de soltar as teclas.
//
//   chain_probe <pasta-de-saida> [id ...]      (sem ids: todos os firmwares registrados)
#include "audio/AudioSafety.h"
#include "audio/Mixer.h"
#include "firmware/FirmwareRegistry.h"
#include "tracks/FirmwareTrack.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace cartucho;

namespace {
constexpr double kRate = 48000.0;
constexpr int kBlock = 128;

void writeWav(const juce::File &file, const std::vector<float> &l, const std::vector<float> &r) {
    // WAV 32 bits float, estéreo: guarda o sinal exato (sem arredondar nem cortar).
    juce::MemoryOutputStream s;
    const auto frames = static_cast<uint32_t>(l.size());
    const uint32_t data = frames * 8;
    s.write("RIFF", 4);
    s.writeInt(static_cast<int>(36 + data));
    s.write("WAVEfmt ", 8);
    s.writeInt(16);
    s.writeShort(3);
    s.writeShort(2);
    s.writeInt(static_cast<int>(kRate));
    s.writeInt(static_cast<int>(kRate) * 8);
    s.writeShort(8);
    s.writeShort(32);
    s.write("data", 4);
    s.writeInt(static_cast<int>(data));
    for (uint32_t i = 0; i < frames; ++i) {
        s.writeFloat(l[i]);
        s.writeFloat(r[i]);
    }
    file.replaceWithData(s.getData(), s.getDataSize());
}

struct Step {
    double at;
    std::vector<int> keys;
    float velocity; // 0 = soltar
};
} // namespace

int main(int argc, char **argv) {
    juce::ScopedJuceInitialiser_GUI juce;
    if (argc < 2) {
        std::puts("uso: chain_probe <pasta-de-saida> [id ...]");
        return 2;
    }
    const juce::File out(juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]));
    out.createDirectory();
    juce::StringArray ids;
    for (int i = 2; i < argc; ++i)
        ids.add(argv[i]);
    if (ids.isEmpty())
        for (const auto &id : FirmwareRegistry::instance().ids())
            ids.add(id);

    // Roteiro: acorde forte (C maior aberto), solta, cluster de 8 notas médio, solta, nota grave forte,
    // solta.
    const std::vector<Step> script{{0.5, {12, 16, 19, 24}, 1.0f},
                                   {3.0, {12, 16, 19, 24}, 0.0f},
                                   {4.5, {0, 7, 12, 16, 19, 24, 28, 31, 34, 36}, 1.0f},
                                   {7.0, {0, 7, 12, 16, 19, 24, 28, 31, 34, 36}, 0.0f},
                                   {8.5, {0}, 1.0f},
                                   {10.0, {0}, 0.0f}};
    const double total = 14.0;
    std::printf("%-10s %9s %9s %8s %9s %10s\n", "firmware", "pico_pre", "pico_out", "%limit", "rms_toque",
                "ruido_fim");
    for (const auto &id : ids) {
        auto module = FirmwareRegistry::instance().create(id);
        if (!module)
            continue;
        auto track = std::make_unique<FirmwareTrack>(std::move(module), Profile{}, AutoFitResult{});
        track->prepare(kRate, kBlock);
        // PROBE_FADERS=1.0 simula os faders no máximo; PROBE_PAD=n escolhe o pad (timbre) antes de tocar.
        if (const char *f = std::getenv("PROBE_FADERS"))
            for (int i = 0; i < 4; ++i)
                track->board().setFader(i, static_cast<float>(std::atof(f)));
        if (id == "x0x") {
            juce::AudioBuffer<float> warm(2, kBlock);
            warm.clear();
            track->board().setKnob(6, 1.0f, true);
            track->process(warm);
            track->board().setKnob(6, 1.0f, true);
            track->process(warm);
            track->board().setButton(ButtonId::Rec, true);
            track->process(warm);
        }
        if (id == "zen1") {
            // ZEN-1 boots into its ambient scene; use its normal HOME hold to probe
            // note release without the intentional scene soundscape underneath.
            track->board().setButton(ButtonId::Home, true);
            for (int tick = 0; tick < 21; ++tick) {
                juce::AudioBuffer<float> warm(2, 1470);
                warm.clear();
                track->process(warm);
                track->tickUi();
            }
            track->board().setButton(ButtonId::Home, false);
            juce::AudioBuffer<float> warm(2, 1470);
            warm.clear();
            track->process(warm);
            track->tickUi();
        }
        if (const char *pad = std::getenv("PROBE_PAD")) {
            track->board().setPad(std::atoi(pad), 1.0f);
            juce::AudioBuffer<float> warm(2, kBlock);
            track->process(warm);
            track->board().setPad(std::atoi(pad), 0.0f);
        }
        Mixer mixer;
        mixer.prepare(kRate, kBlock);
        MasterOutput master;
        master.prepare(kRate);
        mixer.setTrack(0, track.get());
        const int frames = static_cast<int>(total * kRate);
        std::vector<float> preL, preR, outL, outR;
        preL.reserve(frames);
        juce::AudioBuffer<float> block(2, kBlock);
        size_t next = 0;
        int uiClock = 0;
        double peakPre = 0, peakOut = 0, sumSq = 0, tailSq = 0;
        long limited = 0, playing = 0, tailCount = 0;
        for (int pos = 0; pos < frames; pos += kBlock) {
            const double t = pos / kRate;
            while (next < script.size() && script[next].at <= t) {
                for (int k : script[next].keys)
                    track->board().setKey(k, script[next].velocity);
                ++next;
            }
            block.clear();
            mixer.process(block);
            uiClock += kBlock * 30;
            if (uiClock >= static_cast<int>(kRate)) {
                uiClock -= static_cast<int>(kRate);
                track->tickUi();
            }
            for (int i = 0; i < kBlock; ++i) {
                const float l = block.getSample(0, i), r = block.getSample(1, i);
                preL.push_back(l);
                preR.push_back(r);
                peakPre = std::max(peakPre, (double)std::max(std::abs(l), std::abs(r)));
                if (std::max(std::abs(l), std::abs(r)) > 0.707945784f)
                    ++limited;
                const double tt = (pos + i) / kRate;
                if ((tt > 0.5 && tt < 3.0) || (tt > 4.5 && tt < 7.0) || (tt > 8.5 && tt < 10.0)) {
                    sumSq += 0.5 * (l * l + r * r);
                    ++playing;
                }
                if (tt > 13.0) {
                    tailSq += 0.5 * (l * l + r * r);
                    ++tailCount;
                }
            }
            float *ch[] = {block.getWritePointer(0), block.getWritePointer(1)};
            master.process(ch, 2, kBlock);
            for (int i = 0; i < kBlock; ++i) {
                outL.push_back(block.getSample(0, i));
                outR.push_back(block.getSample(1, i));
                peakOut = std::max(peakOut, (double)std::max(std::abs(ch[0][i]), std::abs(ch[1][i])));
            }
        }
        auto db = [](double v) { return v > 0 ? 20.0 * std::log10(v) : -200.0; };
        std::printf("%-10s %8.1f %9.1f %8.2f %9.1f %10.1f\n", id.toRawUTF8(), db(peakPre), db(peakOut),
                    100.0 * limited / frames, db(std::sqrt(sumSq / std::max(1L, playing))),
                    db(std::sqrt(tailSq / std::max(1L, tailCount))));
        writeWav(out.getChildFile(id + "-saida.wav"), outL, outR);
        mixer.setTrack(0, nullptr);
    }
    return 0;
}
