// Cada voz é usada por uma única thread: esta thread cria, prepara, toca e destrói o próprio conjunto.
// Várias threads rodam ao mesmo tempo para que o ThreadSanitizer veja o único ponto compartilhado:
// o cache de tabelas de src/dsp (waveTablesFor), protegido por mutex e chamado só em prepare().
// Compilar com -fsanitize=thread deve relatar zero problemas.

#include "../../../src/dsp/voices/ClavinetVoice.h"
#include "../../../src/dsp/voices/ElectricPianoVoice.h"
#include "../../../src/dsp/voices/ModalVoice.h"
#include "../../../src/dsp/voices/OrganVoice.h"
#include "../../../src/dsp/voices/PadVoice.h"
#include "../../../src/dsp/voices/PianoVoice.h"
#include "../../../src/dsp/voices/PluckVoice.h"
#include "../../../src/dsp/voices/StringsVoice.h"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <cmath>
#include <thread>
#include <vector>

using namespace cartucho::dsp::voices;

namespace {

// Roda as oito vozes em uma thread: prepare, notas, processamento e noteOff. Retorna false se houver NaN.
bool runOwnedVoices(double sr, int seconds) {
    PianoVoice piano;
    ElectricPianoVoice rhodes;
    ClavinetVoice clavinet;
    ModalVoice modal;
    PluckVoice pluck;
    PadVoice pad;
    StringsVoice strings;
    OrganVoice organ;
    piano.prepare(sr);
    rhodes.prepare(sr);
    clavinet.prepare(sr);
    modal.prepare(sr);
    pluck.prepare(sr);
    pad.prepare(sr);
    strings.prepare(sr);
    organ.prepare(sr);

    const int blocks = static_cast<int>(seconds * sr / 256);
    std::vector<float> L(256), R(256);
    bool finite = true;
    auto render = [&](auto &v) {
        for (int b = 0; b < blocks; ++b) {
            std::fill(L.begin(), L.end(), 0.0f);
            std::fill(R.begin(), R.end(), 0.0f);
            v.process(L.data(), R.data(), 256);
            for (int i = 0; i < 256; ++i) {
                finite = finite && std::isfinite(L[i]) && std::isfinite(R[i]);
            }
            if (b == blocks / 2) {
                v.noteOff(60);
            }
        }
    };
    for (int n : {48, 55, 60}) {
        piano.noteOn(n, 100);
        rhodes.noteOn(n, 100);
        clavinet.noteOn(n, 100);
        modal.noteOn(n, 100);
        pluck.noteOn(n, 100);
        pad.noteOn(n, 100);
        strings.noteOn(n, 100);
        organ.noteOn(n, 100);
    }
    render(piano);
    render(rhodes);
    render(clavinet);
    render(modal);
    render(pluck);
    render(pad);
    render(strings);
    render(organ);
    return finite;
}

} // namespace

TEST_CASE("Vozes: cada objeto usado por uma só thread, threads em paralelo sem dados compartilhados",
          "[dsp][voices][thread]") {
    const std::vector<double> rates = {44100.0, 48000.0, 96000.0};
    std::atomic<int> failures{0};
    std::vector<std::thread> workers;
    for (int t = 0; t < 4; ++t) {
        workers.emplace_back([&, t] {
            const double sr = rates[static_cast<std::size_t>(t) % rates.size()];
            if (!runOwnedVoices(sr, 1)) {
                failures.fetch_add(1);
            }
        });
    }
    for (auto &w : workers) {
        w.join();
    }
    REQUIRE(failures.load() == 0);
}
