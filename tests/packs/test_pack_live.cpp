// Modo Live com firmwares instalados como pacote (ABI 1.2).
#include "app/AppController.h"
#include "firmware/FirmwareRegistry.h"
#include "firmware/erik37/Erik37ModuleCopies.h"
#include "firmware/fmini1/Fmini1Module.h"
#include "firmware/skiff/SkiffModule.h"
#include "firmware/smksynth/SmksynthModule.h"
#include "firmware/snoop37/Snoop37Module.h"
#include "firmware/x0x/X0XModule.h"
#include "firmware/zen1/Zen1Module.h"
#ifdef SHFW_SMKTRON_PATH
#include "firmware/smktron/SmktronModule.h"
#endif
#include "pack_state.h"
#include "packs/PackManager.h"

using namespace cartucho;

TEST_CASE("Erik37 em pacote guarda o som de agora como o embutido", "[packs][live]") {
    compareState<Erik37CopyB>(SHFW_ERIK37_PATH);
}
TEST_CASE("FMini-1 em pacote guarda o som de agora como o embutido", "[packs][live]") {
    compareState<Fmini1Module>(SHFW_FMINI1_PATH);
}
TEST_CASE("SMKSYNTH em pacote guarda o som de agora como o embutido", "[packs][live]") {
    compareState<SmksynthModule>(SHFW_SMKSYNTH_PATH);
}
#ifdef SHFW_SMKTRON_PATH
TEST_CASE("SMKTRON em pacote guarda o som de agora como o embutido", "[packs][live]") {
    compareState<SmktronModule>(SHFW_SMKTRON_PATH);
}
#endif
TEST_CASE("Skiff em pacote guarda o som de agora como o embutido", "[packs][live]") {
    compareState<SkiffModule>(SHFW_SKIFF_PATH);
}
TEST_CASE("Snoop37 em pacote guarda o som de agora como o embutido", "[packs][live]") {
    compareState<Snoop37Module>(SHFW_SNOOP37_PATH);
}
TEST_CASE("X0X em pacote guarda o som de agora como o embutido", "[packs][live]") {
    compareState<X0XModule>(SHFW_X0X_PATH);
}
TEST_CASE("ZEN-1 em pacote guarda o som de agora como o embutido", "[packs][live]") {
    compareState<Zen1Module>(SHFW_ZEN1_PATH);
}

namespace {
struct Ober {
    std::unique_ptr<PackFirmwareModule> module;
    VirtualBoard board;
    FlashStore flash;
    explicit Ober(const juce::String &library, const FlashStore *image = nullptr) {
        juce::String error;
        module = PackFirmwareModule::load(library.toStdString(), error);
        INFO(error);
        REQUIRE(module);
        if (image != nullptr)
            flash.copyFrom(*image);
        module->init(board, flash);
    }
    std::vector<float> run(int blocks) {
        std::vector<float> out;
        float left[256], right[256];
        for (int i = 0; i < blocks; ++i) {
            module->processBlock(left, right, 256);
            module->tickUi();
            out.insert(out.end(), left, left + 256);
        }
        return out;
    }
    void edit() {
        for (int k = 0; k < 4; ++k)
            for (int step = 0; step < 6; ++step) {
                board.setKnob(k, k % 2 == 0 ? 1.0f : -1.0f, true);
                run(8);
                board.setKnob(k, 0.0f, true);
                run(2);
            }
    }
    std::vector<float> note() {
        board.setKey(17, 0.8f);
        auto out = run(150);
        board.setKey(17, 0.0f);
        const auto tail = run(150);
        out.insert(out.end(), tail.begin(), tail.end());
        return out;
    }
    juce::MemoryBlock state() {
        FlashStore out;
        out.copyFrom(flash);
        REQUIRE(module->storeState(out));
        return out.image();
    }
};
} // namespace

TEST_CASE("OberVave em pacote guarda o som de agora e volta a ele", "[packs][live]") {
    // Duas cópias da biblioteca: estado estático separado, para comparar com uma sessão que não gravou.
    const auto copy = juce::File::createTempFile(".so");
    REQUIRE(juce::File(SHFW_OBERVAVE_PATH).copyFileTo(copy));
    juce::MemoryBlock factory, edited;
    std::vector<float> factoryNote;
    {
        Ober fresh(SHFW_OBERVAVE_PATH);
        fresh.run(60);
        factory = fresh.state();
        factoryNote = fresh.note();
    }
    {
        Ober stored(SHFW_OBERVAVE_PATH), untouched(copy.getFullPathName());
        stored.edit();
        untouched.edit();
        stored.board.setKey(12, 0.7f);
        untouched.board.setKey(12, 0.7f);
        CHECK(stored.run(40) == untouched.run(40));
        const auto own = stored.flash.image();
        edited = stored.state();
        CHECK(stored.flash.image() == own);
        CHECK(stored.run(400) == untouched.run(400)); // gravar não muda o que soa
        stored.board.setKey(12, 0.0f);
        untouched.board.setKey(12, 0.0f);
        stored.run(900); // os salvamentos do próprio firmware continuam iguais
        untouched.run(900);
        CHECK(stored.flash.image() == untouched.flash.image());
    }
    CHECK(edited != factory);
    FlashStore image;
    REQUIRE(image.loadImage(edited.getData(), edited.getSize()));
    std::vector<float> first;
    for (int again = 0; again < 2; ++again) {
        Ober back(SHFW_OBERVAVE_PATH, &image);
        back.run(60);
        CHECK(back.state() == edited); // tudo o que foi gravado voltou
        const auto note = back.note();
        if (again == 0)
            first = note;
        else
            CHECK(note == first);
    }
    CHECK(first != factoryNote);
    copy.deleteFile();
}

TEST_CASE("Pacote anterior à ABI 1.2 toca, mas avisa que não guarda o som", "[packs][live]") {
    juce::String error;
    auto module = PackFirmwareModule::load(SHFW_OLD_PACK_PATH, error);
    INFO(error);
    REQUIRE(module);
    VirtualBoard board;
    FlashStore flash, state;
    module->init(board, flash);
    float left[64]{}, right[64]{};
    module->processBlock(left, right, 64);
    CHECK(left[63] == 0.25f);
    CHECK_FALSE(module->storesState());
    CHECK_FALSE(module->storeState(state));
}

TEST_CASE("Modo Live no app troca entre firmwares instalados como pacote", "[packs][app][live]") {
    const auto folder = juce::File::createTempFile("shfw-live");
    REQUIRE(folder.createDirectory());
    packs::SecretSeed seed{};
    seed.fill(9);
    const packs::VerifyOptions options{
        {{"teste", packs::publicKeyFor(seed)}}, packs::currentPlatform(), "1.0", {"atelier"}};
    auto manager = std::make_shared<packs::PackManager>(folder.getChildFile("packs"), options);
    const std::pair<const char *, const char *> entries[] = {
        {"obervave", SHFW_OBERVAVE_PATH}, {"skiff", SHFW_SKIFF_PATH}, {"antigo", SHFW_OLD_PACK_PATH}};
    auto &registry = FirmwareRegistry::instance();
    registry.remove("skiff");
    registry.remove("obervave");
    for (const auto &[id, path] : entries) {
        packs::Manifest m;
        m.id = id;
        m.name = id;
        m.version = "1.0";
        m.license = "GPL-3.0-only";
        m.platform = packs::currentPlatform();
        m.keyId = "teste";
        m.library = "lib/fw.so";
        m.abiMajor = SHFW_ABI_MAJOR;
        m.maxInstances = 2;
        juce::MemoryBlock library;
        REQUIRE(juce::File(path).loadFileAsData(library));
        const auto file = folder.getChildFile(juce::String(id) + ".shfw");
        REQUIRE(packs::writePack(m, {{"lib/fw.so", library}}, seed, file).wasOk());
        const auto installed = manager->install(file);
        INFO(installed.getErrorMessage());
        REQUIRE(installed.wasOk());
    }
    { // Um pacote instalado antes de o firmware passar a vir no app: o embutido vale, e o pacote é ignorado.
        auto embedded = options;
        embedded.builtinIds.add("obervave");
        const auto later = packs::PackManager(folder.getChildFile("packs"), embedded).installed();
        CHECK(later.size() == 2);
        CHECK(std::none_of(later.begin(), later.end(), [](const auto &m) { return m.id == "obervave"; }));
    }
    REQUIRE(packs::registerInstalled(manager).size() == 3);
    const auto data = folder.getChildFile("dados"); // ainda não existe: o app cria, e não usa a do usuário
    {
        AppController app(data, juce::File(CARTUCHO_SOURCE_DIR).getChildFile("assets"),
                          [] { return MidiHub::DeviceList{}; });
        juce::AudioBuffer<float> buffer(2, 256);
        std::vector<float> heard;
        const auto run = [&](int blocks) {
            heard.clear();
            for (int i = 0; i < blocks; ++i) {
                buffer.clear();
                app.render(buffer);
                heard.insert(heard.end(), buffer.getReadPointer(0), buffer.getReadPointer(0) + 256);
                app.tickUi();
            }
        };
        const auto open = [&](const char *id) {
            juce::String error;
            bool ok = false;
            for (int i = 0; i < 60 && !ok; ++i) {
                ok = app.setFirmware(1, id, error);
                run(40);
            }
            INFO(error);
            REQUIRE(ok);
            REQUIRE(app.activeFirmwareId() == id);
        };
        auto &live = app.live();
        run(20);
        for (const char *id : {"obervave", "skiff"}) {
            open(id);
            for (int k = 0; k < 3; ++k)
                live.control(ControlKind::Knob, k, 3.0f, true);
            run(60);
            const auto result = live.store(0, juce::String(id) == "skiff" ? 1 : 0, {}, false);
            INFO(result.getErrorMessage());
            REQUIRE(result.wasOk());
        }
        REQUIRE(data.getChildFile("live/grade.json").existsAsFile());
        open("antigo");
        const auto refused = live.store(0, 2, {}, false);
        CHECK(refused.failed());
        CHECK(refused.getErrorMessage().contains("Instale de novo"));
        open("atelier");
        REQUIRE(live.store(0, 3, {}, false).wasOk());

        live.setActive(true);
        const auto play = [&](int option) {
            live.selectOption(option);
            for (int i = 0; i < 4000 && live.status().loading; ++i) {
                run(1);
                juce::Thread::sleep(1);
            }
            REQUIRE_FALSE(live.status().loading);
            CHECK(live.status().error.isEmpty());
            REQUIRE(live.status().playingOption == option);
            run(1000);
            live.control(ControlKind::Key, 12, 0.8f, false);
            run(80);
            live.control(ControlKind::Key, 12, 0.0f, false);
            return heard;
        };
        std::vector<float> before[2];
        for (const int option : {0, 1})
            before[option] = play(option);
        play(3);
        for (const int option : {1, 0}) {
            const auto after = play(option);
            INFO("opção " << option);
            CHECK(after == before[option]);
            float peak = 0.0f;
            for (const float s : after)
                peak = std::max(peak, std::abs(s));
            CHECK(peak > 0.005f);
        }
        live.setActive(false);
        run(1200);
        CHECK(app.activeFirmwareId() == "atelier");
    }
    for (const char *id : {"obervave", "skiff", "antigo"}) {
        registry.remove(id);
        CHECK(manager->remove(id).wasOk()); // nenhuma instância ficou presa
    }
    registry.add("skiff", [] { return std::make_unique<SkiffModule>(); });
    folder.deleteRecursively();
}
