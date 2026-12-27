#include "firmware/FirmwareModule.h"
#include "firmware/FirmwareRegistry.h"
#include "firmware/FlashStore.h"
#include "vboard/VirtualBoard.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

struct WavHeader {
    char riff[4] = {'R', 'I', 'F', 'F'};
    uint32_t fileSizeMinus8 = 0;
    char wave[4] = {'W', 'A', 'V', 'E'};
};

struct FmtChunk {
    char id[4] = {'f', 'm', 't', ' '};
    uint32_t size = 16;
    uint16_t audioFormat = 1; // PCM
    uint16_t numChannels = 2;
    uint32_t sampleRate = 48000;
    uint32_t byteRate = 48000 * 2 * 3;
    uint16_t blockAlign = 2 * 3;
    uint16_t bitsPerSample = 24;
};

struct DataChunkHeader {
    char id[4] = {'d', 'a', 't', 'a'};
    uint32_t size = 0;
};

void writeLe16(std::ofstream &f, uint16_t v) {
    uint8_t b[2] = {static_cast<uint8_t>(v & 0xFF), static_cast<uint8_t>((v >> 8) & 0xFF)};
    f.write(reinterpret_cast<const char *>(b), 2);
}
void writeLe32(std::ofstream &f, uint32_t v) {
    uint8_t b[4] = {
        static_cast<uint8_t>(v & 0xFF),
        static_cast<uint8_t>((v >> 8) & 0xFF),
        static_cast<uint8_t>((v >> 16) & 0xFF),
        static_cast<uint8_t>((v >> 24) & 0xFF),
    };
    f.write(reinterpret_cast<const char *>(b), 4);
}

bool writeWav24Stereo(const std::string &path, const std::vector<float> &left,
                      const std::vector<float> &right, int sampleRate) {
    if (left.size() != right.size() || left.empty()) {
        return false;
    }
    std::ofstream f(path, std::ios::binary);
    if (!f.is_open()) {
        return false;
    }
    const uint32_t numSamples = static_cast<uint32_t>(left.size());
    const uint32_t dataBytes = numSamples * 2 * 3;
    WavHeader wh;
    wh.fileSizeMinus8 = 4 + (8 + 16) + (8 + dataBytes);
    f.write(wh.riff, 4);
    writeLe32(f, wh.fileSizeMinus8);
    f.write(wh.wave, 4);
    // fmt
    f.write("fmt ", 4);
    writeLe32(f, 16);
    writeLe16(f, 1);
    writeLe16(f, 2);
    writeLe32(f, static_cast<uint32_t>(sampleRate));
    writeLe32(f, static_cast<uint32_t>(sampleRate) * 2 * 3);
    writeLe16(f, static_cast<uint16_t>(2 * 3));
    writeLe16(f, 24);
    // data
    f.write("data", 4);
    writeLe32(f, dataBytes);
    for (uint32_t i = 0; i < numSamples; ++i) {
        // clamp
        float l = std::max(-1.0f, std::min(1.0f, left[i]));
        float r = std::max(-1.0f, std::min(1.0f, right[i]));
        int32_t li = static_cast<int32_t>(std::lround(l * 8388607.0f));
        int32_t ri = static_cast<int32_t>(std::lround(r * 8388607.0f));
        li = std::max(-8388608, std::min(8388607, li));
        ri = std::max(-8388608, std::min(8388607, ri));
        // write 24-bit little endian
        uint8_t lb[3] = {static_cast<uint8_t>(li & 0xFF), static_cast<uint8_t>((li >> 8) & 0xFF),
                         static_cast<uint8_t>((li >> 16) & 0xFF)};
        uint8_t rb[3] = {static_cast<uint8_t>(ri & 0xFF), static_cast<uint8_t>((ri >> 8) & 0xFF),
                         static_cast<uint8_t>((ri >> 16) & 0xFF)};
        f.write(reinterpret_cast<const char *>(lb), 3);
        f.write(reinterpret_cast<const char *>(rb), 3);
    }
    f.close();
    return f.good();
}

void printUsage() {
    std::cout << "Uso: render_demo <id-do-firmware> <saida.wav> [--programa N]\n";
    std::cout << "Gera um WAV 24 bits 48 kHz estereo com um roteiro de demonstracao.\n";
    std::cout << "No ATELIER, --programa 0..31 gera 8 segundos do timbre selecionado.\n";
}

} // namespace

static void resampleLinear(const std::vector<float> &srcL, const std::vector<float> &srcR, double srcRate,
                           std::vector<float> &dstL, std::vector<float> &dstR) {
    const double dstRate = 48000.0;
    if (srcRate <= 0.0)
        srcRate = dstRate;
    if (std::abs(srcRate - dstRate) < 0.5) {
        dstL = srcL;
        dstR = srcR;
        return;
    }
    const double ratio = srcRate / dstRate;
    const size_t dstLen = static_cast<size_t>(std::floor(static_cast<double>(srcL.size()) / ratio));
    dstL.resize(dstLen);
    dstR.resize(dstLen);
    for (size_t i = 0; i < dstLen; ++i) {
        double srcPos = i * ratio;
        size_t idx0 = static_cast<size_t>(srcPos);
        size_t idx1 = std::min(idx0 + 1, srcL.size() - 1);
        double frac = srcPos - static_cast<double>(idx0);
        if (idx0 >= srcL.size()) {
            dstL[i] = 0.0f;
            dstR[i] = 0.0f;
            continue;
        }
        dstL[i] = static_cast<float>((1.0 - frac) * srcL[idx0] + frac * srcL[idx1]);
        dstR[i] = static_cast<float>((1.0 - frac) * srcR[idx0] + frac * srcR[idx1]);
    }
}

struct KeyEvent {
    double timeSec;
    int key;
    float vel;
    bool down;
};

int main(int argc, char **argv) {
    if (argc < 3) {
        printUsage();
        return 1;
    }
    std::string firmwareId = argv[1];
    std::string outPath = argv[2];
    int programa = -1;
    for (int i = 3; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--programa" && i + 1 < argc) {
            programa = std::atoi(argv[++i]);
        } else {
            std::cout << "Argumento desconhecido: " << arg << "\n";
            printUsage();
            return 1;
        }
    }

    auto &registry = cartucho::FirmwareRegistry::instance();
    auto module = registry.create(firmwareId);
    if (!module) {
        std::cerr << "Erro: firmware nao encontrado: " << firmwareId << "\n";
        std::cerr << "Dica: verifique o id no FirmwareRegistry (ex.: atelier, fmini1, skiff, smksynth, "
                     "snoop37, x0x, zen1).\n";
        return 1;
    }
    if (firmwareId == "atelier" && programa > 31) {
        std::cerr << "Erro: o ATELIER aceita --programa de 0 a 31.\n";
        return 1;
    } else if (firmwareId == "atelier" && programa < 0) {
        programa = 0;
    } else if (firmwareId != "atelier" && programa >= 0) {
        std::cout << "Aviso: parametro --programa " << programa
                  << " foi informado, mas a selecao de programa pode nao estar disponivel para todos os "
                     "firmwares neste modo.\n";
    }

    cartucho::VirtualBoard board;
    cartucho::FlashStore flash;
    module->init(board, flash);

    if (firmwareId == "atelier") {
        const int selected = programa % 16;
        std::array<float, 1> silence{};
        if (programa >= 16) {
            board.setButton(cartucho::ButtonId::KnobBank, true);
            module->processBlock(silence.data(), silence.data(), 1);
            board.setButton(cartucho::ButtonId::KnobBank, false);
        }
        board.setPad(selected, 1.0f);
    }

    // Special handling for x0x: enable rec like in tests
    if (firmwareId == "x0x") {
        for (int part = 0; part < 2; ++part) {
            board.setKnob(6, 1.0f, true);
            module->tickUi();
        }
        board.setButton(cartucho::ButtonId::Rec, true);
        module->tickUi();
    }

    double nativeRate = module->info().nativeSampleRate;
    if (nativeRate <= 0.0)
        nativeRate = 48000.0;

    // Atelier renders an 8-second chord and melody per selected preset.
    std::vector<KeyEvent> events;
    double t = 0.0;
    if (firmwareId == "atelier") {
        for (int key : {12, 16, 19}) {
            events.push_back({0.0, key, 0.82f, true});
            events.push_back({2.2, key, 0.0f, false});
        }
        for (int i = 0; i < 12; ++i) {
            const double start = 2.35 + i * 0.43;
            const int key = 12 + ((i * 3 + i / 4) % 12);
            events.push_back({start, key, 0.55f + 0.035f * (i % 8), true});
            events.push_back({start + 0.36, key, 0.0f, false});
        }
        t = 8.0;
    }
    if (firmwareId != "atelier") {
        // 1) Acorde: keys 12,16,19 for 1.0s
        {
            double chordDur = 1.0;
            events.push_back({t, 12, 0.8f, true});
            events.push_back({t, 16, 0.8f, true});
            events.push_back({t, 19, 0.8f, true});
            events.push_back({t + chordDur, 12, 0.0f, false});
            events.push_back({t + chordDur, 16, 0.0f, false});
            events.push_back({t + chordDur, 19, 0.0f, false});
            t += chordDur + 0.1; // small gap
        }
        // 2) Melodia de 8s: simple ascending then descending
        {
            double noteDur = 0.5;
            int base = 12;
            for (int i = 0; i < 8 && t < 1.0 + 8.0 + 0.1; ++i) {
                int key = base + i;
                if (key >= cartucho::VirtualBoard::kKeyCount)
                    key = cartucho::VirtualBoard::kKeyCount - 1;
                events.push_back({t, key, 0.75f, true});
                events.push_back({t + noteDur * 0.9, key, 0.0f, false});
                t += noteDur;
            }
            // fill to reach ~8s from chord end if needed
            while (t < 1.0 + 8.0 + 0.1) {
                int k = base + (static_cast<int>(t * 2.0) % 7);
                if (k >= cartucho::VirtualBoard::kKeyCount)
                    k = cartucho::VirtualBoard::kKeyCount - 1;
                if (k < 0)
                    k = 0;
                events.push_back({t, k, 0.7f, true});
                events.push_back({t + 0.4, k, 0.0f, false});
                t += 0.5;
            }
        }
        // 3) Sequencia de notas com velocities variadas
        {
            double startT = t;
            std::array<float, 3> vels = {0.3f, 0.6f, 1.0f};
            for (int i = 0; i < 6; ++i) {
                float vel = vels[i % vels.size()];
                int key = 12 + (i % 5);
                events.push_back({startT, key, vel, true});
                events.push_back({startT + 0.35, key, 0.0f, false});
                startT += 0.5;
            }
            t = startT + 0.2;
        }
    }
    const double totalSec = firmwareId == "atelier" ? 8.0 : t + 0.5; // Eight-second Atelier preset renders.
    const int64_t totalNativeSamples = static_cast<int64_t>(std::ceil(totalSec * nativeRate));

    std::vector<float> srcL(static_cast<size_t>(totalNativeSamples), 0.0f);
    std::vector<float> srcR(static_cast<size_t>(totalNativeSamples), 0.0f);

    const int blockSize = 256;
    int64_t samplePos = 0;
    double tickIntervalSamples = nativeRate / 30.0;
    double nextTickAt = tickIntervalSamples;
    std::clock_t renderCpu = 0;

    while (samplePos < totalNativeSamples) {
        int64_t remain = totalNativeSamples - samplePos;
        int thisBlock = static_cast<int>(std::min<int64_t>(blockSize, remain));
        double blockStartSec = static_cast<double>(samplePos) / nativeRate;
        double blockEndSec = static_cast<double>(samplePos + thisBlock) / nativeRate;
        // apply events in this block
        for (const auto &ev : events) {
            if (ev.timeSec >= blockStartSec && ev.timeSec < blockEndSec) {
                board.setKey(ev.key, ev.down ? ev.vel : 0.0f);
            }
        }
        std::array<float, 256> bufL{}, bufR{};
        const std::clock_t blockCpuStart = std::clock();
        module->processBlock(bufL.data(), bufR.data(), thisBlock);
        renderCpu += std::clock() - blockCpuStart;
        for (int i = 0; i < thisBlock; ++i) {
            srcL[static_cast<size_t>(samplePos + i)] = bufL[static_cast<size_t>(i)];
            srcR[static_cast<size_t>(samplePos + i)] = bufR[static_cast<size_t>(i)];
        }
        // tick UI
        for (int i = 0; i < thisBlock; ++i) {
            double absSample = static_cast<double>(samplePos + i);
            if (absSample + 0.5 >= nextTickAt) {
                module->tickUi();
                nextTickAt += tickIntervalSamples;
            }
        }
        samplePos += thisBlock;
    }

    // Resample to 48k
    std::vector<float> dstL, dstR;
    resampleLinear(srcL, srcR, nativeRate, dstL, dstR);

    if (!writeWav24Stereo(outPath, dstL, dstR, 48000)) {
        std::cerr << "Erro: nao foi possivel gravar o arquivo WAV: " << outPath << "\n";
        return 1;
    }
    std::cout << "WAV gravado: " << outPath << " (48 kHz, 24 bits, stereo)\n";
    const double audioSeconds = static_cast<double>(totalNativeSamples) / nativeRate;
    const double cpuPercent =
        audioSeconds > 0.0 ? 100.0 * (static_cast<double>(renderCpu) / CLOCKS_PER_SEC) / audioSeconds : 0.0;
    std::cout << "CPU renderBlock: " << cpuPercent << "% de um núcleo\n";
    return 0;
}
