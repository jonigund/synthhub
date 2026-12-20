#include "AboutScreen.h"

#include "Layout.h"
#include "Theme.h"
#include "design/Tokens.h"

#include <cmath>

// Definida pela opção CMake CARTUCHO_SOURCE_URL.
#ifndef CARTUCHO_SOURCE_URL
#define CARTUCHO_SOURCE_URL ""
#endif

namespace cartucho::ui {

namespace {

juce::String utf8(const char *text) { return juce::String::fromUTF8(text); }
juce::String applicationVersion() {
    if (auto *app = juce::JUCEApplication::getInstance())
        return app->getApplicationVersion();
    return "0.4.0";
}

constexpr int kPadding = 16; // Theme::spacing[3]
constexpr int kGap = 12;     // Theme::spacing[2]
constexpr int kRuleHeight = 1;

// Lista gerada a partir de licencas/creditos.json, a mesma do Android, de licencas/LICENCAS.md e do site.
const std::vector<AboutEntry> kEntries{
#include "CreditosDados.inc"
};

juce::TextLayout layoutText(const juce::String &text, const juce::Font &font, juce::Colour colour,
                            int width) {
    juce::AttributedString s;
    s.setWordWrap(juce::AttributedString::WordWrap::byWord);
    s.append(text, font, colour);
    juce::TextLayout layout;
    layout.createLayout(s, static_cast<float>(juce::jmax(1, width)));
    return layout;
}

} // namespace

const std::vector<AboutEntry> &aboutEntries() { return kEntries; }

juce::String aboutSourceUrl() { return juce::String(CARTUCHO_SOURCE_URL); }

// Desenha, em ordem, cabeçalho, componentes e uma linha por bloco de texto.
class AboutScreen::Content final : public juce::Component {
  public:
    // Monta os blocos para a largura dada e devolve a altura total.
    int measure(int width, bool compact) {
        blocks_.clear();
        rules_.clear();
        cards_.clear();
        const int textWidth = width - 2 * kPadding;
        int y = kPadding;

        auto addText = [&](const juce::String &text, const juce::Font &font, juce::Colour colour) {
            if (text.isEmpty()) {
                return;
            }
            auto layout = layoutText(text, font, colour, textWidth);
            const int height = static_cast<int>(std::ceil(layout.getHeight()));
            blocks_.push_back({std::move(layout), y, height});
            y += height + 4;
        };

        if (compact) {
            addText(utf8("Sobre e licenças"), design::Tokens::titleFont(20.0f, 700), design::Tokens::text);
            addText(utf8("Synth Hub · versão ") + applicationVersion(), design::Tokens::bodyFont(14.0f),
                    design::Tokens::textSecondary);
            addText(utf8("Licença AGPL-3.0 · sem garantia · projeto independente"),
                    design::Tokens::bodyFont(12.0f), design::Tokens::textSecondary);
        } else {
            addText(utf8("SYNTH HUB · ") + applicationVersion(), design::Tokens::titleFont(19.0f, 700),
                    design::Tokens::text);
            addText(utf8("Licença AGPL-3.0 · sem garantia · projeto independente"),
                    design::Tokens::valueFont(11.0f), design::Tokens::textSecondary);
        }
        const juce::String source = aboutSourceUrl();
        if (source.isNotEmpty() && source != utf8("a definir"))
            addText(utf8("Código-fonte: ") + source, Theme::monoFont(13.0f), Theme::accent);
        addText(utf8("Você pode copiar, estudar e modificar este app sob a AGPL-3.0. Os textos completos das "
                     "licenças "
                     "acompanham o programa, em assets/licencas/textos.txt."),
                design::Tokens::bodyFont(12.0f), design::Tokens::textSecondary);
        y += kGap;
        rules_.push_back(y);
        y += kRuleHeight + kGap;

        for (const auto &entry : aboutEntries()) {
            const int cardTop = y;
            addText(entry.title, design::Tokens::titleFont(14.0f, 600), design::Tokens::text);
            addText(entry.version.isEmpty() ? entry.license : entry.version + utf8("  ·  ") + entry.license,
                    compact ? design::Tokens::bodyFont(12.0f) : design::Tokens::valueFont(10.0f),
                    design::Tokens::led);
            addText(entry.credits, design::Tokens::bodyFont(compact ? 12.0f : 11.0f, 400),
                    design::Tokens::textSecondary);
            cards_.push_back({8, cardTop - 8, width - 16, y - cardTop + 12});
            y += 6;
        }
        return y + kPadding;
    }

    void layoutFor(int width, bool compact) { setSize(width, measure(width, compact)); }

    void paint(juce::Graphics &g) override {
        design::Tokens::drawPanel(g, getLocalBounds().toFloat(), design::Tokens::aluminiumDark);
        for (const auto &card : cards_) {
            auto bounds = card.toFloat().reduced(0.5f);
            g.setColour(design::Tokens::graphite);
            g.fillRoundedRectangle(bounds, 5.0f);
            g.setColour(design::Tokens::chrome.withAlpha(.16f));
            g.drawRoundedRectangle(bounds, 5.0f, 1.0f);
        }
        for (const auto &block : blocks_) {
            block.layout.draw(g, juce::Rectangle<float>(static_cast<float>(kPadding),
                                                        static_cast<float>(block.y),
                                                        static_cast<float>(getWidth() - 2 * kPadding),
                                                        static_cast<float>(block.height)));
        }
        g.setColour(design::Tokens::chrome.withAlpha(.16f));
        for (int y : rules_) {
            g.fillRect(kPadding, y, getWidth() - 2 * kPadding, kRuleHeight);
        }
    }

  private:
    struct Block {
        juce::TextLayout layout;
        int y;
        int height;
    };
    std::vector<Block> blocks_;
    std::vector<int> rules_;
    std::vector<juce::Rectangle<int>> cards_;
};

AboutScreen::AboutScreen() : content_(new Content()) {
    viewport_.setScrollBarsShown(true, false);
    viewport_.setViewedComponent(content_, true); // o viewport passa a ser dono do Content
    addAndMakeVisible(viewport_);
}

AboutScreen::~AboutScreen() = default;

void AboutScreen::resized() {
    viewport_.setBounds(getLocalBounds());
    const bool compact = Layout::formFactorFor(getWidth(), getHeight()) != FormFactor::Desktop;
    content_->layoutFor(viewport_.getMaximumVisibleWidth(), compact);
}

void AboutScreen::paint(juce::Graphics &g) { g.fillAll(Theme::background); }

} // namespace cartucho::ui
