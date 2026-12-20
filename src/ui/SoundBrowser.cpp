#include "SoundBrowser.h"
#include "Layout.h"
#include "design/Tokens.h"

namespace cartucho::ui {
namespace {
juce::String utf8(const char *s) { return juce::String::fromUTF8(s); }
constexpr int kRowHeight = 56;
constexpr int kStarWidth = 52;
constexpr int kMaxRecents = 12;
FormFactor containingFormFactor(const juce::Component &component) {
    if (const auto *parent = component.getParentComponent())
        return Layout::formFactorFor(parent->getWidth(), parent->getHeight());
    return Layout::formFactorFor(component.getWidth(), component.getHeight());
}
} // namespace

// Linha da lista: LED na cor da família, nome, categoria e origem, estrela. Toque curto = tocar o timbre;
// toque na estrela = favoritar; segurar (ou botão direito) = menu.
class SoundBrowser::Row final : public juce::Component, private juce::Timer {
  public:
    explicit Row(SoundBrowser &owner) : owner_(owner) {}
    void setRow(int row) {
        row_ = row;
        repaint();
    }
    void paint(juce::Graphics &g) override {
        using design::Tokens;
        if (row_ < 0 || row_ >= owner_.visibleCount())
            return;
        const int index = owner_.visible_[static_cast<size_t>(row_)];
        const auto &preset = owner_.catalog_.presets[static_cast<size_t>(index)];
        const bool current = index == owner_.catalog_.current;
        const bool layered = static_cast<size_t>(index) < owner_.catalog_.layered.size() &&
                             owner_.catalog_.layered[static_cast<size_t>(index)];
        auto b = getLocalBounds().toFloat().reduced(4.0f, 3.0f);
        const juce::Colour colour(preset.colour);
        if (current || pressed_) {
            g.setColour(juce::Colour(0xff23252a));
            g.fillRoundedRectangle(b, 7.0f);
            g.setColour(Tokens::led.withAlpha(current ? .7f : .3f));
            g.drawRoundedRectangle(b.reduced(.5f), 7.0f, 1.0f);
        }
        // LED vertical na cor da família; aceso no timbre que está tocando.
        const auto led = juce::Rectangle<float>(b.getX() + 10.0f, b.getCentreY() - 12.0f, 4.0f, 24.0f);
        if (current || layered)
            Tokens::drawLedGlow(g, led.getCentre(), 16.0f, colour, .6f);
        g.setColour(current || layered ? colour.brighter(.2f) : colour.withAlpha(.35f));
        g.fillRoundedRectangle(led, 2.0f);
        auto text = b.withTrimmedLeft(26.0f).withTrimmedRight(static_cast<float>(kStarWidth));
        g.setFont(Tokens::bodyFont(15.0f, 600));
        g.setColour(current ? Tokens::text : Tokens::silk.withAlpha(.9f));
        g.drawText(preset.name, text.withHeight(b.getHeight() * .56f).toNearestInt(),
                   juce::Justification::bottomLeft, true);
        g.setFont(Tokens::bodyFont(12.0f));
        g.setColour(Tokens::textSecondary);
        auto detail = preset.category;
        if (preset.source.isNotEmpty() && preset.source != preset.category)
            detail += utf8(" · ") + preset.source;
        if (layered)
            detail += utf8(" · camada");
        g.drawText(detail, text.withTrimmedTop(b.getHeight() * .56f).toNearestInt(),
                   juce::Justification::topLeft, true);
        // Estrela: desenhada como polígono (não depende de fonte com o glifo).
        const bool favorite = owner_.isFavorite(index);
        juce::Path star;
        const auto c = juce::Point<float>(b.getRight() - kStarWidth * .5f, b.getCentreY());
        for (int i = 0; i < 10; ++i) {
            const float r = i % 2 == 0 ? 9.0f : 4.0f;
            const float a = juce::MathConstants<float>::pi * (i / 5.0f) - juce::MathConstants<float>::halfPi;
            const juce::Point<float> p(c.x + std::cos(a) * r, c.y + std::sin(a) * r);
            if (i == 0)
                star.startNewSubPath(p);
            else
                star.lineTo(p);
        }
        star.closeSubPath();
        if (favorite) {
            g.setColour(Tokens::led);
            g.fillPath(star);
        } else {
            g.setColour(Tokens::textMuted.withAlpha(.7f));
            g.strokePath(star, juce::PathStrokeType(1.2f));
        }
        g.setColour(juce::Colours::white.withAlpha(.04f));
        g.drawHorizontalLine(getHeight() - 1, b.getX() + 24.0f, b.getRight());
    }
    void mouseDown(const juce::MouseEvent &e) override {
        pressed_ = true;
        longPress_ = false;
        if (e.mods.isPopupMenu()) {
            longPress_ = true;
            owner_.showMenu(row_);
            return;
        }
        startTimer(520);
        repaint();
    }
    void mouseUp(const juce::MouseEvent &e) override {
        stopTimer();
        pressed_ = false;
        repaint();
        if (longPress_ || !getLocalBounds().contains(e.getPosition()))
            return;
        // Um arraste vertical rola a lista: não conta como toque.
        if (e.getDistanceFromDragStart() > 10)
            return;
        if (e.x >= getWidth() - kStarWidth - 4)
            owner_.toggleFavoriteRow(row_);
        else
            owner_.activateRow(row_);
    }
    void mouseDrag(const juce::MouseEvent &e) override {
        if (e.getDistanceFromDragStart() > 10)
            stopTimer();
    }

  private:
    void timerCallback() override {
        stopTimer();
        longPress_ = true;
        pressed_ = false;
        repaint();
        owner_.showMenu(row_);
    }
    SoundBrowser &owner_;
    int row_ = -1;
    bool pressed_ = false, longPress_ = false;
};

class SoundBrowser::List final : public juce::ListBox, private juce::ListBoxModel {
  public:
    explicit List(SoundBrowser &owner) : owner_(owner) {
        setModel(this);
        setRowHeight(kRowHeight);
        setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        setColour(juce::ListBox::outlineColourId, juce::Colours::transparentBlack);
        getViewport()->setScrollOnDragMode(juce::Viewport::ScrollOnDragMode::all);
        getViewport()->setScrollBarThickness(6);
    }
    int getNumRows() override { return owner_.visibleCount(); }
    void paintListBoxItem(int, juce::Graphics &, int, int, bool) override {}
    juce::Component *refreshComponentForRow(int row, bool, juce::Component *existing) override {
        auto *component = dynamic_cast<Row *>(existing);
        if (component == nullptr) {
            delete existing;
            component = new Row(owner_);
        }
        component->setRow(row);
        return component;
    }

  private:
    SoundBrowser &owner_;
};

SoundBrowser::SoundBrowser(AppController &controller, juce::File appFolder, std::function<void()> close)
    : controller_(controller), appFolder_(std::move(appFolder)), close_(std::move(close)) {
    using design::Tokens;
    setWantsKeyboardFocus(true);
    title_.setText(utf8("SONS"), juce::dontSendNotification);
    title_.setFont(Tokens::titleFont(20.0f, 700).withExtraKerningFactor(.12f));
    title_.setColour(juce::Label::textColourId, Tokens::silk);
    subtitle_.setFont(Tokens::valueFont(11.0f, 600));
    subtitle_.setColour(juce::Label::textColourId, Tokens::led);
    empty_.setFont(Tokens::bodyFont(14.0f));
    empty_.setColour(juce::Label::textColourId, Tokens::textSecondary);
    empty_.setJustificationType(juce::Justification::centred);
    search_.setTextToShowWhenEmpty(utf8("Buscar timbre…"), Tokens::textMuted);
    search_.setFont(Tokens::bodyFont(15.0f));
    search_.setColour(juce::TextEditor::backgroundColourId, Tokens::displayGlass);
    search_.setColour(juce::TextEditor::textColourId, Tokens::text);
    search_.setColour(juce::TextEditor::outlineColourId, Tokens::chrome.withAlpha(.16f));
    search_.setIndents(12, 10);
    search_.onTextChange = [this] { applyFilter(); };
    search_.onEscapeKey = [this] {
        if (close_)
            close_();
    };
    for (auto *button : {&previous_, &next_, &closeButton_}) {
        button->setColour(juce::TextButton::buttonColourId, Tokens::graphiteMid);
        button->setColour(juce::TextButton::textColourOffId, Tokens::text);
        addAndMakeVisible(*button);
    }
    previous_.setTooltip(utf8("Timbre anterior"));
    next_.setTooltip(utf8("Próximo timbre"));
    previous_.onClick = [this] { step(-1); };
    next_.onClick = [this] { step(1); };
    closeButton_.onClick = [this] {
        if (close_)
            close_();
    };
    chipViewport_.setViewedComponent(&chipStrip_, false);
    chipViewport_.setScrollBarsShown(false, false, false, true);
    chipViewport_.setScrollOnDragMode(juce::Viewport::ScrollOnDragMode::all);
    list_ = std::make_unique<List>(*this);
    for (auto *component : std::initializer_list<juce::Component *>{&title_, &subtitle_, &search_,
                                                                    &chipViewport_, list_.get(), &empty_})
        addAndMakeVisible(component);
    reloadCatalog();
    startTimerHz(8);
}

SoundBrowser::~SoundBrowser() = default;

juce::Rectangle<int> SoundBrowser::boundsWithin(juce::Rectangle<int> screen) {
    if (Layout::formFactorFor(screen.getWidth(), screen.getHeight()) != FormFactor::Desktop) {
        return screen;
    }
    return screen.removeFromRight(juce::jmin(460, screen.getWidth()));
}

juce::String SoundBrowser::keyFor(int presetIndex) const {
    if (presetIndex < 0 || presetIndex >= static_cast<int>(catalog_.presets.size()))
        return {};
    const auto &p = catalog_.presets[static_cast<size_t>(presetIndex)];
    return p.source + "|" + p.name;
}
bool SoundBrowser::isFavorite(int presetIndex) const { return favorites_.contains(keyFor(presetIndex)); }

void SoundBrowser::loadMemory() {
    favorites_.clear();
    recents_.clear();
    const auto file = appFolder_.getChildFile("sounds").getChildFile(catalog_.firmwareId + ".json");
    const auto parsed = juce::JSON::parse(file);
    if (auto *object = parsed.getDynamicObject()) {
        if (auto *array = object->getProperty("favorites").getArray())
            for (const auto &item : *array)
                favorites_.addIfNotAlreadyThere(item.toString());
        if (auto *array = object->getProperty("recents").getArray())
            for (const auto &item : *array)
                recents_.addIfNotAlreadyThere(item.toString());
    }
}
void SoundBrowser::saveMemory() const {
    if (catalog_.firmwareId.isEmpty())
        return;
    auto *object = new juce::DynamicObject();
    juce::Array<juce::var> favorites, recents;
    for (const auto &item : favorites_)
        favorites.add(item);
    for (const auto &item : recents_)
        recents.add(item);
    object->setProperty("favorites", favorites);
    object->setProperty("recents", recents);
    const auto folder = appFolder_.getChildFile("sounds");
    folder.createDirectory();
    folder.getChildFile(catalog_.firmwareId + ".json")
        .replaceWithText(juce::JSON::toString(juce::var(object)));
}
void SoundBrowser::remember(int presetIndex) {
    const auto key = keyFor(presetIndex);
    if (key.isEmpty())
        return;
    recents_.removeString(key);
    recents_.insert(0, key);
    while (recents_.size() > kMaxRecents)
        recents_.remove(recents_.size() - 1);
    saveMemory();
}

void SoundBrowser::reloadCatalog() {
    catalog_ = controller_.soundCatalog();
    if (catalog_.firmwareId != loadedFirmware_)
        loadMemory();
    loadedFirmware_ = catalog_.firmwareId;
    loadedVersion_ = catalog_.version;
    shownCurrent_ = catalog_.current;
    subtitle_.setText(catalog_.firmwareId.toUpperCase() + utf8(" · ") +
                          juce::String(catalog_.presets.size()) +
                          utf8(catalog_.presets.size() == 1 ? " timbre" : " timbres"),
                      juce::dontSendNotification);
    rebuildChips();
    applyFilter();
    resized();
}

void SoundBrowser::rebuildChips() {
    chips_.clear();
    juce::StringArray labels{utf8("Todos"), utf8("Favoritos"), utf8("Recentes")};
    juce::StringArray categories;
    for (const auto &preset : catalog_.presets)
        if (preset.category.isNotEmpty())
            categories.addIfNotAlreadyThere(preset.category);
    labels.addArray(categories);
    int x = 0;
    for (int i = 0; i < labels.size(); ++i) {
        auto chip = std::make_unique<juce::TextButton>(labels[i]);
        chip->setColour(juce::TextButton::buttonColourId, design::Tokens::graphiteMid);
        chip->setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff2b2d33));
        chip->setColour(juce::TextButton::textColourOffId, design::Tokens::textSecondary);
        chip->setColour(juce::TextButton::textColourOnId, design::Tokens::text);
        const int width = juce::jmax(
            72,
            juce::GlyphArrangement::getStringWidthInt(design::Tokens::bodyFont(14.0f, 600), labels[i]) + 32);
        chip->setBounds(x, 0, width, 40);
        x += width + 6;
        const auto label = labels[i];
        chip->onClick = [this, i, label] {
            if (i == 0)
                setFilter(Filter::All);
            else if (i == 1)
                setFilter(Filter::Favorites);
            else if (i == 2)
                setFilter(Filter::Recents);
            else
                setFilter(Filter::Category, label);
        };
        chipStrip_.addAndMakeVisible(*chip);
        chips_.push_back(std::move(chip));
    }
    chipStrip_.setSize(juce::jmax(1, x), 40);
}

void SoundBrowser::setFilter(Filter filter, const juce::String &category) {
    filter_ = filter;
    category_ = category;
    applyFilter();
}
void SoundBrowser::setSearch(const juce::String &text) {
    search_.setText(text, juce::dontSendNotification);
    applyFilter();
}

void SoundBrowser::applyFilter() {
    visible_.clear();
    const auto query = search_.getText().trim().toLowerCase();
    const auto matches = [&](int i) {
        const auto &p = catalog_.presets[static_cast<size_t>(i)];
        return query.isEmpty() || p.name.toLowerCase().contains(query) ||
               p.category.toLowerCase().contains(query) || p.source.toLowerCase().contains(query);
    };
    if (filter_ == Filter::Recents) {
        for (const auto &key : recents_)
            for (int i = 0; i < static_cast<int>(catalog_.presets.size()); ++i)
                if (keyFor(i) == key && matches(i))
                    visible_.push_back(i);
    } else {
        for (int i = 0; i < static_cast<int>(catalog_.presets.size()); ++i) {
            const auto &p = catalog_.presets[static_cast<size_t>(i)];
            if (filter_ == Filter::Favorites && !isFavorite(i))
                continue;
            if (filter_ == Filter::Category && p.category != category_)
                continue;
            if (matches(i))
                visible_.push_back(i);
        }
    }
    for (size_t i = 0; i < chips_.size(); ++i) {
        const bool on = (i == 0 && filter_ == Filter::All) || (i == 1 && filter_ == Filter::Favorites) ||
                        (i == 2 && filter_ == Filter::Recents) ||
                        (i > 2 && filter_ == Filter::Category && chips_[i]->getButtonText() == category_);
        chips_[i]->setToggleState(on, juce::dontSendNotification);
    }
    if (catalog_.presets.empty())
        empty_.setText(utf8("Este firmware não tem lista de timbres.\nUse os pads e botões do painel."),
                       juce::dontSendNotification);
    else if (visible_.empty())
        empty_.setText(
            filter_ == Filter::Favorites
                ? utf8("Nenhum favorito ainda.\nToque na estrela de um timbre para guardá-lo aqui.")
                : utf8("Nada encontrado."),
            juce::dontSendNotification);
    empty_.setVisible(visible_.empty());
    list_->updateContent();
    list_->repaint();
}

juce::String SoundBrowser::visibleName(int row) const {
    if (row < 0 || row >= visibleCount())
        return {};
    return catalog_.presets[static_cast<size_t>(visible_[static_cast<size_t>(row)])].name;
}

juce::Rectangle<int> SoundBrowser::favoriteBounds(int row) const {
    if (row < 0 || row >= visibleCount())
        return {};
    auto *component = list_->getComponentForRowNumber(row);
    if (component == nullptr)
        return {list_->getX() + list_->getWidth() - kStarWidth, list_->getY() + row * kRowHeight, kStarWidth,
                kRowHeight};
    const auto bounds = component->getBounds();
    return {list_->getX() + bounds.getRight() - kStarWidth, list_->getY() + bounds.getY(), kStarWidth,
            bounds.getHeight()};
}

juce::Rectangle<int> SoundBrowser::filterBounds(int index) const {
    if (index < 0 || index >= static_cast<int>(chips_.size()))
        return {};
    return chips_[static_cast<size_t>(index)]->getBounds();
}

void SoundBrowser::activateRow(int row) {
    if (row < 0 || row >= visibleCount())
        return;
    const int index = visible_[static_cast<size_t>(row)];
    controller_.selectSound(index);
    catalog_.current = index; // resposta imediata na lista; o timer confirma com o firmware
    remember(index);
    list_->repaint();
}

void SoundBrowser::toggleFavoriteRow(int row) {
    if (row < 0 || row >= visibleCount())
        return;
    const auto key = keyFor(visible_[static_cast<size_t>(row)]);
    if (favorites_.contains(key))
        favorites_.removeString(key);
    else
        favorites_.add(key);
    saveMemory();
    if (filter_ == Filter::Favorites)
        applyFilter();
    else
        list_->repaint();
}

void SoundBrowser::step(int delta) {
    if (visible_.empty())
        return;
    auto it = std::find(visible_.begin(), visible_.end(), catalog_.current);
    int row = it == visible_.end()
                  ? (delta > 0 ? 0 : visibleCount() - 1)
                  : (static_cast<int>(it - visible_.begin()) + delta + visibleCount()) % visibleCount();
    activateRow(row);
    list_->scrollToEnsureRowIsOnscreen(row);
}

void SoundBrowser::showMenu(int row) {
    if (row < 0 || row >= visibleCount())
        return;
    const int index = visible_[static_cast<size_t>(row)];
    juce::PopupMenu menu;
    menu.addItem(1, utf8("Tocar este timbre"));
    menu.addItem(2, isFavorite(index) ? utf8("Tirar dos favoritos") : utf8("Favoritar"));
    if (catalog_.layers) {
        const bool layered = static_cast<size_t>(index) < catalog_.layered.size() &&
                             catalog_.layered[static_cast<size_t>(index)];
        menu.addItem(3, layered ? utf8("Retirar da pilha de camadas") : utf8("Empilhar como camada"));
    }
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(list_.get()),
                       [safe = juce::Component::SafePointer<SoundBrowser>(this), row, index](int result) {
                           if (safe == nullptr)
                               return;
                           if (result == 1)
                               safe->activateRow(row);
                           else if (result == 2)
                               safe->toggleFavoriteRow(row);
                           else if (result == 3)
                               safe->controller_.toggleSoundLayer(index);
                       });
}

void SoundBrowser::timerCallback() {
    // Firmware trocado ou catálogo mudou (biblioteca importada): relê. Senão, só acompanha o timbre atual
    // (mudou pelo controlador físico, pelos pads...).
    if (controller_.activeFirmwareId() != loadedFirmware_ ||
        controller_.soundCatalogVersion() != loadedVersion_) {
        reloadCatalog();
        return;
    }
    const int current = controller_.currentSound();
    if (current != shownCurrent_) {
        shownCurrent_ = current;
        catalog_.current = current;
        if (catalog_.layers)
            catalog_ = controller_.soundCatalog();
        list_->repaint();
    }
}

bool SoundBrowser::keyPressed(const juce::KeyPress &key) {
    if (key == juce::KeyPress::escapeKey) {
        if (close_)
            close_();
        return true;
    }
    if (key == juce::KeyPress::upKey || key == juce::KeyPress::leftKey) {
        step(-1);
        return true;
    }
    if (key == juce::KeyPress::downKey || key == juce::KeyPress::rightKey) {
        step(1);
        return true;
    }
    return false;
}

void SoundBrowser::paint(juce::Graphics &g) {
    using design::Tokens;
    const bool sheet = containingFormFactor(*this) != FormFactor::Desktop && getY() > 0;
    auto b = getLocalBounds().toFloat();
    g.setColour(juce::Colours::black.withAlpha(.5f));
    g.fillRect(sheet ? b.withHeight(6.0f) : b.withWidth(6.0f));
    juce::Path shape;
    if (sheet)
        shape.addRoundedRectangle(b.getX(), b.getY(), b.getWidth(), b.getHeight(), 16.0f, 16.0f, true, true,
                                  false, false);
    else
        shape.addRoundedRectangle(b.getX(), b.getY(), b.getWidth(), b.getHeight(), 16.0f, 16.0f, true, false,
                                  true, false);
    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(shape);
        Tokens::drawPanel(g, b, Tokens::aluminiumDark);
    }
    g.setColour(Tokens::led.withAlpha(.55f));
    if (sheet) {
        g.fillRoundedRectangle(b.getCentreX() - 24.0f, 7.0f, 48.0f, 4.0f, 2.0f); // alça da folha
    } else {
        g.drawVerticalLine(0, 16.0f, b.getBottom());
    }
}

void SoundBrowser::resized() {
    const bool compact = containingFormFactor(*this) != FormFactor::Desktop;
    subtitle_.setFont(compact ? design::Tokens::bodyFont(12.0f, 600) : design::Tokens::valueFont(11.0f, 600));
    const bool emptyCatalog = compact && catalog_.presets.empty();
    const int chipHeight = compact ? 48 : 40;
    for (auto &chip : chips_)
        chip->setBounds(chip->getX(), 0, chip->getWidth(), chipHeight);
    chipStrip_.setSize(chipStrip_.getWidth(), chipHeight);
    const bool narrow = getWidth() < 420;
    auto area = getLocalBounds().reduced(narrow ? 12 : 18, 0);
    area.removeFromTop(compact ? 24 : (narrow ? 18 : 16));
    auto header = area.removeFromTop(compact ? 48 : 44);
    closeButton_.setBounds(header.removeFromRight(compact ? 88 : 86).reduced(0, compact ? 0 : 2));
    header.removeFromRight(8);
    previous_.setVisible(!emptyCatalog);
    next_.setVisible(!emptyCatalog);
    if (!emptyCatalog) {
        next_.setBounds(header.removeFromRight(compact ? 48 : 44).reduced(0, compact ? 0 : 2));
        header.removeFromRight(4);
        previous_.setBounds(header.removeFromRight(compact ? 48 : 44).reduced(0, compact ? 0 : 2));
    }
    title_.setBounds(header.removeFromTop(26));
    subtitle_.setBounds(header);
    if (emptyCatalog) {
        search_.setVisible(false);
        chipViewport_.setVisible(false);
        list_->setVisible(false);
        empty_.setVisible(true);
        empty_.setBounds(area);
        return;
    }
    previous_.setVisible(true);
    next_.setVisible(true);
    search_.setVisible(true);
    chipViewport_.setVisible(true);
    list_->setVisible(true);
    area.removeFromTop(8);
    search_.setBounds(area.removeFromTop(compact ? 48 : 44));
    area.removeFromTop(8);
    chipViewport_.setBounds(area.removeFromTop(compact ? 48 : 42));
    area.removeFromTop(6);
    list_->setBounds(area);
    empty_.setBounds(area.withHeight(juce::jmin(120, area.getHeight())));
}

} // namespace cartucho::ui
