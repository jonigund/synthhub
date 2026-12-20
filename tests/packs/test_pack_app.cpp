#include "app/AppController.h"
#include "firmware/FirmwareRegistry.h"
// Cópia com estado estático próprio: não suja o Erik37Module comparado em test_pack_erik37.cpp.
#include "firmware/erik37/Erik37ModuleCopies.h"
#include "packs/PackManager.h"
#include "packs/shfw_abi.h"
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstring>

using namespace cartucho;

namespace {
// Atelier -> Erik37 (tocando) -> Atelier -> Erik37, com a saída completa gravada, inclusive os fades.
std::vector<float> session(const juce::File &folder) {
    std::vector<float> out;
    AppController controller(folder, juce::File(CARTUCHO_SOURCE_DIR).getChildFile("assets"),
                             [] { return MidiHub::DeviceList{}; });
    juce::AudioBuffer<float> buffer(2, 256);
    const auto render = [&](int blocks) {
        for (int i = 0; i < blocks; ++i) {
            buffer.clear();
            controller.render(buffer);
            for (int c = 0; c < 2; ++c)
                out.insert(out.end(), buffer.getReadPointer(c),
                           buffer.getReadPointer(c) + buffer.getNumSamples());
        }
        controller.collectRetired();
    };
    const auto note = [&](uint8_t status, uint8_t velocity) {
        RawMidi raw;
        raw.device = 0;
        raw.bytes = {status, 60, velocity};
        raw.size = 3;
        controller.renderRawMidi(raw);
    };
    render(40);
    for (const char *id : {"erik37", "atelier", "erik37", "atelier"}) {
        juce::String error;
        const bool loaded = controller.setFirmware(1, id, error);
        INFO(error);
        REQUIRE(loaded);
        render(20);
        CHECK(controller.state().tracks[0].origin == id);
        note(0x90, 110);
        render(60); // a próxima troca acontece com a nota soando
    }
    return out;
}
std::vector<float> sessionInNewFolder() {
    const auto folder = juce::File::createTempFile("shfw-app");
    REQUIRE(folder.createDirectory());
    auto out = session(folder);
    folder.deleteRecursively();
    return out;
}
} // namespace

TEST_CASE("No app, trocar para o Erik37 em pacote soa idêntico ao embutido", "[packs][app]") {
    auto &registry = FirmwareRegistry::instance();
    registry.remove("erik37");
    REQUIRE(registry.add("erik37", [] { return std::make_unique<Erik37CopyA>(); }));
    const auto embedded = sessionInNewFolder();
    REQUIRE(registry.remove("erik37"));

    const auto root = juce::File::createTempFile("shfw-instalados");
    packs::SecretSeed seed{};
    seed.fill(9);
    const packs::VerifyOptions options{
        {{"teste", packs::publicKeyFor(seed)}}, packs::currentPlatform(), "1.0", {"atelier"}};
    packs::Manifest m;
    m.id = "erik37";
    m.name = "Erik37";
    m.version = "1.3";
    m.license = "MPL-2.0";
    m.platform = packs::currentPlatform();
    m.keyId = "teste";
    m.library = "lib/fw.so";
    m.abiMajor = SHFW_ABI_MAJOR;
    m.maxInstances = 2;
    juce::MemoryBlock library;
    REQUIRE(juce::File(SHFW_ERIK37_PATH).loadFileAsData(library));
    REQUIRE(root.createDirectory());
    const auto file = root.getChildFile("erik37.shfw");
    REQUIRE(packs::writePack(m, {{"lib/fw.so", library}}, seed, file).wasOk());
    {
        auto manager = std::make_shared<packs::PackManager>(root.getChildFile("packs"), options);
        REQUIRE(manager->install(file).wasOk());
        REQUIRE(packs::registerInstalled(manager) == juce::StringArray{"erik37"});

        const auto packed = sessionInNewFolder();
        REQUIRE(packed.size() == embedded.size());
        CHECK(std::memcmp(packed.data(), embedded.data(), packed.size() * sizeof(float)) == 0);
        float peak = 0;
        for (float s : packed)
            peak = std::max(peak, std::abs(s));
        CHECK(peak > 0.01f);

        registry.remove("erik37");
        CHECK(manager->remove("erik37").wasOk()); // nenhuma instância ficou presa
    }
    root.deleteRecursively();
}
