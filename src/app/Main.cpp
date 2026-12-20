#include "../core/AppDataFolder.h"
#include "../core/VelocityCurve.h"
#include "../ui/Brand.h"
#include "../ui/CartuchoLookAndFeel.h"
#include "MainWindow.h"
#include "ScreenRegistry.h"
#include <iostream>

class CartuchoApplication final : public juce::JUCEApplication {
  public:
    const juce::String getApplicationName() override { return cartucho::ui::brand::kName; }
    const juce::String getApplicationVersion() override { return "0.4.0"; }

    void initialise(const juce::String &commandLine) override {
        juce::ignoreUnused(commandLine);
        juce::LookAndFeel::setDefaultLookAndFeel(&lookAndFeel_);
        // Curva de velocidade das teclas salva pelo usuário (sem arquivo: preset SMK-37).
        cartucho::VelocityCurve::load(cartucho::appDataFolder(
            juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)));
        const auto args = juce::JUCEApplication::getCommandLineParameterArray();
        int width = 1280;
        int height = 800;
        juce::File screenshot;
        juce::String screenName = "main";
        bool shell = false;
        bool demoController = false;
        for (int i = 0; i < args.size(); ++i) {
            if (args[i] == "--screenshot") {
                if (++i >= args.size()) {
                    fail("--screenshot requer um caminho PNG.", 2);
                    return;
                }
                screenshot = juce::File(args[i]);
            } else if (args[i] == "--size") {
                if (++i >= args.size() || !parseSize(args[i], width, height)) {
                    fail(juce::String::fromUTF8("--size requer dimensões positivas no formato LxA."), 2);
                    return;
                }
            } else if (args[i] == "--screen") {
                if (++i >= args.size()) {
                    fail("--screen requer o nome de uma tela do app.", 2);
                    return;
                }
                screenName = args[i];
            } else if (args[i] == "--shell") {
                shell = true;
            } else if (args[i] == "--demo-controller") {
                demoController = true;
            }
        }

        const auto screenshotMode = screenshot != juce::File();
        if (demoController && !screenshotMode) {
            fail(juce::String::fromUTF8("--demo-controller só pode ser usado junto com --screenshot."), 2);
            return;
        }
        tempAppFolder_ = screenshotMode ? juce::File::getSpecialLocation(juce::File::tempDirectory)
                                              .getChildFile("cartucho-screenshot-" + juce::Uuid().toString())
                                        : juce::File{};
        if (screenshotMode)
            tempAppFolder_.createDirectory();
        cartucho::MidiHub::DeviceProvider midiProvider;
        if (screenshotMode)
            midiProvider = [] { return cartucho::MidiHub::DeviceList{}; };
        if (demoController)
            midiProvider = [] {
                return cartucho::MidiHub::DeviceList{{"USB MIDI Device", "cartucho-demo-smk37"}};
            };
        controller_ =
            std::make_unique<cartucho::AppController>(tempAppFolder_, juce::File{}, std::move(midiProvider));
        screens_ = std::make_unique<ScreenRegistry>(!screenshotMode);
        std::unique_ptr<juce::Component> screen;
        const bool mainShell = screenName == "main" && (shell || !screenshotMode);
        if (!mainShell) {
            screen = screens_->create(screenName, *controller_);
            if (screen == nullptr) {
                fail("Tela desconhecida: " + screenName + juce::String::fromUTF8(". Disponíveis: ") +
                         screens_->names().joinIntoString(", "),
                     2);
                return;
            }
        }

        // Normal use opens the virtual SMK-37 panel directly; screenshots may still select a screen.
        if (shell || !screenshotMode) {
            const auto initialScreen = screenName == "main" ? juce::String("firmware") : screenName;
            auto main =
                std::make_unique<MainComponent>(*controller_, *screens_, initialScreen, !screenshotMode);
            if (!screenshotMode)
                main->playIntro();
            screen = std::move(main);
        }
        // Screenshot mode intentionally initializes no audio or MIDI devices.
        window_ = std::make_unique<MainWindow>(getApplicationName(), std::move(screen), width, height);
        if (screenshotMode) {
            controller_->stopAudio();
            juce::Timer::callAfterDelay(250, [this, screenshot, width, height] {
                auto *content = window_->getContentComponent();
                const auto image = content->createComponentSnapshot({0, 0, width, height});
                screenshot.deleteFile(); // o stream acrescentaria ao arquivo antigo
                juce::FileOutputStream stream(screenshot);
                const bool written =
                    stream.openedOk() && juce::PNGImageFormat().writeImageToStream(image, stream);
                stream.flush();
                if (!written || stream.getStatus().failed())
                    fail(juce::String::fromUTF8("Não foi possível gravar o PNG: ") +
                             screenshot.getFullPathName(),
                         3);
                else
                    quit();
            });
        }
    }

    void shutdown() override {
        window_.reset();
        screens_.reset();
        controller_.reset();
        if (tempAppFolder_.isDirectory())
            tempAppFolder_.deleteRecursively();
        juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
    }

  private:
    static bool parseSize(const juce::String &text, int &width, int &height) {
        const auto separator = text.indexOfChar('x');
        if (separator <= 0 || separator == text.length() - 1)
            return false;
        const auto widthText = text.substring(0, separator);
        const auto heightText = text.substring(separator + 1);
        if (!widthText.containsOnly("0123456789") || !heightText.containsOnly("0123456789"))
            return false;
        width = widthText.getIntValue();
        height = heightText.getIntValue();
        return width > 0 && height > 0;
    }

    void fail(const juce::String &message, int code) {
        std::cerr << message << std::endl;
        setApplicationReturnValue(code);
        quit();
    }

    std::unique_ptr<MainWindow> window_;
    std::unique_ptr<cartucho::AppController> controller_;
    std::unique_ptr<ScreenRegistry> screens_;
    juce::File tempAppFolder_;
    cartucho::ui::CartuchoLookAndFeel lookAndFeel_;
};

START_JUCE_APPLICATION(CartuchoApplication)
