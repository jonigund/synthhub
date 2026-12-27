#include "audio/Mixer.h"
#include "firmware/FirmwareRegistry.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace cartucho;

namespace {
class ConstantTrack final : public Track {
  public:
    explicit ConstantTrack(float value) : value_(value) {}
    TrackType type() const override { return TrackType::Firmware; }
    void prepare(double, int) override {}
    void handle(const ControlEvent &) override {}
    void process(juce::AudioBuffer<float> &buffer) override {
        for (int c = 0; c < buffer.getNumChannels(); ++c)
            for (int i = 0; i < buffer.getNumSamples(); ++i)
                buffer.addSample(c, i, value_);
    }
    void allNotesOff() override {}
    juce::var saveState() const override { return {}; }
    void loadState(const juce::var &) override {}

  private:
    float value_;
};

class PersistModule final : public FirmwareModule {
  public:
    FirmwareInfo info() const override { return {"persist-test", "Persistência", "1", "MIT", 48000}; }
    void init(VirtualBoard &, FlashStore &flash) override {
        uint32_t value = 0;
        if (flash.load(0, &value, sizeof(value)) != sizeof(value)) {
            value = 0x37ca7c40;
            flash.save(0, &value, sizeof(value));
        }
        restored = value;
    }
    void processBlock(float *, float *, int) override {}
    void tickUi() override {}
    uint32_t restored = 0;
};
} // namespace

TEST_CASE("FirmwareRegistry cria o Snoop37 e mantém o registro do arquivo estático", "[F3.3]") {
    const auto ids = FirmwareRegistry::instance().ids();
    CHECK(ids.contains("snoop37"));
    CHECK_FALSE(ids.contains("erik37")); // saiu do projeto em 2026-12
    auto module = FirmwareRegistry::instance().create("snoop37");
    REQUIRE(module != nullptr);
    CHECK(module->info().id == "snoop37");
}

TEST_CASE("troca de pista firmware em 20 ms não salta acima de 0,1", "[F3.3]") {
    Mixer mixer;
    mixer.prepare(48000, 128);
    ConstantTrack oldTrack(0.2f), newTrack(0.8f);
    oldTrack.prepare(48000, 128);
    newTrack.prepare(48000, 128);
    mixer.setTrack(0, &oldTrack);
    juce::AudioBuffer<float> buffer(2, 128);
    for (int i = 0; i < 8; ++i) {
        buffer.clear();
        mixer.process(buffer);
    }
    REQUIRE(mixer.beginTrackSwap(0, &newTrack, 0.02f));
    float previous = 0.2f, maxJump = 0;
    for (int block = 0; block < 9; ++block) {
        buffer.clear();
        mixer.process(buffer);
        for (int i = 0; i < buffer.getNumSamples(); ++i) {
            const float sample = buffer.getSample(0, i);
            maxJump = std::max(maxJump, std::abs(sample - previous));
            previous = sample;
        }
    }
    CHECK(maxJump <= 0.1f);
    CHECK(mixer.takeRetired(0) == &oldTrack);
}

TEST_CASE("reboot restaura estado persistido pelo firmware", "[F3.3]") {
    const auto file = juce::File::createTempFile("firmware-flash");
    {
        FlashStore flash(file);
        PersistModule module;
        VirtualBoard board;
        module.init(board, flash);
        CHECK(module.restored == 0x37ca7c40);
        REQUIRE(flash.flush());
    }
    {
        FlashStore flash(file);
        PersistModule rebooted;
        VirtualBoard board;
        rebooted.init(board, flash);
        CHECK(rebooted.restored == 0x37ca7c40);
    }
    file.deleteFile();
}
