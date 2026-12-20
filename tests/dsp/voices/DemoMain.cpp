// Gera o WAV de demonstração (8 s, acorde + melodia, 44,1 kHz, 24 bits) de cada timbre
// e imprime as métricas do relatório: pico, RMS, centroide espectral e tempo de
// decaimento de 60 dB. Aliasing não é medido aqui.
//
// Uso: voices_demo <pasta_de_saida>

#include "../../../src/dsp/voices/ClavinetVoice.h"
#include "../../../src/dsp/voices/ElectricPianoVoice.h"
#include "../../../src/dsp/voices/ModalVoice.h"
#include "../../../src/dsp/voices/OrganVoice.h"
#include "../../../src/dsp/voices/PadVoice.h"
#include "../../../src/dsp/voices/PianoVoice.h"
#include "../../../src/dsp/voices/PluckVoice.h"
#include "../../../src/dsp/voices/StringsVoice.h"
#include "../../../src/dsp/voices/VoiceCore.h"
#include "VoiceMeasure.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <string>
#include <vector>

using namespace cartucho::dsp::voices;

namespace {

constexpr double kSampleRate = 44100.0;
constexpr double kSeconds = 8.0;
constexpr int kBlock = 256;

struct Event {
    double start; // segundos
    double end;   // segundos (noteOff)
    int note;
    int velocity;
};

// Chord at 0 s held to 3 s; melody from 3 s.
std::vector<Event> schedule() {
    std::vector<Event> ev;
    for (int n : {48, 55, 60, 64, 67})
        ev.push_back({0.0, 3.0, n, 90});
    const struct {
        int note;
        double dur;
    } melody[] = {{72, 0.6}, {76, 0.6}, {79, 0.6}, {81, 0.8}, {79, 0.5}, {76, 0.5}, {72, 1.0}};
    double t = 3.0;
    for (const auto &m : melody) {
        ev.push_back({t, t + m.dur, m.note, 100});
        t += m.dur;
    }
    return ev;
}

// Interface comum a todas as vozes, usada pela demonstração.
struct Engine {
    std::function<void(int, int)> on;
    std::function<void(int)> off;
    std::function<void(float *, float *, int)> process;
};

template <typename V> Engine wrap(V &v) {
    return Engine{
        [&v](int n, int vel) { v.noteOn(n, vel); },
        [&v](int n) { v.noteOff(n); },
        [&v](float *l, float *r, int m) { v.process(l, r, m); },
    };
}

// Renderiza o roteiro: eventos são aplicados no início exato de cada amostra.
void render(Engine &e, std::vector<float> &L, std::vector<float> &R, const std::vector<Event> &ev) {
    const int total = static_cast<int>(L.size());
    std::vector<std::pair<int, std::pair<bool, Event>>> timeline;
    for (const auto &x : ev) {
        timeline.push_back({static_cast<int>(x.start * kSampleRate), {true, x}});
        timeline.push_back({static_cast<int>(x.end * kSampleRate), {false, x}});
    }
    std::stable_sort(timeline.begin(), timeline.end(),
                     [](const auto &a, const auto &b) { return a.first < b.first; });

    std::size_t next = 0;
    int pos = 0;
    while (pos < total) {
        while (next < timeline.size() && timeline[next].first <= pos) {
            const auto &t = timeline[next].second;
            if (t.first)
                e.on(t.second.note, t.second.velocity);
            else
                e.off(t.second.note);
            ++next;
        }
        int stop = total;
        if (next < timeline.size() && timeline[next].first < stop)
            stop = timeline[next].first;
        const int len = std::min(stop - pos, kBlock);
        e.process(L.data() + pos, R.data() + pos, len);
        pos += len;
    }
}

void writeWav24(const std::string &path, const std::vector<float> &L, const std::vector<float> &R) {
    const std::uint32_t frames = static_cast<std::uint32_t>(L.size());
    const std::uint32_t dataBytes = frames * 2u * 3u;
    std::ofstream f(path, std::ios::binary);
    auto u32 = [&](std::uint32_t v) {
        for (int i = 0; i < 4; ++i)
            f.put(static_cast<char>((v >> (8 * i)) & 0xFF));
    };
    auto u16 = [&](std::uint16_t v) {
        f.put(static_cast<char>(v & 0xFF));
        f.put(static_cast<char>(v >> 8));
    };
    f.write("RIFF", 4);
    u32(36 + dataBytes);
    f.write("WAVE", 4);
    f.write("fmt ", 4);
    u32(16);
    u16(1); // PCM
    u16(2); // estéreo
    u32(static_cast<std::uint32_t>(kSampleRate));
    u32(static_cast<std::uint32_t>(kSampleRate) * 2u * 3u);
    u16(6);
    u16(24);
    f.write("data", 4);
    u32(dataBytes);
    for (std::uint32_t i = 0; i < frames; ++i) {
        for (const float s : {L[i], R[i]}) {
            double x = std::max(-1.0, std::min(1.0, static_cast<double>(s)));
            const auto q = static_cast<std::int32_t>(std::lround(x * 8388607.0));
            const auto u = static_cast<std::uint32_t>(q) & 0xFFFFFFu;
            f.put(static_cast<char>(u & 0xFF));
            f.put(static_cast<char>((u >> 8) & 0xFF));
            f.put(static_cast<char>((u >> 16) & 0xFF));
        }
    }
}

// FFT radix-2 in place (n potência de 2).
void fft(std::vector<std::complex<double>> &a) {
    const std::size_t n = a.size();
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(a[i], a[j]);
    }
    for (std::size_t len = 2; len <= n; len <<= 1) {
        const double ang = -2.0 * 3.14159265358979323846 / static_cast<double>(len);
        const std::complex<double> wl(std::cos(ang), std::sin(ang));
        for (std::size_t i = 0; i < n; i += len) {
            std::complex<double> w(1.0);
            for (std::size_t j = 0; j < len / 2; ++j) {
                const auto u = a[i + j];
                const auto v = a[i + j + len / 2] * w;
                a[i + j] = u + v;
                a[i + j + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}

std::vector<double> magnitudes(const std::vector<float> &x, std::size_t from, std::size_t n) {
    std::vector<std::complex<double>> a(n);
    for (std::size_t i = 0; i < n; ++i) {
        const double w = 0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846 * static_cast<double>(i) /
                                              static_cast<double>(n));
        a[i] = std::complex<double>(x[from + i] * w, 0.0);
    }
    fft(a);
    std::vector<double> m(n / 2);
    for (std::size_t k = 0; k < n / 2; ++k)
        m[k] = std::abs(a[k]) * 2.0 / static_cast<double>(n);
    return m;
}

double rmsRange(const std::vector<float> &x, std::size_t from, std::size_t to) {
    double acc = 0.0;
    for (std::size_t i = from; i < to; ++i)
        acc += double(x[i]) * double(x[i]);
    return std::sqrt(acc / double(to - from));
}

double toDb(double v) { return 20.0 * std::log10(std::max(v, 1.0e-12)); }

// Centroide espectral (Hz) numa janela de 2048 amostras no meio do acorde.
double centroid(const std::vector<float> &x, double sr) {
    const std::size_t n = 16384;
    const std::size_t from = static_cast<std::size_t>(1.0 * sr);
    const auto m = magnitudes(x, from, n);
    double num = 0.0, den = 0.0;
    for (std::size_t k = 1; k < m.size(); ++k) {
        const double f = double(k) * sr / double(n);
        num += f * m[k];
        den += m[k];
    }
    return den > 0.0 ? num / den : 0.0;
}

// Tempo (s) para cair 60 dB do pico do envelope de 50 ms, a partir do primeiro pico.
double decayTime60(const std::vector<float> &x, double sr) {
    const std::size_t win = static_cast<std::size_t>(0.05 * sr);
    std::vector<double> env;
    for (std::size_t s = 0; s + win <= x.size(); s += win)
        env.push_back(toDb(rmsRange(x, s, s + win)));
    double peak = -1e9;
    std::size_t peakIdx = 0;
    for (std::size_t i = 0; i < env.size(); ++i) {
        if (env[i] > peak) {
            peak = env[i];
            peakIdx = i;
        }
    }
    for (std::size_t i = peakIdx; i < env.size(); ++i) {
        if (env[i] <= peak - 60.0)
            return double(i - peakIdx) * 0.05;
    }
    return -1.0; // não caiu 60 dB dentro da duração
}

struct Report {
    std::string name;
    double peakDb, rmsDb, centroidHz, decaySec, gainDb;
};

Report analyse(const std::string &name, const std::vector<float> &L, const std::vector<float> &R,
               double unusedF0, bool unusedFlag) {
    (void)unusedF0;
    (void)unusedFlag;
    double peak = 0.0;
    for (std::size_t i = 0; i < L.size(); ++i)
        peak = std::max({peak, std::fabs(double(L[i])), std::fabs(double(R[i]))});
    Report r{};
    r.name = name;
    r.peakDb = toDb(peak);
    r.rmsDb = toDb(rmsRange(L, 0, L.size()));
    r.centroidHz = centroid(L, kSampleRate);
    r.decaySec = decayTime60(L, kSampleRate);
    return r;
}

// Constrói a voz pedida, renderiza o roteiro e preenche L/R.
// Constrói a voz pedida em sample rate `sr` e entrega a interface comum a `use`.
// measure = true zera desafinação, coro, Leslie e ataque: só então o espectro é harmônico e o
// aliasing pode ser medido (mesma configuração de tests/dsp/voices/AliasTest.cpp).
void withVoice(const std::string &name, double sr, bool measure, const std::function<void(Engine &)> &use) {
    auto go = [&](auto &v) {
        Engine e = wrap(v);
        use(e);
    };

    if (name == "piano" || name == "piano_cauda" || name == "piano_brilhante") {
        PianoVoice v;
        v.prepare(sr);
        if (name == "piano_cauda")
            v.setParam(PianoParam::Tail, 1.0f);
        if (name == "piano_brilhante") {
            v.setParam(PianoParam::Brightness, 1.0f);
            v.setParam(PianoParam::Honky, 0.6f);
        }
        go(v);
    } else if (name == "rhodes" || name == "wurlitzer") {
        ElectricPianoVoice v;
        v.prepare(sr);
        v.setParam(ElectricPianoParam::Model, name == "wurlitzer" ? 1.0f : 0.0f);
        v.setParam(ElectricPianoParam::Tremolo, 0.4f);
        go(v);
    } else if (name == "clavinete") {
        ClavinetVoice v;
        v.prepare(sr);
        go(v);
    } else if (name.rfind("modal_", 0) == 0) {
        ModalVoice v;
        v.prepare(sr);
        const std::string t = name.substr(6);
        const int idx = t == "glockenspiel"   ? 0
                        : t == "vibrafone"    ? 1
                        : t == "marimba"      ? 2
                        : t == "kalimba"      ? 3
                        : t == "sino_tubular" ? 4
                        : t == "sino_vidro"   ? 5
                                              : 6;
        v.setParam(ModalParam::Timbre, float(idx));
        if (idx == 1)
            v.setParam(ModalParam::Tremolo, 0.5f);
        go(v);
    } else if (name == "harpa" || name == "koto" || name == "violao_nylon") {
        PluckVoice v;
        v.prepare(sr);
        v.setParam(PluckParam::Timbre, name == "harpa" ? 0.0f : name == "koto" ? 1.0f : 2.0f);
        go(v);
    } else if (name == "pad_quente" || name == "pad_vidro" || name == "pad_evolutivo") {
        PadVoice v;
        v.prepare(sr);
        v.setParam(PadParam::Model, name == "pad_quente" ? 0.0f : name == "pad_vidro" ? 1.0f : 2.0f);
        if (measure) {
            v.setParam(PadParam::Detune, 0.0f);
            v.setParam(PadParam::Cutoff, 1.0f);
            v.setParam(PadParam::Attack, 0.0f);
        }
        go(v);
    } else if (name == "cordas" || name == "coro_aah") {
        StringsVoice v;
        v.prepare(sr);
        v.setParam(StringsParam::Model, name == "cordas" ? 0.0f : 1.0f);
        if (measure) {
            v.setParam(StringsParam::Detune, 0.0f);
            v.setParam(StringsParam::Chorus, 0.0f);
            v.setParam(StringsParam::Attack, 0.0f);
        }
        go(v);
    } else if (name == "orgao") {
        OrganVoice v;
        v.prepare(sr);
        v.setParam(OrganParam::Leslie, measure ? 0.0f : 0.5f);
        go(v);
    }
}

void renderVoice(const std::string &name, const std::vector<Event> &ev, std::vector<float> &L,
                 std::vector<float> &R) {
    withVoice(name, kSampleRate, false, [&](Engine &e) { render(e, L, R, ev); });
}

// Aliasing (dBFS) pelo método de voicemeasure, pior caso sobre MIDI 24–108 em velocity 127, 48 kHz.
// Só para famílias de espectro harmônico; piano, Rhodes, modal e pluck têm parciais inarmônicos de
// propósito e retornam NaN (não medido).
double worstAliasDb(const std::string &name) {
    const bool harmonic = name.rfind("pad_", 0) == 0 || name == "cordas" || name == "coro_aah" ||
                          name == "orgao" || name == "clavinete";
    if (!harmonic)
        return std::numeric_limits<double>::quiet_NaN();
    const double base = name == "orgao" ? 0.5 : 1.0; // barra 16' do órgão é metade da fundamental
    double worst = -300.0;
    for (int note = 24; note <= 108; ++note) {
        withVoice(name, voicemeasure::kSr, true, [&](Engine &e) {
            e.on(note, 127);
            const auto x = voicemeasure::steadyWindow(e.process, voicemeasure::kSr);
            worst = std::max(
                worst, voicemeasure::combAliasDb(x, dsptest::midiNoteHz(note) * base, voicemeasure::kSr));
        });
    }
    return worst;
}

// Tempo de CPU da thread (não conta espera por outros processos).
double threadSeconds() {
    timespec ts{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return static_cast<double>(ts.tv_sec) + 1.0e-9 * static_cast<double>(ts.tv_nsec);
}

// Custo em % de um núcleo: 16 notas, 48 kHz, 1 s de aquecimento e 4 s medidos; mínimo de 3 rodadas.
double cpuPercent(const std::string &name) {
    double best = 1.0e9;
    for (int round = 0; round < 3; ++round) {
        withVoice(name, voicemeasure::kSr, false, [&](Engine &e) {
            for (int i = 0; i < 16; ++i)
                e.on(40 + 2 * i, 100);
            std::vector<float> L(256), R(256);
            const int blocks = static_cast<int>(4.0 * voicemeasure::kSr / 256);
            for (int b = 0; b < blocks / 4; ++b)
                e.process(L.data(), R.data(), 256);
            const double t0 = threadSeconds();
            for (int b = 0; b < blocks; ++b)
                e.process(L.data(), R.data(), 256);
            const double s = threadSeconds() - t0;
            best = std::min(best, 100.0 * s / 4.0);
        });
    }
    return best;
}

// Constrói a voz desejada, renderiza o roteiro e devolve as métricas.
Report makeDemo(const std::string &name, const std::string &dir) {
    std::vector<float> L(static_cast<std::size_t>(kSeconds * kSampleRate), 0.0f);
    std::vector<float> R(L.size(), 0.0f);
    renderVoice(name, schedule(), L, R);

    Report rep = analyse(name, L, R, 0.0, false);
    double peak = 0.0;
    for (std::size_t i = 0; i < L.size(); ++i)
        peak = std::max({peak, std::fabs(double(L[i])), std::fabs(double(R[i]))});
    // Proteção de pico do arquivo: acima de −1 dBFS aplica ganho fixo ao WAV (registrado no relatório).
    const double limit = 0.891;
    double gain = 1.0;
    if (peak > limit) {
        gain = limit / peak;
        for (std::size_t i = 0; i < L.size(); ++i) {
            L[i] = static_cast<float>(L[i] * gain);
            R[i] = static_cast<float>(R[i] * gain);
        }
        rep = analyse(name, L, R, 0.0, false);
    }
    rep.gainDb = toDb(gain);

    writeWav24(dir + "/" + name + ".wav", L, R);
    return rep;
}

} // namespace

int main(int argc, char **argv) {
    const std::string dir = argc > 1 ? argv[1] : "demo";
    std::filesystem::create_directories(dir);

    const std::vector<std::string> names = {"piano",
                                            "piano_cauda",
                                            "piano_brilhante",
                                            "rhodes",
                                            "wurlitzer",
                                            "clavinete",
                                            "modal_glockenspiel",
                                            "modal_vibrafone",
                                            "modal_marimba",
                                            "modal_kalimba",
                                            "modal_sino_tubular",
                                            "modal_sino_vidro",
                                            "modal_dx",
                                            "harpa",
                                            "koto",
                                            "violao_nylon",
                                            "pad_quente",
                                            "pad_vidro",
                                            "pad_evolutivo",
                                            "cordas",
                                            "coro_aah",
                                            "orgao"};

#ifndef NDEBUG
    std::printf("AVISO: build sem otimização; a coluna CPU não é representativa (use Release).\n");
#endif
    std::printf("%-20s %8s %8s %10s %7s %8s %12s %8s\n", "timbre", "pico", "RMS", "centroide", "T60 s",
                "ganho dB", "alias dBFS", "CPU %");
    for (const auto &n : names) {
        const Report r = makeDemo(n, dir);
        const double alias = worstAliasDb(n);
        const double cpu = cpuPercent(n);
        char aliasText[24];
        if (std::isnan(alias))
            std::snprintf(aliasText, sizeof aliasText, "%s", "n/m");
        else
            std::snprintf(aliasText, sizeof aliasText, "%.1f", alias);
        std::printf("%-20s %8.2f %8.2f %10.1f %7.2f %8.2f %12s %8.2f\n", r.name.c_str(), r.peakDb, r.rmsDb,
                    r.centroidHz, r.decaySec, r.gainDb, aliasText, cpu);
    }
    std::printf("n/m = não medido: espectro inarmônico por projeto (piano, Rhodes, modal, pluck).\n");
    return 0;
}
