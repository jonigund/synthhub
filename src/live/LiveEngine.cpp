#include "live/LiveEngine.h"

#include "firmware/FirmwareRegistry.h"
#include "firmware/sf2player/Sf2PlayerModule.h"
#include "sf2/Sf2PlaybackEngine.h"

#include <algorithm>

namespace cartucho::live {
namespace {
constexpr float kReleaseSeconds = 0.012f; // troca no mesmo firmware: não há memória para os dois
constexpr float kBlendSeconds = 0.15f;    // a anterior está com ritmo ligado: não há nota para esperar
constexpr double kRingWindow = 6.0;       // sem tecla há mais tempo que isto, não sobra nota soando
constexpr juce::uint32 kSoundFontTimeoutMs = 30000;
constexpr int kFormat = 1;

juce::String utf8(const char *literal) { return juce::String::fromUTF8(literal); }

// As mesmas cores dos instrumentos no app Android (Mundos.kt).
uint32_t firmwareColour(const juce::String &id) {
    constexpr std::pair<const char *, uint32_t> colours[]{
        {"atelier", 0xffe6b65du}, {"sf2player", 0xff6db7c4u}, {"erik37", 0xffd9ae5fu},
        {"fmini1", 0xfff07b2cu},  {"smksynth", 0xff5aa5f5u},  {"snoop37", 0xff3d8bffu},
        {"skiff", 0xffff5a36u},   {"x0x", 0xffff9a2eu},       {"zen1", 0xfff2879bu},
        {"smktron", 0xff3fa08eu}, {"obervave", 0xff4c8dd9u},  {"s1vave", 0xff12c98fu},
        {"fomni", 0xff1fa79bu},   {"fmel1", 0xff6f7fe0u},     {"jr106", 0xffe0463fu}};
    for (const auto &[name, colour] : colours)
        if (id == name)
            return colour;
    return SceneInfo{}.colour;
}

// Estes leem a posição dos knobs; os demais, só os passos do encoder.
bool readsKnobPosition(const juce::String &id) { return id == "atelier" || id == "sf2player"; }

template <size_t N> juce::var toVar(const std::array<float, N> &values) {
    juce::Array<juce::var> list;
    for (const float v : values)
        list.add(static_cast<double>(v));
    return list;
}
template <size_t N> void fromVar(const juce::var &list, std::array<float, N> &values) {
    if (list.isArray())
        for (int i = 0; i < std::min(static_cast<int>(N), list.size()); ++i)
            values[static_cast<size_t>(i)] = juce::jlimit(0.0f, 1.0f, static_cast<float>(list[i]));
}
} // namespace

Engine::Engine(SceneLoader &loader, Mixer &mixer, juce::File folder, Host host)
    : juce::Thread("Modo Live"), loader_(loader), mixer_(mixer), folder_(std::move(folder)),
      host_(std::move(host)) {
    load();
}

Engine::~Engine() {
    takePads_.store(false);
    stopThread(1000);
    cancelPendingUpdate();
}

bool Engine::valid(int bank, int option) noexcept {
    return bank >= 0 && bank < kBanks && option >= 0 && option < kOptions;
}

FirmwareTrack *Engine::track() const { return dynamic_cast<FirmwareTrack *>(loader_.track(1)); }

// ---------------------------------------------------------------- grade e arquivos

void Engine::load() {
    juce::var root;
    const auto file = folder_.getChildFile("grade.json");
    if (!file.existsAsFile())
        return;
    if (juce::JSON::parse(file.loadFileAsString(), root).failed() || !root["cenas"].isArray()) {
        // Não apagar o que talvez dê para recuperar à mão: a próxima gravação criaria um arquivo novo por
        // cima.
        file.copyFileTo(file.getSiblingFile("grade-ilegivel.json"));
        status_.error = utf8("A grade do Live não pôde ser lida; uma cópia ficou em grade-ilegivel.json.");
        return;
    }
    for (const auto &item : *root["cenas"].getArray()) {
        const int bank = item["banco"], option = item["opcao"];
        Scene scene;
        scene.info.id = item["id"].toString();
        scene.info.firmware = item["firmware"].toString();
        if (!valid(bank, option) || scene.info.id.isEmpty() || scene.info.firmware.isEmpty() ||
            juce::File::createLegalFileName(scene.info.id) != scene.info.id)
            continue;
        scene.info.name = item["nome"].toString();
        scene.info.sound = item["timbre"].toString();
        scene.info.colour = static_cast<uint32_t>(item["cor"].toString().getHexValue32());
        scene.firmwareVersion = item["versao"].toString();
        scene.soundFont = item["biblioteca"].toString();
        fromVar(item["knobs"], scene.panel.knobs);
        fromVar(item["faders"], scene.panel.faders);
        scene.panel.master = juce::jlimit(0.0f, 1.0f, static_cast<float>(item.getProperty("master", 1.0)));
        grid_[static_cast<size_t>(bank)][static_cast<size_t>(option)] = std::move(scene);
    }
}

juce::Result Engine::save() const {
    juce::Array<juce::var> list;
    for (int bank = 0; bank < kBanks; ++bank)
        for (int option = 0; option < kOptions; ++option) {
            const auto &scene = grid_[static_cast<size_t>(bank)][static_cast<size_t>(option)];
            if (!scene)
                continue;
            auto *item = new juce::DynamicObject();
            item->setProperty("banco", bank);
            item->setProperty("opcao", option);
            item->setProperty("id", scene->info.id);
            item->setProperty("nome", scene->info.name);
            item->setProperty("firmware", scene->info.firmware);
            item->setProperty("versao", scene->firmwareVersion);
            item->setProperty("timbre", scene->info.sound);
            item->setProperty("cor", juce::String::toHexString(static_cast<int>(scene->info.colour)));
            item->setProperty("biblioteca", scene->soundFont);
            item->setProperty("knobs", toVar(scene->panel.knobs));
            item->setProperty("faders", toVar(scene->panel.faders));
            item->setProperty("master", static_cast<double>(scene->panel.master));
            list.add(juce::var(item));
        }
    auto *root = new juce::DynamicObject();
    root->setProperty("formato", kFormat);
    root->setProperty("cenas", list);
    const juce::var document(root);
    juce::TemporaryFile temporary(folder_.getChildFile("grade.json"));
    if (folder_.createDirectory().failed() ||
        !temporary.getFile().replaceWithText(juce::JSON::toString(document)) ||
        !temporary.overwriteTargetFileWithTemporary())
        return juce::Result::fail(utf8("Não foi possível gravar a grade do Live no aparelho."));
    return juce::Result::ok();
}

bool Engine::readImage(const juce::String &id, juce::MemoryBlock &image) const {
    juce::FileInputStream file(sceneFile(id));
    if (!file.openedOk())
        return false;
    juce::GZIPDecompressorInputStream unzip(file);
    image.reset();
    // Um byte além do tamanho certo basta para recusar um arquivo estragado sem encher a memória.
    unzip.readIntoMemoryBlock(image, static_cast<juce::pointer_sized_int>(FlashStore::kCapacity) + 1);
    return image.getSize() == FlashStore::kCapacity;
}

std::optional<SceneInfo> Engine::scene(int bank, int option) const {
    if (!valid(bank, option))
        return std::nullopt;
    const auto &scene = grid_[static_cast<size_t>(bank)][static_cast<size_t>(option)];
    if (!scene)
        return std::nullopt;
    auto info = scene->info;
    info.available = FirmwareRegistry::instance().ids().contains(info.firmware) &&
                     (scene->soundFont.isEmpty() || !host_.findSoundFont ||
                      host_.findSoundFont(scene->soundFont) != juce::File{});
    return info;
}

juce::Result Engine::store(int bank, int option, const juce::String &name, bool replace) {
    if (!valid(bank, option))
        return juce::Result::fail(utf8("Posição inválida."));
    auto &cell = grid_[static_cast<size_t>(bank)][static_cast<size_t>(option)];
    if (cell && !replace)
        return juce::Result::fail(utf8("Já existe um som nessa posição."));
    auto *current = track();
    if (current == nullptr || wanted_)
        return juce::Result::fail(utf8("Espere o som terminar de carregar e tente de novo."));
    if (!current->canCaptureState())
        return juce::Result::fail(
            utf8("Este firmware foi instalado antes do Modo Live. Instale de novo o pacote dele."));
    auto flash = std::make_unique<FlashStore>();
    if (!current->captureState(*flash, host_.audioRunning && host_.audioRunning()))
        return juce::Result::fail(utf8("O instrumento não conseguiu guardar o som. Tente de novo."));

    Scene scene;
    const auto info = current->info();
    scene.info.id = juce::Uuid().toString();
    scene.info.firmware = info.id;
    scene.firmwareVersion = info.version;
    scene.info.colour = firmwareColour(info.id);
    scene.panel = current->panelPosition();
    if (const auto *module = current->module())
        if (const int preset = module->currentPreset(); preset >= 0 && preset < module->presetCount()) {
            const auto sound = module->presetInfo(preset);
            scene.info.sound = sound.name;
            scene.info.colour = sound.colour;
        }
    if (info.id == "sf2player" && host_.soundFont != nullptr)
        scene.soundFont = host_.soundFont->libraryFile().getFileNameWithoutExtension();
    scene.info.name = name.trim().isNotEmpty()        ? name.trim()
                      : scene.info.sound.isNotEmpty() ? scene.info.sound
                                                      : info.name;

    const auto image = flash->image();
    const auto target = sceneFile(scene.info.id);
    juce::TemporaryFile temporary(target);
    bool written = folder_.createDirectory().wasOk();
    if (written) {
        juce::FileOutputStream file(temporary.getFile());
        written = file.openedOk();
        if (written) {
            juce::GZIPCompressorOutputStream zip(file, 6);
            written = zip.write(image.getData(), image.getSize());
        }
        written = written && file.getStatus().wasOk();
    }
    juce::MemoryBlock check;
    if (!written || !temporary.overwriteTargetFileWithTemporary() || !readImage(scene.info.id, check) ||
        check != image) {
        target.deleteFile();
        return juce::Result::fail(utf8("Não foi possível gravar o som no aparelho. Há espaço livre?"));
    }
    const auto previous = cell;
    cell = std::move(scene);
    if (const auto result = save(); result.failed()) {
        cell = previous;
        target.deleteFile();
        return result;
    }
    if (previous)
        sceneFile(previous->info.id).deleteFile();
    // Regravou a própria cena que está tocando: ela continua sendo a que soa. Outra posição não passa a ser.
    changed();
    return juce::Result::ok();
}

juce::Result Engine::rename(int bank, int option, const juce::String &name) {
    if (!scene(bank, option))
        return juce::Result::fail(utf8("Não há som nessa posição."));
    if (name.trim().isEmpty())
        return juce::Result::fail(utf8("Dê um nome ao som."));
    auto &cell = grid_[static_cast<size_t>(bank)][static_cast<size_t>(option)];
    const auto previous = cell->info.name;
    cell->info.name = name.trim();
    const auto result = save();
    if (result.failed())
        cell->info.name = previous;
    changed();
    return result;
}

juce::Result Engine::clear(int bank, int option) {
    if (!scene(bank, option))
        return juce::Result::fail(utf8("Não há som nessa posição."));
    auto &cell = grid_[static_cast<size_t>(bank)][static_cast<size_t>(option)];
    const auto previous = cell;
    cell.reset();
    const auto result = save();
    if (result.failed()) {
        cell = previous;
        return result;
    }
    sceneFile(previous->info.id).deleteFile();
    // O som segue tocando; só deixa de ter lugar na grade.
    if (status_.playingBank == bank && status_.playingOption == option)
        status_.playingBank = status_.playingOption = -1;
    if (wanted_ && wanted_->bank == bank && wanted_->option == option)
        wanted_->bank = wanted_->option = -1;
    changed();
    return result;
}

juce::Result Engine::swap(int bankA, int optionA, int bankB, int optionB) {
    if (!valid(bankA, optionA) || !valid(bankB, optionB))
        return juce::Result::fail(utf8("Posição inválida."));
    auto &a = grid_[static_cast<size_t>(bankA)][static_cast<size_t>(optionA)];
    auto &b = grid_[static_cast<size_t>(bankB)][static_cast<size_t>(optionB)];
    std::swap(a, b);
    if (const auto result = save(); result.failed()) {
        std::swap(a, b);
        return result;
    }
    const auto follow = [&](int &bank, int &option) {
        if (bank == bankA && option == optionA) {
            bank = bankB;
            option = optionB;
        } else if (bank == bankB && option == optionB) {
            bank = bankA;
            option = optionA;
        }
    };
    follow(status_.playingBank, status_.playingOption);
    if (wanted_)
        follow(wanted_->bank, wanted_->option);
    changed();
    return juce::Result::ok();
}

// ---------------------------------------------------------------- modo e escolha

Status Engine::status() const {
    auto status = status_;
    status.loading = wanted_.has_value();
    return status;
}

void Engine::setActive(bool active) {
    if (status_.active == active)
        return;
    status_.active = active;
    status_.padsToFirmware = false;
    status_.error.clear();
    takePads_.store(active, std::memory_order_release);
    if (active) {
        padRead_.store(padWrite_.load(std::memory_order_acquire), std::memory_order_release);
        wake();
    } else if (ownsTrack()) {
        request(normal());
    }
    changed();
}

void Engine::leaveTo(const juce::String &firmware) {
    if (!ownsTrack())
        return;
    normalFirmware_ = firmware;
    if (status_.active) {
        setActive(false);
        return;
    }
    request(normal());
}

void Engine::wake() {
    if (juce::MessageManager::getInstanceWithoutCreating() == nullptr)
        return; // sem laço de mensagens (testes), quem anda com a troca é tickUi()
    if (threadShouldExit())
        stopThread(1000);
    startThread(juce::Thread::Priority::high);
}

Engine::Target Engine::normal() const {
    Target back;
    back.firmware = normalFirmware_;
    back.soundFont = normalSoundFont_;
    return back;
}

void Engine::setPadsToFirmware(bool borrowed) {
    if (!status_.active || status_.padsToFirmware == borrowed)
        return;
    status_.padsToFirmware = borrowed;
    takePads_.store(!borrowed, std::memory_order_release);
    changed();
}

void Engine::selectBank(int bank) {
    if (bank < 0 || bank >= kBanks || status_.bank == bank)
        return;
    status_.bank = bank;
    changed();
}

void Engine::selectOption(int option) {
    if (!status_.active || !valid(status_.bank, option))
        return;
    const auto info = scene(status_.bank, option);
    if (!info)
        return;
    const auto &cell = *grid_[static_cast<size_t>(status_.bank)][static_cast<size_t>(option)];
    if (!info->available) {
        fail(FirmwareRegistry::instance().ids().contains(info->firmware)
                 ? utf8("A biblioteca “") + cell.soundFont + utf8("” não está mais no aparelho.")
                 : utf8("O instrumento deste som não está instalado."));
        return;
    }
    if (!loader_.roomFor(1, info->firmware)) {
        fail(utf8("Este instrumento já está em uso em outra pista da música."));
        return;
    }
    Target target;
    target.firmware = info->firmware;
    if (cell.soundFont.isNotEmpty() && host_.findSoundFont)
        target.soundFont = host_.findSoundFont(cell.soundFont);
    target.scene = info->id;
    target.bank = status_.bank;
    target.option = option;
    juce::MemoryBlock image;
    if (!readImage(info->id, image)) {
        fail(utf8("O arquivo deste som está faltando ou estragado."));
        return;
    }
    wantedImage_ = std::move(image);
    request(std::move(target));
}

void Engine::request(Target target) {
    if (!ownsTrack()) {
        const auto *current = track();
        normalFirmware_ = current != nullptr ? current->info().id : juce::String{};
        normalSoundFont_ = restoreSoundFont_            ? *restoreSoundFont_
                           : host_.soundFont != nullptr ? host_.soundFont->libraryFile()
                                                        : juce::File{};
        restoreSoundFont_.reset();
        if (host_.leavingNormal)
            host_.leavingNormal();
    }
    status_.error.clear();
    if (const auto *current = track(); target.scene.isEmpty() && !sceneOnTrack_ && current != nullptr &&
                                       current->info().id == target.firmware) {
        // Desistiu antes de a cena entrar: a pista normal ainda é a mesma.
        wanted_.reset();
        restoreSoundFont_ = normalSoundFont_;
        restoreSince_ = juce::Time::getMillisecondCounter();
        restoreRequested_ = false;
        changed();
        return;
    }
    target.since = juce::Time::getMillisecondCounter();
    wanted_ = std::move(target); // pediram outra no meio do caminho: vale a última
    busy_.store(true, std::memory_order_release);
    changed();
    advance();
}

void Engine::fail(const juce::String &message) {
    status_.error = message;
    changed();
}

bool Engine::takePad(int index, float value) noexcept {
    if (index < 0 || index >= VirtualBoard::kPadCount)
        return false;
    const uint32_t bit = uint32_t{1} << index;
    if (value <= 0.0f) {
        padsDown_ &= ~bit;
        return false;
    }
    // A pressão continua chegando enquanto o pad está apertado, inclusive se o modo abriu no meio disso.
    const bool hit = (padsDown_ & bit) == 0;
    padsDown_ |= bit;
    if (!takePads_.load(std::memory_order_acquire))
        return false;
    if (hit) {
        const auto write = padWrite_.load(std::memory_order_relaxed);
        if (write - padRead_.load(std::memory_order_acquire) < padQueue_.size()) {
            padQueue_[write % padQueue_.size()].store(index, std::memory_order_relaxed);
            padWrite_.store(write + 1, std::memory_order_release);
        }
    }
    return true;
}

void Engine::run() {
    while (!threadShouldExit()) {
        const bool pads =
            padWrite_.load(std::memory_order_acquire) != padRead_.load(std::memory_order_acquire);
        if (pads || busy_.load(std::memory_order_acquire))
            triggerAsyncUpdate();
        wait(2);
    }
}

// ---------------------------------------------------------------- a troca

bool Engine::otherLibrary(const Target &target) const {
    return host_.soundFont != nullptr && target.firmware == "sf2player" &&
           host_.soundFont->libraryFile() != target.soundFont;
}

// O motor SF2 é um só para o app: só troca de biblioteca depois que ninguém mais toca por ele.
bool Engine::soundFontReady(Target &target, const juce::MemoryBlock &image) {
    auto *engine = host_.soundFont;
    if (engine == nullptr || target.firmware != "sf2player")
        return true;
    if (target.soundFont == juce::File{}) {
        if (otherLibrary(target))
            engine->clear();
        return true;
    }
    if (otherLibrary(target)) {
        if (!target.soundFontRequested)
            engine->requestLibraryLoad(target.soundFont, 44100.0);
        target.soundFontRequested = true;
        return false;
    }
    if (!engine->libraryReady(target.soundFont.getFileNameWithoutExtension()))
        return false;
    if (target.scene.isEmpty())
        return true;
    auto flash = std::make_unique<FlashStore>();
    flash->loadImage(image.getData(), image.getSize());
    for (const int preset : Sf2PlayerModule::presetsIn(*flash))
        if (preset < static_cast<int>(engine->presets().size()) && sf2::Sf2PlaybackEngine::canHold(preset) &&
            !engine->isLoaded(preset)) {
            engine->requestPresetLoad(preset);
            return false;
        }
    return true;
}

// De volta ao normal em outro instrumento: traz a biblioteca de antes quando a da cena parar de soar.
bool Engine::restoringSoundFont() {
    if (!restoreSoundFont_)
        return false;
    auto *engine = host_.soundFont;
    const bool late = juce::Time::getMillisecondCounter() - restoreSince_ > kSoundFontTimeoutMs;
    if (engine == nullptr || engine->libraryFile() == *restoreSoundFont_ || late) {
        restoreSoundFont_.reset();
        return false;
    }
    if (!restoreRequested_ && !loader_.firmwareOn(1, "sf2player")) {
        restoreRequested_ = true;
        if (*restoreSoundFont_ == juce::File{})
            engine->clear();
        else
            engine->requestLibraryLoad(*restoreSoundFont_, 44100.0);
    }
    return true;
}

// Tira a pista atual do caminho, rápido e sem estalo. Termina em outra chamada de advance().
void Engine::releaseTrack() {
    if (mixer_.swapBusy(0))
        mixer_.hurrySwap(0); // a anterior ainda terminava de soar
    else if (track() != nullptr)
        loader_.changeTrack(1, {}, {}, nullptr, false, kReleaseSeconds);
}

// A cena pedida não vai dar certo. Se a pista ficou vazia no caminho, volta ao instrumento de antes.
void Engine::giveUp(const juce::String &message) {
    const bool scene = wanted_ && wanted_->scene.isNotEmpty();
    if (scene && track() == nullptr) {
        request(normal());
    } else {
        wanted_.reset();
        if (!scene)
            sceneOnTrack_ = false;
    }
    fail(message);
}

void Engine::advance() {
    auto read = padRead_.load(std::memory_order_relaxed);
    const auto write = padWrite_.load(std::memory_order_acquire);
    while (read != write) {
        const int pad = padQueue_[read % padQueue_.size()].load(std::memory_order_relaxed);
        padRead_.store(++read, std::memory_order_release);
        if (pad < kBanks)
            selectBank(pad);
        else
            selectOption(pad - kBanks);
    }
    loader_.collectRetired();
    if (!wanted_) {
        const bool more = restoringSoundFont();
        busy_.store(more, std::memory_order_release);
        if (!more && !status_.active && isThreadRunning())
            signalThreadShouldExit();
        return;
    }
    if (host_.songLoading && host_.songLoading())
        return;
    auto &target = *wanted_;
    if (otherLibrary(target) && loader_.firmwareOn(1, "sf2player")) {
        releaseTrack();
        return;
    }
    if (!soundFontReady(target, wantedImage_)) {
        if (juce::Time::getMillisecondCounter() - target.since < kSoundFontTimeoutMs)
            return;
        if (target.scene.isNotEmpty()) {
            giveUp(utf8("A biblioteca deste som não carregou."));
            return;
        }
        // Na volta ao normal, melhor com a biblioteca que houver do que preso na cena.
        target.soundFont = host_.soundFont->libraryFile();
    }
    // Mesmo firmware: a memória dele é uma só, então a atual sai antes de a nova ligar.
    if (mixer_.swapBusy(0) || loader_.firmwareOn(1, target.firmware)) {
        releaseTrack();
        return;
    }
    auto *current = track();
    juce::String error;
    auto next = target.firmware.isEmpty() ? nullptr : host_.createTrack(target.firmware, error);
    if (auto *firmware = dynamic_cast<FirmwareTrack *>(next.get());
        firmware != nullptr && target.scene.isNotEmpty())
        for (const auto &row : grid_)
            for (const auto &cell : row)
                if (cell && cell->info.id == target.scene)
                    firmware->useScene(wantedImage_.getData(), wantedImage_.getSize(), cell->panel);
    if (next == nullptr && target.firmware.isNotEmpty()) {
        giveUp(utf8("O instrumento não ligou: ") + error);
        return;
    }
    if (next != nullptr)
        loader_.prepareTrack(*next);
    bool letRing = false;
    if (current != nullptr) {
        const bool rhythm =
            (current->board().leds().buttons & (1u << static_cast<uint32_t>(ButtonId::Play))) != 0;
        letRing = !rhythm && (current->holding() || current->secondsSinceKey() < kRingWindow);
    }
    if (!loader_.changeTrack(1, target.firmware, target.scene, std::move(next), letRing, kBlendSeconds))
        return; // outra troca começou agora; tenta na próxima
    const auto done = std::move(target);
    wanted_.reset();
    wantedImage_.reset();
    if (done.scene.isEmpty()) {
        restoreSoundFont_ = normalSoundFont_;
        restoreSince_ = juce::Time::getMillisecondCounter();
        restoreRequested_ = false;
    }
    sceneOnTrack_ = done.scene.isNotEmpty();
    status_.playingBank = sceneOnTrack_ ? done.bank : -1;
    status_.playingOption = sceneOnTrack_ ? done.option : -1;
    changed();
    if (host_.trackChanged)
        host_.trackChanged(done.firmware, sceneOnTrack_);
}

// ---------------------------------------------------------------- painel virtual

void Engine::control(ControlKind kind, int index, float value, bool relative) {
    if (kind == ControlKind::Pad && status_.active && !status_.padsToFirmware) {
        if (value <= 0.0f || index < 0)
            return;
        if (index < kBanks)
            selectBank(index);
        else
            selectOption(index - kBanks);
        return;
    }
    if (!host_.playControl)
        return;
    if (kind != ControlKind::Knob || !relative || index < 0 || index >= VirtualBoard::kKnobCount) {
        host_.playControl(kind, index, value, relative);
        return;
    }
    const auto *current = track();
    if (current == nullptr)
        return;
    const bool positional = readsKnobPosition(current->info().id);
    if (index != 4 && !positional) {
        host_.playControl(kind, index, value, true);
        host_.playControl(kind, index, 0.0f,
                          true); // encoder em repouso: o passo não fica guardado como posição
        return;
    }
    // Estes leem a posição do knob, e o K5 é o volume geral: um passo vira um pedaço pequeno da faixa. Entre
    // um gesto e outro vale a placa; no meio dele, o último pedido, que pode ainda não ter chegado lá.
    const auto k = static_cast<size_t>(index);
    const auto now = juce::Time::getMillisecondCounter();
    const auto panel = current->panelPosition();
    const float from = now - knobSentAt_[k] < 300 ? knobSent_[k]
                       : !positional              ? panel.master
                                                  : panel.knobs[k];
    knobSent_[k] = juce::jlimit(0.0f, 1.0f, from + value / 64.0f);
    knobSentAt_[k] = now;
    host_.playControl(kind, index, knobSent_[k], false);
}

bool Engine::copyDisplay(Framebuffer &display) const {
    const auto *current = track();
    if (current == nullptr)
        return false;
    display = current->board().display();
    return true;
}

bool Engine::copyPanel(Panel &panel) const {
    const auto *current = track();
    if (current == nullptr)
        return false;
    const auto &board = current->board();
    panel.keys = board.keysHeld();
    panel.pads = board.padsHeld();
    panel.buttons = board.buttonsHeld();
    for (int i = 0; i < VirtualBoard::kKnobCount; ++i)
        panel.knobs[static_cast<size_t>(i)] = board.knob(i);
    if (!readsKnobPosition(current->info().id)) // nos outros o K5 é o volume geral
        panel.knobs[4] = static_cast<float>(board.masterRaw()) / 4096.0f;
    for (int i = 0; i < VirtualBoard::kFaderCount; ++i)
        panel.faders[static_cast<size_t>(i)] = board.fader(i);
    panel.leds = board.leds();
    return true;
}

} // namespace cartucho::live
