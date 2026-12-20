#include "Brand.h"
#include <BrandData.h>

namespace cartucho::ui::brand {
juce::Image mark() {
    return juce::ImageCache::getFromMemory(BrandData::mark256_png, BrandData::mark256_pngSize);
}
juce::Image appIcon() {
    return juce::ImageCache::getFromMemory(BrandData::icon256_png, BrandData::icon256_pngSize);
}
} // namespace cartucho::ui::brand
