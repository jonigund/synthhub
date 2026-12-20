#include "Layout.h"

namespace cartucho::ui {

bool Layout::isTouchDevice() noexcept {
#if JUCE_ANDROID || JUCE_IOS
    return true;
#else
    static const bool forced = [] {
        const auto value = juce::SystemStats::getEnvironmentVariable("SYNTHHUB_TOUCH", {});
        return value.isNotEmpty() && value != "0";
    }();
    return forced;
#endif
}

FormFactor Layout::formFactorFor(int width, int height) noexcept {
    const bool touch = isTouchDevice();
    // Componentes criados antes da janela receber o tamanho não devem aplicar Compact
    // temporariamente e deixar esse estado escapar para a primeira captura Desktop.
    if (!touch && (width <= 0 || height <= 0))
        return FormFactor::Desktop;
    if (!touch && width >= mobileBreakpoint)
        return FormFactor::Desktop;
    return width > height ? FormFactor::CompactLandscape : FormFactor::CompactPortrait;
}

void Layout::fitScrollable(juce::Viewport &viewport, juce::Component &content, int width, int height,
                           int contentHeight) {
    viewport.setScrollBarsShown(contentHeight > height, false);
    viewport.setBounds(0, 0, width, height);
    content.setSize(viewport.getMaximumVisibleWidth(), juce::jmax(height, contentHeight));
}

} // namespace cartucho::ui
