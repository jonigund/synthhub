#include <algorithm>
#include <atomic>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <future>
#include <vector>

#include "audio/Mixer.h"
#include "routing/Router.h"
#include "setlist/SceneLoader.h"

using namespace cartucho;

namespace {

// Conta pistas criadas e destruídas pelo teste: destruição só pode acontecer depois do fade.
struct Contagem {
    std::atomic<int> criadas{0};
    std::atomic<int> destruidas{0};
};

// Senoide estéreo que se comporta como um firmware: uma pista falsa para o tipo "firmware".
class Senoide final : public Track {
  public:
    Senoide(double frequencia, float nivel, Contagem &contagem)
        : frequencia_(frequencia), nivel_(nivel), contagem_(contagem) {
        contagem_.criadas.fetch_add(1);
    }
    ~Senoide() override { contagem_.destruidas.fetch_add(1); }
    TrackType type() const override { return TrackType::Firmware; }
    void prepare(double sampleRate, int) override { sampleRate_ = sampleRate; }
    void handle(const ControlEvent &) override {}
    void process(juce::AudioBuffer<float> &buffer) override {
        for (int i = 0; i < buffer.getNumSamples(); ++i) {
            const double t = static_cast<double>(posicao_ + i) / sampleRate_;
            const float valor =
                nivel_ *
                static_cast<float>(std::sin(2.0 * juce::MathConstants<double>::pi * frequencia_ * t));
            for (int canal = 0; canal < buffer.getNumChannels(); ++canal)
                buffer.addSample(canal, i, valor);
        }
        posicao_ += buffer.getNumSamples();
    }
    void allNotesOff() override {}
    juce::var saveState() const override { return {}; }
    void loadState(const juce::var &) override {}

  private:
    double frequencia_;
    float nivel_;
    Contagem &contagem_;
    double sampleRate_ = 48000.0;
    int posicao_ = 0;
};

FirmwareTrackFactory fabrica(Contagem &contagem) {
    return [&contagem](const SongTrack &spec, juce::String &) -> std::unique_ptr<Track> {
        const double frequencia = spec.firmware == "sinal-b" ? 250.0 : 187.5;
        return std::make_unique<Senoide>(frequencia, 0.25f, contagem);
    };
}

SceneLibrary biblioteca() {
    const juce::File raiz(CARTUCHO_SOURCE_DIR);
    SceneLibrary lib;
    lib.routing = raiz.getChildFile("tests/fixtures/routing");
    return lib;
}

SongTrack firmware(int slot, const char *id) {
    SongTrack t;
    t.slot = slot;
    t.type = "firmware";
    t.firmware = id;
    return t;
}

Song musica(const char *nome, const char *tom, const char *modo, std::vector<SongTrack> pistas,
            const char *roteamento = "") {
    Song s;
    s.name = nome;
    s.key = tom;
    s.mode = modo;
    s.bpm = 72.0;
    s.tracks = std::move(pistas);
    s.routing = roteamento;
    return s;
}

// Prepara em outra thread, como o app faz: a leitura do disco não passa pela thread de áudio.
std::unique_ptr<SceneLoader::Prepared> preparar(const SceneLoader &loader, const Song &song,
                                                juce::String &erro) {
    return std::async(std::launch::async, [&loader, &song, &erro] { return loader.prepare(song, erro); })
        .get();
}

bool trocar(SceneLoader &loader, const Song &song, juce::String &erro) {
    auto preparada = preparar(loader, song, erro);
    if (preparada == nullptr)
        return false;
    return loader.commit(std::move(preparada), erro);
}

// Renderiza o canal esquerdo em blocos de 128 amostras, como o AudioEngine.
std::vector<float> renderizar(Mixer &mixer, int amostras) {
    std::vector<float> saida;
    saida.reserve(static_cast<size_t>(amostras));
    for (int feito = 0; feito < amostras; feito += 128) {
        const int n = std::min(128, amostras - feito);
        juce::AudioBuffer<float> bloco(2, n);
        bloco.clear();
        mixer.process(bloco);
        for (int i = 0; i < n; ++i)
            saida.push_back(bloco.getSample(0, i));
    }
    return saida;
}

int maiorSilencio(const std::vector<float> &x) {
    int melhor = 0;
    int atual = 0;
    for (float v : x) {
        atual = std::abs(v) < 1e-4f ? atual + 1 : 0;
        melhor = std::max(melhor, atual);
    }
    return melhor;
}

float maiorSalto(const std::vector<float> &x) {
    float maior = 0.0f;
    for (size_t i = 1; i < x.size(); ++i)
        maior = std::max(maior, std::abs(x[i] - x[i - 1]));
    return maior;
}

float rms(const std::vector<float> &x) {
    double soma = 0.0;
    for (float v : x)
        soma += static_cast<double>(v) * v;
    return x.empty() ? 0.0f : static_cast<float>(std::sqrt(soma / static_cast<double>(x.size())));
}

constexpr int kFadeSamples = 9600; // 200 ms a 48 kHz

} // namespace

TEST_CASE("troca de música não tem silêncio maior que 200 ms nem salto grande entre amostras", "[F9.1]") {
    Mixer mixer;
    mixer.prepare(48000.0, 128);
    Router router;
    Contagem contagem;
    SceneLoader loader(mixer, router, biblioteca(), fabrica(contagem), 48000.0, 128);
    juce::String erro;

    REQUIRE(trocar(loader, musica("Musica 1", "G", "major", {firmware(1, "sinal-a")}), erro));
    const auto aquecimento = renderizar(mixer, 24000); // 0,5 s da música 1

    REQUIRE(trocar(loader, musica("Musica 2", "Bb", "minor", {firmware(1, "sinal-b")}), erro));
    const auto troca = renderizar(mixer, 24000); // 0,5 s começando na troca

    CHECK(maiorSilencio(troca) <= kFadeSamples);
    CHECK(rms(troca) > 0.05f);

    std::vector<float> continuo = aquecimento;
    continuo.insert(continuo.end(), troca.begin(), troca.end());
    // Seno de 0,25 a 250 Hz muda no máximo ~0,0082 por amostra; o crossfade não pode passar disso.
    CHECK(maiorSalto(continuo) < 0.02f);
}

TEST_CASE("pistas iguais não são recriadas nem cortadas", "[F9.1]") {
    Mixer mixer;
    mixer.prepare(48000.0, 128);
    Router router;
    Contagem contagem;
    SceneLoader loader(mixer, router, biblioteca(), fabrica(contagem), 48000.0, 128);
    juce::String erro;

    REQUIRE(trocar(loader, musica("A", "G", "major", {firmware(1, "sinal-a")}), erro));
    renderizar(mixer, 9600);
    Track *firmwareAntes = loader.track(1);
    REQUIRE(firmwareAntes != nullptr);
    const int criadasAntes = contagem.criadas.load();

    SongTrack mesma = firmware(1, "sinal-a");
    mesma.volume = 0.8f;
    REQUIRE(trocar(loader, musica("B", "A", "major", {mesma}), erro));
    const auto transicao = renderizar(mixer, 9600);

    CHECK(loader.track(1) == firmwareAntes);
    CHECK(contagem.criadas.load() == criadasAntes);
    CHECK(mixer.volume(0) == Catch::Approx(0.8f));
    CHECK(maiorSilencio(transicao) <= kFadeSamples);
}

TEST_CASE("firmwares com estado global respeitam o limite de instâncias", "[F9.1]") {
    Mixer mixer;
    mixer.prepare(48000.0, 128);
    Router router;
    Contagem contagem;
    SceneLoader loader(mixer, router, biblioteca(), fabrica(contagem), 48000.0, 128);
    juce::String erro;

    REQUIRE(trocar(loader, musica("X0X", "C", "major", {firmware(1, "x0x")}), erro));
    const int criadas = contagem.criadas.load();
    REQUIRE(trocar(loader, musica("X0X mantido", "D", "major", {firmware(1, "x0x")}), erro));
    CHECK(contagem.criadas.load() == criadas);

    auto mudancaDeSlot = preparar(loader, musica("Mover", "D", "major", {firmware(2, "x0x")}), erro);
    CHECK(mudancaDeSlot == nullptr);
    CHECK(erro.contains("saindo no fade"));
    CHECK(contagem.criadas.load() == criadas);

    auto duplicado = preparar(
        loader, musica("Duplicado", "C", "major", {firmware(1, "snoop37"), firmware(2, "snoop37")}), erro);
    CHECK(duplicado == nullptr);
    CHECK(erro.contains("até 1"));

    auto erikDuasPistas = preparar(
        loader, musica("Erik duplo", "C", "major", {firmware(1, "erik37"), firmware(2, "erik37")}), erro);
    REQUIRE(erikDuasPistas != nullptr);
    CHECK(erro.isEmpty());
}

TEST_CASE("tom, modo, BPM, timbres, volumes e roteamento são restaurados", "[F9.1]") {
    Mixer mixer;
    mixer.prepare(48000.0, 128);
    Router router;
    Contagem contagem;
    SceneLoader loader(mixer, router, biblioteca(), fabrica(contagem), 48000.0, 128);
    loader.setDevices({{"amw-p49-v2", 0}, {"m-vave-smk37-pro", 1}});
    juce::String erro;

    SongTrack fw = firmware(1, "sinal-a");
    fw.volume = 0.8f;
    REQUIRE(trocar(loader, musica("Musica 1", "G", "minor", {fw}, "roteamento-padrao.json"), erro));
    renderizar(mixer, 9600);

    const auto estado = loader.state();
    CHECK(estado.name == "Musica 1");
    CHECK(estado.tonic == 7);
    CHECK(estado.minor);
    CHECK(estado.bpm == Catch::Approx(72.0));
    CHECK(mixer.volume(0) == Catch::Approx(0.8f));

    // O roteamento da música: nota 40 do P49 (zona 36..47) vai para a pista 6.
    ControlEvent nota{};
    nota.device = 0;
    nota.kind = ControlKind::Key;
    nota.note = 40;
    nota.channel = 1;
    nota.value = 0.8f;
    RoutedEvent saida[Router::kMaxOutputs];
    REQUIRE(router.route(nota, saida, Router::kMaxOutputs) == 1);
    CHECK(saida[0].track == 6);

    // Trocar para uma música sem roteamento tira o roteamento anterior. A nota ainda presa sai
    // para a pista de antes (sem nota presa); a nota nova não sai para lugar nenhum.
    REQUIRE(trocar(loader, musica("Musica 2", "C", "major", {firmware(1, "sinal-b")}), erro));
    ControlEvent soltar = nota;
    soltar.value = 0.0f;
    REQUIRE(router.route(soltar, saida, Router::kMaxOutputs) == 1);
    CHECK(saida[0].track == 6);
    CHECK(router.route(nota, saida, Router::kMaxOutputs) == 0);
    CHECK(loader.state().tonic == 0);
    CHECK_FALSE(loader.state().minor);
}

TEST_CASE("objetos substituídos só são destruídos depois que o áudio os solta", "[F9.1]") {
    Mixer mixer;
    mixer.prepare(48000.0, 128);
    Router router;
    Contagem contagem;
    SceneLoader loader(mixer, router, biblioteca(), fabrica(contagem), 48000.0, 128);
    juce::String erro;

    REQUIRE(trocar(loader, musica("Musica 1", "G", "major", {firmware(1, "sinal-a")}), erro));
    renderizar(mixer, kFadeSamples); // o fade de entrada termina antes da próxima troca

    REQUIRE(trocar(loader, musica("Musica 2", "G", "major", {firmware(1, "sinal-b")}), erro));
    CHECK(contagem.destruidas.load() == 0);

    // Com o fade em curso, a troca seguinte é recusada. A pista preparada para ela é descartada na hora
    // (é a única destruída até aqui); a pista antiga do slot continua viva.
    CHECK_FALSE(trocar(loader, musica("Musica 3", "G", "major", {firmware(1, "sinal-c")}), erro));
    CHECK(erro.contains("andamento"));
    CHECK(contagem.destruidas.load() == 1);
    renderizar(mixer, 4800);
    loader.collectRetired();
    CHECK(contagem.destruidas.load() == 1);

    // Fim do fade: o áudio soltou a pista antiga e a coleta pode destruí-la.
    renderizar(mixer, kFadeSamples);
    loader.collectRetired();
    CHECK(contagem.destruidas.load() == 2);
    CHECK(contagem.criadas.load() == 3);

    REQUIRE(trocar(loader, musica("Musica 3", "G", "major", {firmware(1, "sinal-c")}), erro));
    renderizar(mixer, kFadeSamples + 4800);
    loader.collectRetired();
    CHECK(contagem.destruidas.load() == 3);
    CHECK(contagem.criadas.load() == 4);
}

TEST_CASE("SceneLoader ignora pistas legadas de áudio", "[F9.1]") {
    Mixer mixer;
    mixer.prepare(48000.0, 128);
    Router router;
    Contagem contagem;
    SceneLoader loader(mixer, router, biblioteca(), fabrica(contagem), 48000.0, 128);
    juce::String erro;

    REQUIRE(trocar(loader, musica("Musica 1", "G", "major", {firmware(1, "sinal-a")}), erro));
    Track *atual = loader.track(1);
    SongTrack legada;
    legada.slot = 6;
    legada.type = "pads";
    REQUIRE(trocar(loader, musica("Musica 2", "G", "major", {firmware(1, "sinal-a"), legada}), erro));
    CHECK(loader.track(1) == atual);
    CHECK(loader.track(6) == nullptr);
    CHECK(loader.state().name == "Musica 2");
}
