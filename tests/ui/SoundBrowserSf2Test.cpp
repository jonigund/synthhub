#include "app/AppController.h"
#include "ui/SoundBrowser.h"
#include <catch2/catch_test_macros.hpp>

namespace {
using Bytes = std::vector<uint8_t>;
void put16(Bytes &data, uint16_t value) {
    data.push_back(static_cast<uint8_t>(value));
    data.push_back(static_cast<uint8_t>(value >> 8));
}
void put32(Bytes &data, uint32_t value) {
    for (int i = 0; i < 4; ++i)
        data.push_back(static_cast<uint8_t>(value >> (i * 8)));
}
void tag(Bytes &data, const char *value) { data.insert(data.end(), value, value + 4); }
void chunk(Bytes &data, const char *id, const Bytes &body) {
    tag(data, id);
    put32(data, static_cast<uint32_t>(body.size()));
    data.insert(data.end(), body.begin(), body.end());
    if ((body.size() & 1u) != 0)
        data.push_back(0);
}
Bytes record(const char *name, size_t size) {
    Bytes data(size, 0);
    for (size_t i = 0; i < size && name[i] != 0; ++i)
        data[i] = static_cast<uint8_t>(name[i]);
    return data;
}
Bytes list(const char *type, const Bytes &body) {
    Bytes data;
    tag(data, type);
    data.insert(data.end(), body.begin(), body.end());
    return data;
}
Bytes syntheticSf2() {
    Bytes info;
    chunk(info, "ifil", Bytes{2, 0, 1, 0});
    chunk(info, "INAM", Bytes{'T', 'e', 's', 't', 0});
    Bytes sdta;
    chunk(sdta, "smpl", Bytes{0, 0, 0xff, 0x1f, 0, 0xe0, 0, 0});
    chunk(sdta, "sm24", Bytes{0, 0, 0, 0});
    Bytes pdta, phdr;
    for (int program = 0; program < 2; ++program) {
        auto preset = record(program == 0 ? "Piano" : "Bright Piano", 20);
        phdr.insert(phdr.end(), preset.begin(), preset.end());
        put16(phdr, static_cast<uint16_t>(program));
        put16(phdr, 0);
        put16(phdr, static_cast<uint16_t>(program));
        put32(phdr, 0);
        put32(phdr, 0);
        put32(phdr, 0);
    }
    auto eop = record("EOP", 20);
    put16(eop, 0);
    put16(eop, 0);
    put16(eop, 2);
    put32(eop, 0);
    put32(eop, 0);
    put32(eop, 0);
    phdr.insert(phdr.end(), eop.begin(), eop.end());
    chunk(pdta, "phdr", phdr);
    Bytes pbag;
    for (uint16_t i = 0; i < 2; ++i) {
        put16(pbag, i);
        put16(pbag, 0);
    }
    put16(pbag, 2);
    put16(pbag, 0);
    chunk(pdta, "pbag", pbag);
    chunk(pdta, "pmod", Bytes(10, 0));
    Bytes pgen;
    for (int i = 0; i < 2; ++i) {
        put16(pgen, 41);
        put16(pgen, 0);
    }
    put16(pgen, 0);
    put16(pgen, 0);
    chunk(pdta, "pgen", pgen);
    Bytes inst = record("Piano", 20);
    put16(inst, 0);
    auto eoi = record("EOI", 20);
    put16(eoi, 1);
    inst.insert(inst.end(), eoi.begin(), eoi.end());
    chunk(pdta, "inst", inst);
    Bytes ibag;
    put16(ibag, 0);
    put16(ibag, 0);
    put16(ibag, 2);
    put16(ibag, 0);
    chunk(pdta, "ibag", ibag);
    chunk(pdta, "imod", Bytes(10, 0));
    Bytes igen;
    put16(igen, 53);
    put16(igen, 0);
    put16(igen, 54);
    put16(igen, 1);
    put16(igen, 0);
    put16(igen, 0);
    chunk(pdta, "igen", igen);
    Bytes shdr = record("sample", 20);
    put32(shdr, 0);
    put32(shdr, 4);
    put32(shdr, 0);
    put32(shdr, 4);
    put32(shdr, 44100);
    shdr.push_back(60);
    shdr.push_back(0);
    put16(shdr, 0);
    put16(shdr, 1);
    auto eos = record("EOS", 20);
    for (int i = 0; i < 4; ++i)
        put32(eos, 0);
    put32(eos, 44100);
    eos.push_back(0);
    eos.push_back(0);
    put16(eos, 0);
    put16(eos, 1);
    shdr.insert(shdr.end(), eos.begin(), eos.end());
    chunk(pdta, "shdr", shdr);
    Bytes body;
    auto infoList = list("INFO", info), sampleList = list("sdta", sdta), presetList = list("pdta", pdta);
    chunk(body, "LIST", infoList);
    chunk(body, "LIST", sampleList);
    chunk(body, "LIST", presetList);
    Bytes riff;
    tag(riff, "RIFF");
    put32(riff, static_cast<uint32_t>(body.size() + 4));
    tag(riff, "sfbk");
    riff.insert(riff.end(), body.begin(), body.end());
    return riff;
}
void renderBlocks(cartucho::AppController &controller, int count) {
    juce::AudioBuffer<float> audio(2, 256);
    for (int i = 0; i < count; ++i) {
        audio.clear();
        controller.render(audio);
    }
    controller.collectRetired();
}
} // namespace

TEST_CASE("SoundBrowser selects BIBLIOTECA preset from a generated SF2", "[UX][SF2][sons]") {
    juce::ScopedJuceInitialiser_GUI gui;
    auto folder = juce::File::createTempFile("biblioteca-browser");
    REQUIRE(folder.createDirectory());
    auto soundfonts = folder.getChildFile("soundfonts");
    REQUIRE(soundfonts.createDirectory());
    auto soundfont = soundfonts.getChildFile("Teste.sf2");
    auto bytes = syntheticSf2();
    REQUIRE(soundfont.replaceWithData(bytes.data(), bytes.size()));
    REQUIRE(soundfonts.getChildFile("last-selected.txt").replaceWithText("Teste.sf2"));

    {
        cartucho::AppController controller(folder, juce::File(CARTUCHO_SOURCE_DIR).getChildFile("assets"),
                                           [] { return cartucho::MidiHub::DeviceList{}; });
        renderBlocks(controller, 120);
        juce::String error;
        const bool switched = controller.setFirmware(1, "sf2player", error);
        INFO(error.toStdString());
        REQUIRE(switched);
        const auto deadline = juce::Time::getMillisecondCounter() + 5000;
        while (controller.soundCatalog().presets.size() != 2 &&
               static_cast<int32_t>(juce::Time::getMillisecondCounter() - deadline) < 0) {
            controller.tickUi();
            juce::Thread::sleep(10);
        }
        REQUIRE(controller.activeFirmwareId() == "sf2player");
        REQUIRE(controller.soundCatalog().presets.size() == 2);
        cartucho::ui::SoundBrowser browser(controller, folder, [] {});
        browser.setBounds(0, 0, 420, 700);
        REQUIRE(browser.visibleCount() == 2);
        CHECK(browser.visibleName(1) == "Bright Piano");
        browser.activateRow(1);
        renderBlocks(controller, 4);
        CHECK(controller.currentSound() == 1);
        CHECK(controller.soundCatalog().presets[1].source == "Teste");
    }
    folder.deleteRecursively();
}
