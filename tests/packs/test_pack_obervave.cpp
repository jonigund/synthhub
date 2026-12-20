// O pacote do OberVave é conferido sozinho, sem comparar com o embutido (som, tela, determinismo entre
// instâncias).
#include "pack_drive.h"
#include "packs/PackFirmwareModule.h"
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstring>
#include <vector>

using namespace cartucho;

namespace {
struct Run {
    std::vector<float> audio;
    Framebuffer display;
    float peak = 0.0f;
    int clipped = 0, invalid = 0;
};
Run run(const juce::File &library, bool play) {
    juce::String error;
    auto module = PackFirmwareModule::load(library.getFullPathName().toStdString(), error);
    INFO(error);
    REQUIRE(module);
    CHECK(module->info().id == "obervave");
    VirtualBoard board;
    FlashStore flash;
    module->init(board, flash);
    Run out;
    float left[256], right[256];
    for (int block = 0; block < 3000; ++block) {
        if (play)
            drive(board, block);
        module->processBlock(left, right, 256);
        module->tickUi();
        for (float s : left) {
            out.invalid += !std::isfinite(s);
            out.clipped += std::abs(s) >= 0.999f;
            out.peak = std::max(out.peak, std::abs(s));
            out.audio.push_back(s);
        }
    }
    out.display = board.display();
    return out;
}
} // namespace

TEST_CASE("OberVave em pacote toca, desenha e é determinístico", "[packs]") {
    const juce::File library(SHFW_OBERVAVE_PATH);
    const auto copy = juce::File::createTempFile(".so"); // outra cópia = estado estático novo
    REQUIRE(library.copyFileTo(copy));
    const auto silent = run(library, false);
    CHECK(silent.peak < 0.001f);
    const auto copy2 = juce::File::createTempFile(".so");
    REQUIRE(library.copyFileTo(copy2));
    const auto first = run(copy, true);
    const auto second = run(copy2, true);
    CHECK(first.peak > 0.02f);
    CHECK(first.invalid == 0);
    CHECK(first.clipped == 0);
    CHECK(first.audio == second.audio);
    CHECK((first.display.pixels == second.display.pixels));
    int lit = 0;
    for (auto pixel : first.display.pixels)
        lit += pixel != first.display.pixels[0];
    CHECK(lit > 500); // a tela tem desenho, não é uma cor só
    copy.deleteFile();
    copy2.deleteFile();
}
