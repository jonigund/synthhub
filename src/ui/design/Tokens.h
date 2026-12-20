#pragma once

#include "../FirmwareMetadata.h"

namespace cartucho::ui::design {

// Independent palette for the redesigned stage UI. Existing screens keep Theme until migrated.
struct Tokens final {
    static const juce::Colour background, backgroundGlow, surface, surfaceRaised, surfaceHigh, border;
    static const juce::Colour text, textSecondary, textMuted, accent;
    static const juce::Colour sine, flow, triangle, saw, pulse, success, warning;
    // Superfícies do painel (preto fosco de sintetizador) e acentos. Os nomes antigos foram mantidos para não
    // espalhar mudanças: graphite = fundo mais fundo, aluminiumDark = chapa do painel, aluminium = face das
    // teclas e tampas, chrome = serigrafia creme.
    static const juce::Colour graphite, graphiteMid, graphiteLight, aluminium, aluminiumDark, chrome,
        displayGlass;
    static const juce::Colour led, ledDim, woodDark, woodLight, silk;

    enum class Density { Compact, Comfortable, Large };
    static Density densityForScale(float scale) noexcept;
    static float scaleFor(float displayScale) noexcept;
    static int space(int step, float displayScale = 1.0f) noexcept;
    static float radius(int level, float displayScale = 1.0f) noexcept;
    static float font(float base, float displayScale = 1.0f) noexcept;
    static int minimumTouch(float displayScale, bool mobile) noexcept;
    static juce::Font titleFont(float height, int weight = 700);
    static juce::Font bodyFont(float height, int weight = 400);
    static juce::Font valueFont(float height, int weight = 500);
    static juce::Colour firmware(const juce::String &id);
    static juce::Colour track(int index);

    // Primitivas de desenho. As texturas (grão do painel, veios da madeira) são procedurais, criadas uma
    // única vez e reaproveitadas, para não alocar em cada repaint. drawPanel: chapa preta fosca com pintura
    // eletrostática (grão fino), luz vinda de cima. cornerRadius > 0 recorta a chapa no raio da borda.
    static void drawPanel(juce::Graphics &, juce::Rectangle<float>, juce::Colour tint = aluminiumDark,
                          float cornerRadius = 0.0f);
    // Lateral de madeira (nogueira), como nos sintetizadores clássicos.
    static void drawWood(juce::Graphics &, juce::Rectangle<float>, float cornerRadius = 6.0f);
    // Moldura serigrafada de seção: linha fina creme com o título "furando" a linha de cima.
    static void drawSection(juce::Graphics &, juce::Rectangle<float>, const juce::String &title,
                            float cornerRadius = 10.0f);
    // Tecla de borracha/plástico (botões, seletores): face com luz de cima e sombra embaixo.
    static void drawKey(juce::Graphics &, juce::Rectangle<float>, float cornerRadius, bool pressed,
                        juce::Colour face = graphiteMid);
    static void drawBevel(juce::Graphics &, juce::Rectangle<float>, float radius);
    static void drawScrew(juce::Graphics &, juce::Point<float>, float radius = 3.0f);
    static void drawLedGlow(juce::Graphics &, juce::Point<float>, float radius, juce::Colour,
                            float alpha = .45f);
    static void drawBacklitText(juce::Graphics &, const juce::String &, juce::Rectangle<float>, juce::Font,
                                juce::Colour, juce::Justification = juce::Justification::centred);
    static void recordPaintDuration(double milliseconds) noexcept;
    static double takePaintDuration() noexcept;
};

class PaintMeasurement final {
  public:
    explicit PaintMeasurement(const char *component) noexcept;
    ~PaintMeasurement() noexcept;

  private:
    double startedAt_;
    const char *component_;
};

} // namespace cartucho::ui::design
