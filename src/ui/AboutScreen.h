#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <vector>

namespace cartucho::ui {

// Uma linha da tela Sobre: componente, versão, licença e créditos.
// A lista vem de licencas/creditos.json (scripts/gera_creditos.py).
struct AboutEntry {
    juce::String title;
    juce::String version;
    juce::String license;
    juce::String credits;
};

// Lista de componentes distribuídos com o app (Catch2 fica de fora: só roda nos testes).
const std::vector<AboutEntry> &aboutEntries();

// Endereço do código-fonte. Vem da opção CMake CARTUCHO_SOURCE_URL; o padrão é o repositório público.
juce::String aboutSourceUrl();

// Tela Sobre: lista rolável com o tema do app.
class AboutScreen final : public juce::Component {
  public:
    AboutScreen();
    ~AboutScreen() override;

    void resized() override;
    void paint(juce::Graphics &g) override;

  private:
    class Content;
    juce::Viewport viewport_;
    Content *content_ = nullptr; // dono: viewport_
};

} // namespace cartucho::ui
