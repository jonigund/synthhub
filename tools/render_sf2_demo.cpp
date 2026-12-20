#include "../src/sf2/Sf2Library.h"
#include "../src/sf2/Sf2Synth.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {
void le16(std::ofstream &f, uint16_t v) { char b[2]{char(v), char(v >> 8)}; f.write(b, 2); }
void le32(std::ofstream &f, uint32_t v) { char b[4]{char(v), char(v >> 8), char(v >> 16), char(v >> 24)}; f.write(b, 4); }
bool wav(const std::filesystem::path &path, const std::vector<float> &l, const std::vector<float> &r) {
    const uint32_t bytes = static_cast<uint32_t>(l.size() * 6);
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f.write("RIFF", 4); le32(f, 36 + bytes); f.write("WAVEfmt ", 8); le32(f, 16); le16(f, 1); le16(f, 2);
    le32(f, 48000); le32(f, 288000); le16(f, 6); le16(f, 24); f.write("data", 4); le32(f, bytes);
    for (size_t i = 0; i < l.size(); ++i) for (float x : {l[i], r[i]}) {
        const int32_t q = std::clamp<int32_t>(static_cast<int32_t>(std::lrint(std::clamp(x, -1.0f, 1.0f) * 8388607)), -8388608, 8388607);
        const char b[3]{char(q), char(q >> 8), char(q >> 16)}; f.write(b, 3);
    }
    return f.good();
}
struct Category { const char *name; int program; int low; int high; };
constexpr Category categories[]{{"piano", 0, 0, 7}, {"piano_electrico", 4, 0, 7}, {"sinos", 10, 8, 15},
                                 {"cordas", 48, 40, 55}, {"pads", 89, 88, 95}, {"orgao", 19, 16, 23}};

bool render(const juce::File &file, const cartucho::sf2::Preset &preset, int key, const std::filesystem::path &path,
            bool demo, double &peak, double &rms, double &dc) {
    juce::String error;
    cartucho::sf2::Library lib;
    if (!cartucho::sf2::Library::open(file, lib, error)) { std::cerr << error << '\n'; return false; }
    cartucho::sf2::Synth synth;
    if (!synth.loadPreset(std::move(lib), preset.bank, preset.program, error)) { std::cerr << error << '\n'; return false; }
    synth.prepare(48000);
    const size_t count = demo ? 8u * 48000u : 3u * 48000u;
    std::vector<float> l(count), r(count);
    std::array<float, 512> bl{}, br{};
    const std::array<int, 8> melody{key, key + 4, key + 7, key + 12, key + 7, key + 4, key, key - 5};
    for (size_t offset = 0; offset < count; offset += bl.size()) {
        const size_t t = offset / 48000;
        if (demo) {
            for (size_t second = 0; second < melody.size(); ++second) {
                const size_t on = second * 48000;
                const size_t off = on + 24000;
                if (offset <= on && on < offset + bl.size() && second > 0) synth.noteOn(0, melody[second], 100);
                if (offset <= off && off < offset + bl.size()) synth.noteOff(0, melody[second]);
            }
            if (offset == 0) synth.noteOn(0, melody[0], 100);
        }
        if (!demo && offset == 0) synth.noteOn(0, key, 116);
        if (!demo && offset == 2 * 48000) synth.noteOff(0, key);
        const int n = static_cast<int>(std::min(bl.size(), count - offset));
        synth.render(bl.data(), br.data(), n);
        std::copy_n(bl.data(), n, l.data() + offset); std::copy_n(br.data(), n, r.data() + offset);
    }
    peak = 0; long double sum = 0, sumDc = 0;
    for (size_t i = 0; i < count; ++i) { const float x = (l[i] + r[i]) * 0.5f; peak = std::max(peak, double(std::abs(x))); sum += x * x; sumDc += x; }
    rms = std::sqrt(double(sum / count)); dc = double(sumDc / count);
    return wav(path, l, r);
}
}

int main(int argc, char **argv) {
    if (argc < 3) { std::cerr << "Uso: render_sf2_demo banco.sf2 diretorio_saida\n"; return 2; }
    juce::File file(argv[1]);
    cartucho::sf2::Library listing; juce::String error;
    if (!cartucho::sf2::Library::open(file, listing, error)) { std::cerr << error << '\n'; return 1; }
    const auto presets = listing.presets();
    std::filesystem::create_directories(argv[2]);
    std::ofstream metrics(std::filesystem::path(argv[2]) / "metrics.csv");
    metrics << "arquivo,preset,banco,programa,nota,pico_dbfs,rms_dbfs,dc_dbfs\n";
    for (const auto &category : categories) {
        auto it = std::find_if(presets.begin(), presets.end(), [&](const auto &p) { return p.bank == 0 && p.program == category.program; });
        if (it == presets.end()) it = std::find_if(presets.begin(), presets.end(), [&](const auto &p) { return p.bank == 0 && p.program >= category.low && p.program <= category.high; });
        if (it == presets.end()) { std::cerr << "Preset GM ausente para " << category.name << '\n'; continue; }
        double peak, rms, dc;
        const std::filesystem::path path = std::filesystem::path(argv[2]) / (std::string(category.name) + ".wav");
        if (!render(file, *it, 60, path, true, peak, rms, dc)) return 1;
        auto db = [](double x) { return 20 * std::log10(std::max(x, 1e-12)); };
        metrics << path.filename().string() << ",\"" << it->name.replace(",", " ").replace("\"", "'") << "\"," << it->bank << ',' << it->program << ",60," << db(peak) << ',' << db(rms) << ',' << db(std::abs(dc)) << '\n';
        std::cout << path << " preset=" << it->name << " peak=" << db(peak) << "dBFS rms=" << db(rms) << "dBFS\n";
    }
    metrics << "# held-note comparison assets at MIDI 60, 72, 84; analyze 1.0-2.0s steady segment\n";
    for (const auto &category : categories) {
        auto it = std::find_if(presets.begin(), presets.end(), [&](const auto &p) { return p.bank == 0 && p.program == category.program; });
        if (it == presets.end()) it = std::find_if(presets.begin(), presets.end(), [&](const auto &p) { return p.bank == 0 && p.program >= category.low && p.program <= category.high; });
        if (it == presets.end()) continue;
        for (int key : {60, 72, 84}) {
            double peak, rms, dc;
            const std::filesystem::path path = std::filesystem::path(argv[2]) /
                (std::string(category.name) + "_midi" + std::to_string(key) + ".wav");
            if (!render(file, *it, key, path, false, peak, rms, dc)) return 1;
            std::cout << path << " preset=" << it->name << " peak=" << peak << " rms=" << rms << " dc=" << dc << '\n';
        }
    }
}
