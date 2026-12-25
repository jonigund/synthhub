#include "FirmwareDisplay.h"
#include "design/Tokens.h"
#include <algorithm>
#include <type_traits>

namespace cartucho::ui {

FirmwareDisplay::FirmwareDisplay(AppController &controller, int slot) : controller_(controller), slot_(slot) {
    setOpaque(true);
    timerCallback();
    startTimerHz(30);
}

juce::Colour FirmwareDisplay::decodeRgb565(uint16_t pixel) noexcept {
    const auto red = static_cast<uint8_t>((pixel >> 11) & 0x1f);
    const auto green = static_cast<uint8_t>((pixel >> 5) & 0x3f);
    const auto blue = static_cast<uint8_t>(pixel & 0x1f);
    return juce::Colour(static_cast<uint8_t>((red << 3) | (red >> 2)),
                        static_cast<uint8_t>((green << 2) | (green >> 4)),
                        static_cast<uint8_t>((blue << 3) | (blue >> 2)));
}

void FirmwareDisplay::copyPixels(const Framebuffer &framebuffer, juce::Image &image) {
    jassert(image.getWidth() == Framebuffer::kWidth && image.getHeight() == Framebuffer::kHeight);
    // O formato real vem da imagem: no macOS o JUCE guarda imagens RGB como ARGB (4 bytes por pixel).
    juce::Image::BitmapData pixels(image, juce::Image::BitmapData::writeOnly);
    const auto write = [&](auto *firstPixel) {
        using Pixel = std::remove_pointer_t<decltype(firstPixel)>;
        for (int y = 0; y < Framebuffer::kHeight; ++y) {
            auto *row = pixels.getLinePointer(y);
            const auto offset = static_cast<size_t>(y * Framebuffer::kWidth);
            for (int x = 0; x < Framebuffer::kWidth; ++x) {
                const auto colour = decodeRgb565(framebuffer.pixels[offset + static_cast<size_t>(x)]);
                reinterpret_cast<Pixel *>(row + x * pixels.pixelStride)
                    ->setARGB(255, colour.getRed(), colour.getGreen(), colour.getBlue());
            }
        }
    };
    if (pixels.pixelFormat == juce::Image::ARGB)
        write(static_cast<juce::PixelARGB *>(nullptr));
    else if (pixels.pixelFormat == juce::Image::RGB)
        write(static_cast<juce::PixelRGB *>(nullptr));
    else
        for (int y = 0; y < Framebuffer::kHeight; ++y)
            for (int x = 0; x < Framebuffer::kWidth; ++x)
                pixels.setPixelColour(
                    x, y, decodeRgb565(framebuffer.pixels[static_cast<size_t>(y * Framebuffer::kWidth + x)]));
}

void FirmwareDisplay::timerCallback() {
    Framebuffer framebuffer;
    LedState leds;
    const bool hadDisplay = hasDisplay_;
    hasDisplay_ = controller_.copyFirmwareDisplay(slot_, framebuffer, leds);
    if (!hasDisplay_) {
        if (hadDisplay)
            repaint();
        return;
    }
    const bool changed = !hasFrame_ || !std::equal(framebuffer.pixels.begin(), framebuffer.pixels.end(),
                                                   lastFramebuffer_.pixels.begin());
    if (changed) {
        lastFramebuffer_ = framebuffer;
        hasFrame_ = true;
        copyPixels(framebuffer, image_);
        updateScaledImage(true);
    }
    if (changed || !hadDisplay)
        repaint();
}

void FirmwareDisplay::paint(juce::Graphics &g) {
    design::PaintMeasurement measurement("FirmwareDisplay");
    if (!hasDisplay_) {
        g.fillAll(Theme::surface);
        return;
    }
    if (getWidth() < 1 || getHeight() < 1)
        return;
    // Ocupa toda a janela do vidro e conserva as proporções do framebuffer.
    const float side = static_cast<float>(juce::jmin(getWidth(), getHeight()));
    const float x = (static_cast<float>(getWidth()) - side) * 0.5f;
    const float y = (static_cast<float>(getHeight()) - side) * 0.5f;
    const auto &screenImage = scaledImage_.isValid() ? scaledImage_ : image_;
    if (scaledImage_.isValid() && side == static_cast<float>(scaledSize_))
        g.drawImageAt(screenImage, juce::roundToInt(x), juce::roundToInt(y));
    else
        g.drawImage(screenImage, juce::Rectangle<float>(x, y, side, side));
}

void FirmwareDisplay::updateScaledImage(bool force) {
    const int targetSize = juce::jmin(getWidth(), getHeight());
    if (!image_.isValid() || targetSize < 1 || (!force && targetSize == scaledSize_))
        return;
    if (targetSize != scaledSize_ || !scaledImage_.isValid())
        scaledImage_ = juce::Image(juce::Image::RGB, targetSize, targetSize, true);
    scaledSize_ = targetSize;
    juce::Graphics scaledGraphics(scaledImage_);
    // O LCD é uma imagem de 240 px; filtragem Lanczos evita serrilhado quando o fator não é inteiro.
    scaledGraphics.setImageResamplingQuality(compactStyle_ ? juce::Graphics::highResamplingQuality
                                                           : juce::Graphics::lowResamplingQuality);
    scaledGraphics.drawImage(image_, juce::Rectangle<float>(0, 0, (float)targetSize, (float)targetSize));
    juce::ColourGradient reflection(juce::Colours::white.withAlpha(.10f), 0.0f, 0.0f,
                                    juce::Colours::white.withAlpha(0.0f), 0.0f, targetSize * .12f, false);
    scaledGraphics.setGradientFill(reflection);
    scaledGraphics.fillRect(0, 0, targetSize, juce::roundToInt(targetSize * .12f));
}

void FirmwareDisplay::resized() {
    updateScaledImage();
    repaint();
}

void FirmwareDisplay::setCompactStyle(bool compact) {
    if (compactStyle_ == compact)
        return;
    compactStyle_ = compact;
    updateScaledImage(true);
}

void FirmwareDisplay::mouseUp(const juce::MouseEvent &e) {
    const auto offset = e.getOffsetFromDragStart();
    const int threshold = juce::jmax(36, getWidth() / 6);
    if (onSwipe && std::abs(offset.x) >= threshold && std::abs(offset.x) > 2 * std::abs(offset.y)) {
        onSwipe(offset.x < 0 ? 1 : -1); // arrastar para a esquerda = próximo, como virar página
        return;
    }
    if (onTap && e.getDistanceFromDragStart() < 8 && !e.mods.isPopupMenu())
        onTap();
}

} // namespace cartucho::ui
