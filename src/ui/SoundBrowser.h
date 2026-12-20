#pragma once

#include "../app/AppController.h"
#include <functional>
#include <juce_gui_basics/juce_gui_basics.h>
#include <memory>
#include <vector>

namespace cartucho::ui {

// Navegador de sons do firmware ativo (Atelier, BIBLIOTECA/SF2 e qualquer firmware com catálogo).
// Pensado primeiro para o celular: tocar numa linha já carrega o timbre e ele toca no teclado; estrela
// favorita; segurar abre o menu (favoritar, empilhar como camada). Busca, chips de filtro (Todos, Favoritos,
// Recentes e categorias) e ‹ › para o timbre anterior/seguinte. Favoritos e recentes ficam salvos por
// firmware. No desktop é um painel lateral (a esquerda da tela continua tocável); no celular, uma folha
// inferior.
class SoundBrowser final : public juce::Component, private juce::Timer {
  public:
    SoundBrowser(AppController &controller, juce::File appFolder, std::function<void()> close);
    ~SoundBrowser() override;
    void paint(juce::Graphics &) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress &) override;
    // Área que o navegador ocupa dentro da tela inteira (painel lateral ou folha inferior).
    static juce::Rectangle<int> boundsWithin(juce::Rectangle<int> screen);

    // Toque nos controles durante os testes Compact.
    juce::Rectangle<int> searchBounds() const { return search_.getBounds(); }
    juce::Rectangle<int> closeBounds() const { return closeButton_.getBounds(); }
    juce::Rectangle<int> favoriteBounds(int row) const;
    juce::Rectangle<int> filterBounds(int index) const;

    // Para testes e para a tela: filtro atual e o que está visível.
    enum class Filter { All, Favorites, Recents, Category };
    void setFilter(Filter filter, const juce::String &category = {});
    void setSearch(const juce::String &text);
    int visibleCount() const noexcept { return static_cast<int>(visible_.size()); }
    juce::String visibleName(int row) const;
    void activateRow(int row); // tocar numa linha
    void toggleFavoriteRow(int row);
    void step(int delta); // ‹ ›
    bool isFavorite(int presetIndex) const;

  private:
    class Row;
    class List;
    void timerCallback() override;
    void reloadCatalog();
    void rebuildChips();
    void applyFilter();
    void showMenu(int row);
    juce::String keyFor(int presetIndex) const;
    void loadMemory();
    void saveMemory() const;
    void remember(int presetIndex);

    AppController &controller_;
    juce::File appFolder_;
    std::function<void()> close_;
    AppController::SoundCatalog catalog_;
    std::vector<int> visible_;
    juce::StringArray favorites_, recents_;
    Filter filter_ = Filter::All;
    juce::String category_;
    juce::Label title_, subtitle_, empty_;
    juce::TextEditor search_;
    juce::TextButton previous_{juce::String::fromUTF8("‹")}, next_{juce::String::fromUTF8("›")},
        closeButton_{juce::String::fromUTF8("Fechar")};
    juce::Viewport chipViewport_;
    juce::Component chipStrip_;
    std::vector<std::unique_ptr<juce::TextButton>> chips_;
    std::unique_ptr<List> list_;
    juce::String loadedFirmware_;
    uint32_t loadedVersion_ = 0xffffffffu;
    int shownCurrent_ = -2;
};

} // namespace cartucho::ui
