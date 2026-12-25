#include "ui/FirmwareDisplay.h"
#include <catch2/catch_test_macros.hpp>

TEST_CASE("FirmwareDisplay converte cada pixel do framebuffer RGB565", "[F2.6]") {
    cartucho::Framebuffer source;
    for (size_t i = 0; i < source.pixels.size(); ++i)
        source.pixels[i] = static_cast<uint16_t>((i * 7919u) & 0xffffu);
    juce::Image image(juce::Image::RGB, cartucho::Framebuffer::kWidth, cartucho::Framebuffer::kHeight, true);

    cartucho::ui::FirmwareDisplay::copyPixels(source, image);

    for (int y = 0; y < cartucho::Framebuffer::kHeight; ++y)
        for (int x = 0; x < cartucho::Framebuffer::kWidth; ++x)
            CHECK(image.getPixelAt(x, y) ==
                  cartucho::ui::FirmwareDisplay::decodeRgb565(
                      source.pixels[static_cast<size_t>(y * cartucho::Framebuffer::kWidth + x)]));
}

TEST_CASE("FirmwareDisplay respeita imagens de 4 bytes por pixel, como no macOS", "[F2.6]") {
    // No macOS o JUCE cria toda imagem RGB como ARGB; gravar 3 bytes por pixel embaralhava a tela.
    cartucho::Framebuffer source;
    for (size_t i = 0; i < source.pixels.size(); ++i)
        source.pixels[i] = static_cast<uint16_t>((i * 40503u) & 0xffffu);
    juce::Image image(juce::Image::ARGB, cartucho::Framebuffer::kWidth, cartucho::Framebuffer::kHeight, true);

    cartucho::ui::FirmwareDisplay::copyPixels(source, image);

    for (int y = 0; y < cartucho::Framebuffer::kHeight; ++y)
        for (int x = 0; x < cartucho::Framebuffer::kWidth; ++x)
            CHECK(image.getPixelAt(x, y) ==
                  cartucho::ui::FirmwareDisplay::decodeRgb565(
                      source.pixels[static_cast<size_t>(y * cartucho::Framebuffer::kWidth + x)]));
}
