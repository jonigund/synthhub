#include "ui/FirmwareScreen.h"
#include <catch2/catch_test_macros.hpp>
#include <type_traits>

#if JUCE_LINUX
namespace juce::detail {
bool dispatchNextMessageOnSystemQueue(bool returnIfNoPendingMessages);
}
#endif

namespace {
void click(juce::Button &button) {
    button.triggerClick();
#if JUCE_LINUX
    juce::detail::dispatchNextMessageOnSystemQueue(true);
#else
    if (auto *manager = juce::MessageManager::getInstanceWithoutCreating())
        manager->runDispatchLoopUntil(2);
#endif
}

template <typename T> T *findComponent(juce::Component &root, const juce::String &text = {}) {
    for (int i = 0; i < root.getNumChildComponents(); ++i) {
        auto *child = root.getChildComponent(i);
        if (auto *typed = dynamic_cast<T *>(child)) {
            if constexpr (std::is_same_v<T, juce::TextButton>) {
                if (text.isEmpty() || typed->getButtonText().startsWith(text) ||
                    typed->getComponentID() == text)
                    return typed;
            } else if constexpr (std::is_same_v<T, juce::Slider>) {
                return typed;
            }
        }
        if (auto *nested = findComponent<T>(*child, text))
            return nested;
    }
    return nullptr;
}
} // namespace

TEST_CASE("Firmware atua no AppController", "[F3.5]") {
    const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory)
                            .getChildFile("cartucho-firmware-" + juce::Uuid().toString());
    folder.createDirectory();
    {
        cartucho::AppController controller(folder, {}, [] { return cartucho::MidiHub::DeviceList{}; });
        juce::AudioBuffer<float> buffer(2, 128);
        controller.prepareForAudio(48000.0, 128);
        for (int i = 0; i < 100; ++i)
            controller.render(buffer);

        cartucho::ui::FirmwareScreen play(controller);
        play.setSize(390, 844);
        play.resized();
        auto *ober = findComponent<juce::TextButton>(play, "obervave");
        REQUIRE(ober != nullptr);
        click(*ober);
        CHECK(controller.state().tracks[0].origin == "obervave");
    }
    folder.deleteRecursively();
}
