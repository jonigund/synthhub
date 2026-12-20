#include "ui/IntroAnimation.h"
#include "ui/Brand.h"
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cmath>
#include <cstdio>
using cartucho::ui::IntroAnimation;

#if JUCE_LINUX
namespace juce::detail {
bool dispatchNextMessageOnSystemQueue(bool returnIfNoPendingMessages);
}
#endif

namespace {
struct Page final : juce::Component {
    Page() { setSize(1280, 800); }
    void paint(juce::Graphics &g) override { g.fillAll(juce::Colour(0xff204020)); }
};
juce::Image frame(IntroAnimation &intro) {
    return intro.createComponentSnapshot(intro.getLocalBounds(), true, 1.0f);
}
void advanceTo(IntroAnimation &intro, double seconds) {
    while (intro.position() < seconds - 1e-6)
        intro.advance(std::min(1.0 / 60.0, seconds - intro.position()));
}
double distance(juce::Colour a, juce::Colour b) {
    return std::abs(a.getRed() - b.getRed()) + std::abs(a.getGreen() - b.getGreen()) +
           std::abs(a.getBlue() - b.getBlue());
}
} // namespace

TEST_CASE("Abertura: a esfera assenta igual ao ícone e a íris mostra a tela do app", "[ui][intro]") {
    Page page;
    IntroAnimation intro(page, nullptr);
    page.addAndMakeVisible(intro);
    intro.setBounds(page.getLocalBounds());
    advanceTo(intro, IntroAnimation::kOpening - 0.02);
    const auto still = frame(intro);
    // Cores do ícone amostradas no interior das faixas, longe das bordas.
    const auto icon = cartucho::ui::brand::appIcon();
    const float unit = 800.0f * 0.19f / 356.0f;
    int compared = 0, different = 0;
    for (int y = 60; y < 196; y += 4)
        for (int x = 60; x < 196; x += 4) {
            const float dx = (x + 0.5f) * 4.0f - 512.0f, dy = (y + 0.5f) * 4.0f - 512.0f;
            if (std::hypot(dx, dy) > 330.0f)
                continue;
            const auto painted = still.getPixelAt(juce::roundToInt(640.0f + dx * unit - 0.5f),
                                                  juce::roundToInt(352.0f + dy * unit - 0.5f));
            ++compared;
            different += distance(painted, icon.getPixelAt(x, y)) > 60.0;
        }
    CHECK(compared > 500);
    CHECK(different < compared / 12); // só o serrilhado das linhas
    // Antes da íris nada do app aparece; perto do fim ele ocupa a tela.
    CHECK(still.getPixelAt(5, 5) != juce::Colour(0xff204020));
    advanceTo(intro, IntroAnimation::kDuration - 0.005);
    const auto last = frame(intro);
    CHECK(last.getPixelAt(640, 352) == juce::Colour(0xff204020));
    CHECK(last.getPixelAt(300, 600) == juce::Colour(0xff204020));
}

TEST_CASE("Abertura: termina uma vez só, e um clique pula para a íris", "[ui][intro]") {
    juce::MessageManager::getInstance(); // cria a fila de mensagens
    Page page;
    int finished = 0;
    IntroAnimation intro(page, [&] { ++finished; });
    page.addAndMakeVisible(intro);
    intro.setBounds(page.getLocalBounds());
    intro.advance(0.2);
    intro.skip();
    CHECK(intro.position() == IntroAnimation::kOpening);
    intro.advance(0.3);
    intro.skip(); // já abrindo: não volta
    CHECK(intro.position() > IntroAnimation::kOpening);
    for (int i = 0; i < 100; ++i)
        intro.advance(1.0 / 60.0);
#if JUCE_LINUX
    for (int i = 0; i < 128 && juce::detail::dispatchNextMessageOnSystemQueue(true); ++i) {
    }
    CHECK(finished == 1);
#endif
}

TEST_CASE("Abertura: ondas contínuas e dentro da faixa", "[ui][intro]") {
    for (int i = 0; i < 4; ++i) {
        float before = IntroAnimation::wave(i, 0.0f);
        for (int n = 1; n <= 4000; ++n) {
            const float now = IntroAnimation::wave(i, static_cast<float>(n) / 2000.0f);
            CHECK(std::abs(now) <= 1.0001f);
            CHECK(std::abs(now - before) < 0.02f);
            before = now;
        }
    }
}

// Sonda: quadros da abertura em PNG (INTRO_QUADROS=pasta) e quanto custa desenhar cada um.
TEST_CASE("Sonda: quadros da abertura", "[.intro-quadros]") {
    const juce::File folder(juce::SystemStats::getEnvironmentVariable("INTRO_QUADROS", "."));
    const int w = juce::SystemStats::getEnvironmentVariable("INTRO_L", "1280").getIntValue(),
              h = juce::SystemStats::getEnvironmentVariable("INTRO_A", "800").getIntValue();
    Page page;
    page.setSize(w, h);
    IntroAnimation intro(page, nullptr);
    page.addAndMakeVisible(intro);
    intro.setBounds(page.getLocalBounds());
    double worst = 0, sum = 0;
    int frames = 0;
    for (double t = 0.0; t < IntroAnimation::kDuration; t += 1.0 / 60.0) {
        const auto start = std::chrono::steady_clock::now();
        const auto image = frame(intro);
        const double ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        worst = std::max(worst, ms);
        sum += ms;
        if (frames++ % 6 == 2) {
            juce::FileOutputStream out(
                folder.getChildFile("q" + juce::String(frames).paddedLeft('0', 3) + ".png"));
            juce::PNGImageFormat().writeImageToStream(image, out);
        }
        intro.advance(1.0 / 60.0);
    }
    std::printf("abertura: %.1f ms por quadro, pior %.1f ms\n", sum / frames, worst);
}
