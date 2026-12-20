// Ponte JNI entre a interface Android (Kotlin/Compose) e o motor (AppController).
// Tudo aqui é chamado na thread principal do Android, que é a thread de mensagens do JUCE. Os comandos de toque só
// gravam nas filas sem bloqueio do AppController; nenhum objeto de áudio atravessa a ponte.
#include "app/AppController.h"
#include "core/AppDataFolder.h"
#include "core/VelocityCurve.h"
#include "sf2/Sf2LibraryStore.h"
#include <algorithm>
#include <jni.h>
#include <juce_gui_basics/juce_gui_basics.h>

using namespace cartucho;

namespace {
struct Motor {
    juce::ScopedJuceInitialiser_GUI juce; // primeiro a nascer, último a morrer
    juce::File pasta = appDataFolder(juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory));
    AppController controle;
    Framebuffer tela;
    LedState leds;
    uint64_t ultimaEscrita = ~uint64_t{0};
};
Motor *motor = nullptr; // vive enquanto o processo viver: girar a tela ou recriar a Activity não corta o som

juce::String texto(JNIEnv *env, jstring s) {
    if (s == nullptr)
        return {};
    const auto *chars = env->GetStringChars(s, nullptr);
    const auto out = juce::String(juce::CharPointer_UTF16(reinterpret_cast<const juce::CharPointer_UTF16::CharType *>(chars)),
                                  static_cast<size_t>(env->GetStringLength(s)));
    env->ReleaseStringChars(s, chars);
    return out;
}
jstring devolver(JNIEnv *env, const juce::String &s) {
    const auto utf16 = s.toUTF16();
    return env->NewString(reinterpret_cast<const jchar *>(utf16.getAddress()),
                          static_cast<jsize>(utf16.sizeInBytes() / 2 - 1)); // sem o zero final
}
jstring json(JNIEnv *env, const juce::var &v) { return devolver(env, juce::JSON::toString(v, true)); }
juce::DynamicObject *objeto() { return new juce::DynamicObject(); }
ControlKind tipo(int k) {
    switch (k) {
    case 0: return ControlKind::Key;
    case 1: return ControlKind::Pad;
    case 2: return ControlKind::Knob;
    case 3: return ControlKind::Fader;
    case 4: return ControlKind::Button;
    case 5: return ControlKind::PitchWheel;
    case 6: return ControlKind::ModWheel;
    default: return ControlKind::Pedal;
    }
}
} // namespace

#define PONTE(tipoRetorno, nome) extern "C" JNIEXPORT tipoRetorno JNICALL Java_br_com_synthhub_app_Motor_##nome

PONTE(void, iniciar)(JNIEnv *, jobject) {
    if (motor != nullptr)
        return;
    motor = new Motor();
    VelocityCurve::load(motor->pasta);
}
PONTE(jboolean, ligarAudio)(JNIEnv *, jobject) { return motor->controle.startAudio(); }
PONTE(void, desligarAudio)(JNIEnv *, jobject) { motor->controle.stopAudio(); }

// Copia a tela do firmware (240x240 RGB565) se mudou. Estado em `s`: [0] botões acesos, [1] botões meio acesos,
// [2] teclas tocadas 0-31, [3] teclas 32-36, [4] pads tocados, [5] pico 0-1000, [6] CPU 0-1000, [7..22] cor dos pads,
// [23..30] knobs 0-1000, [31..34] faders 0-1000, [35] timbre atual, [36] versão do catálogo, [37] estado do aprendizado,
// [38] teclas com luz acesa, [39] com meia-luz, [40] versão do Modo Live.
// `luz`: 16x16 ARGB, média da tela para a iluminação do app.
PONTE(jboolean, quadro)(JNIEnv *env, jobject, jobject pixels, jintArray s, jintArray luz) {
    auto &m = *motor;
    const auto versaoLive = static_cast<jint>(m.controle.live().version());
    if (!m.controle.copyFirmwareDisplay(1, m.tela, m.leds)) { // entre um som e outro do Live a pista fica vazia
        env->SetIntArrayRegion(s, 40, 1, &versaoLive);
        return JNI_FALSE;
    }
    const auto estado = m.controle.state();
    AppController::FirmwarePanelState painel;
    m.controle.copyFirmwarePanelState(1, painel);
    std::array<jint, 41> v{};
    v[0] = static_cast<jint>(m.leds.buttons);
    v[1] = static_cast<jint>(m.leds.dimButtons);
    v[2] = static_cast<jint>(painel.keys & 0xffffffffu);
    v[3] = static_cast<jint>(painel.keys >> 32);
    v[4] = static_cast<jint>(painel.pads);
    v[5] = static_cast<jint>(std::clamp(estado.tracks[0].peak, 0.0f, 1.0f) * 1000.0f);
    v[6] = static_cast<jint>(std::clamp(estado.cpu, 0.0f, 1.0f) * 1000.0f);
    for (size_t i = 0; i < 16; ++i)
        v[7 + i] = static_cast<jint>(m.leds.padRgb[i] & 0xffffffu);
    for (size_t i = 0; i < 8; ++i)
        v[23 + i] = static_cast<jint>(std::clamp(painel.knobs[i], -1.0f, 1.0f) * 1000.0f);
    for (size_t i = 0; i < 4; ++i)
        v[31 + i] = static_cast<jint>(painel.faders[i] * 1000.0f);
    v[35] = m.controle.currentSound();
    v[36] = static_cast<jint>(m.controle.soundCatalogVersion());
    v[37] = static_cast<jint>(m.controle.panelLearnStatus());
    v[38] = static_cast<jint>(m.leds.keys);
    v[39] = static_cast<jint>(m.leds.dimKeys);
    if (live::Panel vivo; m.controle.live().status().active && m.controle.live().copyPanel(vivo))
        v[27] = static_cast<jint>(vivo.knobs[4] * 1000.0f); // K5 é o volume geral, não a posição do encoder
    v[40] = versaoLive;
    env->SetIntArrayRegion(s, 0, static_cast<jsize>(v.size()), v.data());
    if (m.tela.writes == m.ultimaEscrita)
        return JNI_FALSE;
    m.ultimaEscrita = m.tela.writes;
    auto *destino = static_cast<uint16_t *>(env->GetDirectBufferAddress(pixels));
    if (destino == nullptr || env->GetDirectBufferCapacity(pixels) < static_cast<jlong>(sizeof m.tela.pixels))
        return JNI_FALSE;
    std::copy(m.tela.pixels.begin(), m.tela.pixels.end(), destino);
    std::array<jint, 256> cores{};
    for (int by = 0; by < 16; ++by)
        for (int bx = 0; bx < 16; ++bx) {
            int r = 0, g = 0, b = 0;
            for (int y = 0; y < 15; y += 2)
                for (int x = 0; x < 15; x += 2) {
                    const auto p = m.tela.pixels[static_cast<size_t>((by * 15 + y) * 240 + bx * 15 + x)];
                    r += (p >> 11) * 255 / 31;
                    g += ((p >> 5) & 63) * 255 / 63;
                    b += (p & 31) * 255 / 31;
                }
            cores[static_cast<size_t>(by * 16 + bx)] =
                static_cast<jint>(0xff000000u | static_cast<uint32_t>(r / 64) << 16 |
                                  static_cast<uint32_t>(g / 64) << 8 | static_cast<uint32_t>(b / 64));
        }
    env->SetIntArrayRegion(luz, 0, 256, cores.data());
    return JNI_TRUE;
}
PONTE(void, repetirQuadro)(JNIEnv *, jobject) { motor->ultimaEscrita = ~uint64_t{0}; }

PONTE(void, controle)(JNIEnv *, jobject, jint k, jint indice, jfloat valor) {
    motor->controle.playFirmwareControl(tipo(k), indice, valor, false,
                                        k == 0 ? static_cast<uint8_t>(std::clamp(48 + indice, 0, 127)) : uint8_t{0});
}
// Passos de um encoder sem fim. O evento zero em seguida deixa o knob em repouso: o app guarda o último valor de cada
// knob como posição absoluta, e um passo guardado voltaria como um salto ao reabrir o firmware.
// O K5 é diferente: é o volume, sempre uma posição absoluta.
PONTE(void, girar)(JNIEnv *, jobject, jint knob, jint passos) {
    if (knob == 4) {
        AppController::FirmwarePanelState painel;
        if (motor->controle.copyFirmwarePanelState(1, painel))
            motor->controle.playFirmwareControl(
                ControlKind::Knob, 4, std::clamp(painel.master + static_cast<float>(passos) / 64.0f, 0.0f, 1.0f));
        return;
    }
    motor->controle.playFirmwareControl(ControlKind::Knob, knob, static_cast<float>(passos), true);
    motor->controle.playFirmwareControl(ControlKind::Knob, knob, 0.0f, true);
}

PONTE(jstring, firmwares)(JNIEnv *env, jobject) {
    juce::Array<juce::var> lista;
    for (const auto &id : motor->controle.state().firmwareIds)
        if (auto modulo = FirmwareRegistry::instance().create(id)) {
            const auto info = modulo->info();
            auto *o = objeto();
            o->setProperty("id", id);
            o->setProperty("nome", info.name);
            o->setProperty("versao", info.version);
            o->setProperty("licenca", info.license);
            lista.add(juce::var(o));
        }
    return json(env, lista);
}
PONTE(jstring, firmwareAtivo)(JNIEnv *env, jobject) { return devolver(env, motor->controle.activeFirmwareId()); }
PONTE(jstring, trocarFirmware)(JNIEnv *env, jobject, jstring id) {
    juce::String erro;
    if (motor->controle.setFirmware(1, texto(env, id), erro))
        return devolver(env, {});
    return devolver(env, erro.isNotEmpty() ? erro : juce::String::fromUTF8("Não foi possível abrir este sintetizador."));
}

PONTE(jstring, sons)(JNIEnv *env, jobject) {
    const auto c = motor->controle.soundCatalog();
    juce::Array<juce::var> lista;
    for (const auto &p : c.presets) {
        auto *o = objeto();
        o->setProperty("nome", p.name);
        o->setProperty("categoria", p.category);
        o->setProperty("origem", p.source);
        o->setProperty("cor", static_cast<juce::int64>(p.colour));
        lista.add(juce::var(o));
    }
    auto *o = objeto();
    o->setProperty("camadas", c.layers);
    o->setProperty("atual", c.current);
    o->setProperty("sons", lista);
    juce::Array<juce::var> empilhados;
    for (size_t i = 0; i < c.layered.size(); ++i)
        if (c.layered[i])
            empilhados.add(static_cast<int>(i));
    o->setProperty("empilhados", empilhados);
    return json(env, juce::var(o));
}
PONTE(void, escolherSom)(JNIEnv *, jobject, jint i) { motor->controle.selectSound(i); }
PONTE(void, empilharSom)(JNIEnv *, jobject, jint i) { motor->controle.toggleSoundLayer(i); }

PONTE(jstring, audio)(JNIEnv *env, jobject) {
    auto &c = motor->controle;
    auto *o = objeto();
    o->setProperty("ativo", c.audioIsActive());
    o->setProperty("saida", c.audioOutputName());
    o->setProperty("bluetooth", c.audioOutputIsBluetooth() || c.audioIsBluetooth());
    o->setProperty("taxa", c.audioSampleRate());
    o->setProperty("buffer", c.audioBufferSize());
    o->setProperty("latencia", c.audioLatencyMs());
    juce::Array<juce::var> saidas;
    for (const auto &n : c.audioOutputNames())
        saidas.add(n);
    o->setProperty("saidas", saidas);
    return json(env, juce::var(o));
}
PONTE(jboolean, escolherSaida)(JNIEnv *env, jobject, jstring nome) {
    return motor->controle.setAudioOutput(texto(env, nome));
}
PONTE(jboolean, escolherBuffer)(JNIEnv *, jobject, jint amostras) { return motor->controle.setAudioBuffer(amostras); }

PONTE(jstring, controladores)(JNIEnv *env, jobject) {
    juce::Array<juce::var> lista;
    for (const auto &d : motor->controle.controllers()) {
        auto *o = objeto();
        o->setProperty("id", d.id);
        o->setProperty("nome", d.name);
        o->setProperty("perfil", d.profile);
        o->setProperty("conectado", d.connected);
        o->setProperty("ativo", d.active);
        lista.add(juce::var(o));
    }
    return json(env, lista);
}
PONTE(void, usarControlador)(JNIEnv *env, jobject, jstring id) { motor->controle.selectController(texto(env, id)); }

// Curva de velocidade das teclas do controlador.
PONTE(jint, curva)(JNIEnv *, jobject) { return static_cast<jint>(VelocityCurve::current().preset); }
PONTE(void, escolherCurva)(JNIEnv *, jobject, jint i) {
    if (i < 0 || i >= VelocityCurve::kPresetCount)
        return;
    VelocityCurve::set(VelocityCurve::presetSettings(static_cast<VelocityCurve::Preset>(i)));
    VelocityCurve::save(motor->pasta);
}
PONTE(void, comecarCalibracao)(JNIEnv *, jobject) { VelocityCurve::startRecording(); }
PONTE(jint, notasDaCalibracao)(JNIEnv *, jobject) { return VelocityCurve::recording().notes; }
PONTE(jboolean, terminarCalibracao)(JNIEnv *, jobject) {
    if (!VelocityCurve::stopRecording())
        return JNI_FALSE;
    VelocityCurve::save(motor->pasta);
    return JNI_TRUE;
}

// Aprender MIDI: o próximo controle mexido no teclado externo passa a comandar o alvo.
PONTE(jboolean, aprender)(JNIEnv *, jobject, jint k, jint indice) {
    static const char *const prefixos[] = {"key:", "pad:", "knob:", "fader:", "button:", "pitch:", "mod:", "pedal:"};
    if (k < 0 || k > 7)
        return JNI_FALSE;
    motor->controle.cancelPanelLearn();
    return motor->controle.beginPanelLearn(prefixos[k] + juce::String(indice), tipo(k), indice);
}
PONTE(void, cancelarAprender)(JNIEnv *, jobject) { motor->controle.cancelPanelLearn(); }
PONTE(jstring, mensagemAprender)(JNIEnv *env, jobject) { return devolver(env, motor->controle.panelLearnMessage()); }
PONTE(jint, mapeamentos)(JNIEnv *, jobject) {
    return motor->controle.firmwareMappingsCount(motor->controle.activeFirmwareId());
}
PONTE(jint, limparMapeamentos)(JNIEnv *, jobject) {
    return motor->controle.resetFirmwareMappings(motor->controle.activeFirmwareId());
}

// Bibliotecas SoundFont (.sf2).
PONTE(jstring, bibliotecas)(JNIEnv *env, jobject) {
    juce::Array<juce::var> lista;
    for (const auto &e : sf2::LibraryStore(motor->pasta).list()) {
        auto *o = objeto();
        o->setProperty("arquivo", e.file.getFullPathName());
        o->setProperty("nome", e.metadata.name.isNotEmpty() ? e.metadata.name : e.file.getFileNameWithoutExtension());
        o->setProperty("sons", static_cast<int>(e.presets.size()));
        o->setProperty("autor", e.metadata.engineer);
        o->setProperty("direitos", e.metadata.copyright);
        lista.add(juce::var(o));
    }
    return json(env, lista);
}
// Pode demorar (valida e copia o arquivo): o Kotlin chama fora da thread principal; só toca em arquivos.
PONTE(jstring, adicionarBiblioteca)(JNIEnv *env, jobject, jstring caminho) {
    sf2::Entry entrada;
    juce::String erro;
    const auto arquivo = juce::File(texto(env, caminho));
    if (sf2::LibraryStore(motor->pasta).add(arquivo, entrada, erro))
        return devolver(env, {});
    return devolver(env, erro.isNotEmpty() ? erro : juce::String::fromUTF8("Não foi possível ler este arquivo SF2."));
}
PONTE(void, abrirBiblioteca)(JNIEnv *env, jobject, jstring caminho) {
    const auto arquivo = juce::File(texto(env, caminho));
    sf2::LibraryStore(motor->pasta).setLastSelected(arquivo.getFileName());
    motor->controle.loadSoundFont(arquivo);
}
PONTE(jstring, removerBiblioteca)(JNIEnv *env, jobject, jstring caminho) {
    juce::String erro;
    if (!sf2::LibraryStore(motor->pasta).remove(juce::File(texto(env, caminho)), erro))
        return devolver(env, erro);
    motor->controle.clearSoundFont();
    return devolver(env, {});
}

// Modo Live (src/live/LiveBackend.h).
PONTE(jstring, live)(JNIEnv *env, jobject) {
    auto &l = motor->controle.live();
    const auto st = l.status();
    juce::Array<juce::var> cenas;
    for (int b = 0; b < live::kBanks; ++b)
        for (int o = 0; o < live::kOptions; ++o)
            if (const auto c = l.scene(b, o)) {
                auto *item = objeto();
                item->setProperty("onde", b * live::kOptions + o);
                item->setProperty("nome", c->name);
                item->setProperty("firmware", c->firmware);
                item->setProperty("som", c->sound);
                item->setProperty("cor", static_cast<juce::int64>(c->colour));
                item->setProperty("disponivel", c->available);
                cenas.add(juce::var(item));
            }
    auto *r = objeto();
    r->setProperty("banco", st.bank);
    r->setProperty("tocando", st.playingBank < 0 ? -1 : st.playingBank * live::kOptions + st.playingOption);
    r->setProperty("carregando", st.loading);
    r->setProperty("pads", st.padsToFirmware);
    r->setProperty("erro", st.error);
    r->setProperty("cenas", cenas);
    return json(env, juce::var(r));
}
PONTE(void, liveAtivar)(JNIEnv *, jobject, jboolean ligado) { motor->controle.live().setActive(ligado); }
PONTE(void, livePads)(JNIEnv *, jobject, jboolean noInstrumento) {
    motor->controle.live().setPadsToFirmware(noInstrumento);
}
PONTE(void, liveControle)(JNIEnv *, jobject, jint k, jint indice, jfloat valor, jboolean relativo) {
    motor->controle.live().control(tipo(k), indice, valor, relativo);
}
// `onde` = banco * 8 + opção, contados de zero. Devolvem o erro em português, ou vazio.
PONTE(jstring, liveGuardar)(JNIEnv *env, jobject, jint onde, jstring nome, jboolean substituir) {
    return devolver(env, motor->controle.live().store(onde / 8, onde % 8, texto(env, nome), substituir).getErrorMessage());
}
PONTE(jstring, liveRenomear)(JNIEnv *env, jobject, jint onde, jstring nome) {
    return devolver(env, motor->controle.live().rename(onde / 8, onde % 8, texto(env, nome)).getErrorMessage());
}
PONTE(jstring, liveApagar)(JNIEnv *env, jobject, jint onde) {
    return devolver(env, motor->controle.live().clear(onde / 8, onde % 8).getErrorMessage());
}
PONTE(jstring, liveMover)(JNIEnv *env, jobject, jint de, jint para) {
    return devolver(env, motor->controle.live().swap(de / 8, de % 8, para / 8, para % 8).getErrorMessage());
}
