#pragma once
#include <juce_core/juce_core.h>

#include <algorithm>
#include <atomic>
#include <cmath>

namespace cartucho {

// Curva de velocidade global das teclas (vale para qualquer firmware e qualquer controlador).
// Como no Keyscape/Pianoteq: presets prontos, um preset de fábrica para o SMK-37 e calibração pelo próprio
// toque (o usuário toca a nota mais leve e a mais forte que costuma tocar). A curva continua valendo ao
// trocar de timbre. apply() é chamada na thread de áudio: só lê atômicos, não aloca, não trava.
class VelocityCurve {
  public:
    enum class Preset { Linear = 0, Smk37, Leve, Firme, Fixa, Calibrada };
    static constexpr int kPresetCount = 6;

    struct Settings {
        Preset preset = Preset::Smk37;
        float gamma = 1.0f; // < 1 deixa mais fácil chegar forte; > 1 pede mais força
        float low = 0.0f;   // velocidade de entrada (0..1) que vira o mínimo
        float high = 1.0f;  // velocidade de entrada (0..1) que já vira o máximo
        float fixed = 0.8f; // valor usado no preset Fixa
    };

    static Settings presetSettings(Preset preset) noexcept {
        Settings s;
        s.preset = preset;
        switch (preset) {
        case Preset::Linear:
            break;
        case Preset::Smk37:
            // Teclado compacto: o fundo de escala exige força demais e toques médios saem fracos. Ponto de
            // partida (refinar com a calibração): chega ao máximo com ~90% da força e levanta a região média.
            s.gamma = 0.78f;
            s.high = 0.9f;
            break;
        case Preset::Leve:
            s.gamma = 0.6f;
            break;
        case Preset::Firme:
            s.gamma = 1.5f;
            break;
        case Preset::Fixa:
        case Preset::Calibrada:
            break;
        }
        return s;
    }

    static juce::String presetName(Preset preset) {
        switch (preset) {
        case Preset::Linear:
            return "Linear";
        case Preset::Smk37:
            return "SMK-37";
        case Preset::Leve:
            return "Leve";
        case Preset::Firme:
            return "Firme";
        case Preset::Fixa:
            return "Fixa";
        case Preset::Calibrada:
            return "Calibrada";
        }
        return {};
    }

    // [qualquer thread]
    static void set(const Settings &s) noexcept {
        state().gamma.store(std::clamp(s.gamma, 0.25f, 4.0f), std::memory_order_relaxed);
        const float low = std::clamp(s.low, 0.0f, 0.9f);
        state().low.store(low, std::memory_order_relaxed);
        state().high.store(std::clamp(s.high, low + 0.05f, 1.0f), std::memory_order_relaxed);
        state().fixed.store(std::clamp(s.fixed, 0.05f, 1.0f), std::memory_order_relaxed);
        state().preset.store(static_cast<int>(s.preset), std::memory_order_release);
    }
    static Settings current() noexcept {
        Settings s;
        s.preset = static_cast<Preset>(state().preset.load(std::memory_order_acquire));
        s.gamma = state().gamma.load(std::memory_order_relaxed);
        s.low = state().low.load(std::memory_order_relaxed);
        s.high = state().high.load(std::memory_order_relaxed);
        s.fixed = state().fixed.load(std::memory_order_relaxed);
        return s;
    }

    // Velocidade de entrada 0..1 (0 = soltar) -> velocidade aplicada 0..1. Soltar continua sendo 0.
    static float evaluate(const Settings &s, float velocity) noexcept {
        if (velocity <= 0.0f)
            return 0.0f;
        if (s.preset == Preset::Fixa)
            return s.fixed;
        const float x = std::clamp((velocity - s.low) / std::max(0.05f, s.high - s.low), 0.0f, 1.0f);
        constexpr float floor = 1.0f / 127.0f;        // uma nota tocada nunca vira silêncio
        return std::max(floor, std::pow(x, s.gamma)); // linear = identidade exata
    }
    // [audio-thread] Também registra o toque mais leve/mais forte enquanto a calibração está ligada.
    static float apply(float velocity) noexcept {
        if (velocity > 0.0f && state().recording.load(std::memory_order_relaxed)) {
            auto &st = state();
            float seen = st.softest.load(std::memory_order_relaxed);
            while (velocity < seen &&
                   !st.softest.compare_exchange_weak(seen, velocity, std::memory_order_relaxed)) {
            }
            seen = st.hardest.load(std::memory_order_relaxed);
            while (velocity > seen &&
                   !st.hardest.compare_exchange_weak(seen, velocity, std::memory_order_relaxed)) {
            }
            st.recorded.fetch_add(1, std::memory_order_relaxed);
        }
        return evaluate(current(), velocity);
    }

    // Calibração pelo toque: liga a gravação, o usuário toca, e o resultado vira o preset Calibrada.
    static void startRecording() noexcept {
        state().softest.store(1.0f, std::memory_order_relaxed);
        state().hardest.store(0.0f, std::memory_order_relaxed);
        state().recorded.store(0, std::memory_order_relaxed);
        state().recording.store(true, std::memory_order_release);
    }
    struct Recording {
        int notes = 0;
        float softest = 1.0f, hardest = 0.0f;
    };
    static Recording recording() noexcept {
        return {state().recorded.load(std::memory_order_relaxed),
                state().softest.load(std::memory_order_relaxed),
                state().hardest.load(std::memory_order_relaxed)};
    }
    // Para a gravação; com notas suficientes aplica a curva calibrada e devolve true.
    static bool stopRecording(int minimumNotes = 6) noexcept {
        state().recording.store(false, std::memory_order_release);
        const auto r = recording();
        if (r.notes < minimumNotes || r.hardest - r.softest < 0.1f)
            return false;
        set(calibrated(r.softest, r.hardest));
        return true;
    }
    static bool isRecording() noexcept { return state().recording.load(std::memory_order_acquire); }

    // Calibração: recebe a nota mais leve e a mais forte que o usuário tocou (0..1) e monta a curva que leva
    // esse intervalo ao intervalo inteiro, com a região média levemente levantada.
    static Settings calibrated(float softest, float hardest) noexcept {
        Settings s;
        s.preset = Preset::Calibrada;
        s.low = std::clamp(softest - 0.02f, 0.0f, 0.85f);
        s.high = std::clamp(hardest, s.low + 0.1f, 1.0f);
        s.gamma = 0.85f;
        return s;
    }

    static juce::File file(const juce::File &appFolder) { return appFolder.getChildFile("velocity.json"); }
    static bool save(const juce::File &appFolder) {
        const auto s = current();
        auto *object = new juce::DynamicObject();
        object->setProperty("preset", presetName(s.preset));
        object->setProperty("gamma", s.gamma);
        object->setProperty("low", s.low);
        object->setProperty("high", s.high);
        object->setProperty("fixed", s.fixed);
        appFolder.createDirectory();
        return file(appFolder).replaceWithText(juce::JSON::toString(juce::var(object)));
    }
    // Sem arquivo ou arquivo inválido: preset SMK-37.
    static void load(const juce::File &appFolder) {
        Settings s = presetSettings(Preset::Smk37);
        const auto parsed = juce::JSON::parse(file(appFolder));
        if (auto *object = parsed.getDynamicObject()) {
            const auto name = object->getProperty("preset").toString();
            for (int i = 0; i < kPresetCount; ++i)
                if (presetName(static_cast<Preset>(i)) == name) {
                    s = presetSettings(static_cast<Preset>(i));
                    break;
                }
            if (s.preset == Preset::Calibrada || s.preset == Preset::Fixa) {
                s.gamma = static_cast<float>(object->getProperty("gamma"));
                s.low = static_cast<float>(object->getProperty("low"));
                s.high = static_cast<float>(object->getProperty("high"));
                s.fixed = static_cast<float>(object->getProperty("fixed"));
            }
        }
        set(s);
    }

  private:
    struct State {
        // Sem load(): linear (o app chama load() na abertura e passa ao SMK-37 quando não há arquivo).
        std::atomic<int> preset{static_cast<int>(Preset::Linear)};
        std::atomic<float> gamma{1.0f}, low{0.0f}, high{1.0f}, fixed{0.8f};
        std::atomic<bool> recording{false};
        std::atomic<float> softest{1.0f}, hardest{0.0f};
        std::atomic<int> recorded{0};
    };
    static State &state() noexcept {
        static State instance;
        return instance;
    }
};

} // namespace cartucho
