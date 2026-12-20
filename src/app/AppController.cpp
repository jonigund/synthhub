#include "AppController.h"
#include "live/LiveEngine.h"
#include <cstring>
#include <map>

#include "core/AppDataFolder.h"

#include "firmware/FirmwareRegistry.h"
#if CARTUCHO_HAS_PACKS
#include "packs/PackManager.h"
#endif
#include "firmware/sf2player/Sf2PlayerModule.h"
#include "profiles/Overrides.h"
#include "profiles/ProfileLoader.h"
#include "sf2/Sf2LibraryStore.h"
#include "sf2/Sf2PlaybackEngine.h"
#include "sf2/Sf2Synth.h"
#include "tracks/FirmwareTrack.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <future>

namespace cartucho {
class Sf2PreviewJob final : public juce::ThreadPoolJob {
  public:
    Sf2PreviewJob(AppController &controller, juce::File file, int bank, int program, int note, int velocity)
        : ThreadPoolJob("Load SF2 preview"), controller_(controller), file_(std::move(file)), bank_(bank),
          program_(program), note_(note), velocity_(velocity) {}

    JobStatus runJob() override {
        sf2::Library library;
        juce::String error;
        if (!sf2::Library::open(file_, library, error))
            return jobHasFinished;
        auto synth = std::make_unique<sf2::Synth>();
        synth->prepare(controller_.audioSampleRate() > 0.0 ? controller_.audioSampleRate() : 44100.0);
        if (!synth->loadPreset(std::move(library), bank_, program_, error))
            return jobHasFinished;
        synth->noteOn(0, note_, velocity_);
        controller_.publishSf2Preview(std::move(synth));
        return jobHasFinished;
    }

  private:
    AppController &controller_;
    juce::File file_;
    int bank_, program_, note_, velocity_;
};

class Sf2LoadJob final : public juce::ThreadPoolJob {
  public:
    Sf2LoadJob(sf2::Sf2PlaybackEngine &engine, juce::File file, double sampleRate, int bank = -1,
               int program = -1)
        : ThreadPoolJob("Load SoundFont"), engine_(engine), file_(std::move(file)), sampleRate_(sampleRate),
          bank_(bank), program_(program) {}
    JobStatus runJob() override {
        juce::String error;
        if (bank_ >= 0 && program_ >= 0)
            engine_.load(file_, bank_, program_, sampleRate_, error);
        else
            engine_.loadLibrary(file_, sampleRate_, error);
        return jobHasFinished;
    }

  private:
    sf2::Sf2PlaybackEngine &engine_;
    juce::File file_;
    double sampleRate_;
    int bank_, program_;
};

namespace {
juce::File resolveAssets(juce::File requested, const juce::File &appFolder) {
    if (requested.isDirectory())
        return requested;
    auto executable = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getParentDirectory();
    juce::Array<juce::File> candidates{executable.getChildFile("assets"),
                                       executable.getChildFile("../Resources/assets")};
#if JUCE_ANDROID
    candidates.add(appFolder.getParentDirectory().getChildFile("files/assets"));
#endif
#if !defined(CARTUCHO_PACKAGED_BUILD)
    candidates.add(juce::File(CARTUCHO_SOURCE_DIR).getChildFile("assets"));
#endif
    for (const auto &candidate : candidates)
        if (candidate.isDirectory())
            return candidate;
    return {};
}
juce::File defaultAppFolder() {
    const auto base = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
    return cartucho::appDataFolder(base);
}
juce::String typeName(TrackType type) {
    switch (type) {
    case TrackType::Firmware:
        return "Firmware";
    default:
        return "Vazia";
    }
}

juce::String safeDeviceKey(const juce::String &key) {
    juce::String safe;
    for (int i = 0; i < key.length(); ++i) {
        const auto c = key[i];
        safe += ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' ||
                 c == '_')
                    ? juce::String::charToString(c)
                    : juce::String("_");
    }
    return safe.isEmpty() ? juce::String("unknown-device") : safe;
}
} // namespace

#if CARTUCHO_HAS_PACKS
void AppController::configurePacks(const juce::String &keyId, const juce::String &publicKeyHex) {
    for (const auto &id : packIds_)
        FirmwareRegistry::instance().remove(id);
    packIds_.clear();
    packs_.reset();
    juce::MemoryBlock key;
    key.loadFromHexString(publicKeyHex);
    packs::TrustedKey trusted{keyId, {}};
    if (keyId.isEmpty() || key.getSize() != trusted.key.size())
        return;
    key.copyTo(trusted.key.data(), 0, trusted.key.size());
    // Neste ponto o registro só tem os embutidos: um pacote não pode usar o nome de nenhum deles.
    const packs::VerifyOptions options{
        {trusted}, packs::currentPlatform(), CARTUCHO_APP_VERSION, FirmwareRegistry::instance().ids()};
    packs_ = std::make_shared<packs::PackManager>(appFolder_.getChildFile("packs"), options);
    packIds_ = packs::registerInstalled(packs_);
}
bool AppController::packsConfigured() const { return packs_ != nullptr; }
bool AppController::firmwarePackIsDowngrade(const juce::File &file) const {
    return packs_ != nullptr && packs_->isDowngrade(file);
}
juce::Result AppController::installFirmwarePack(const juce::File &file, bool allowDowngrade) {
    if (packs_ == nullptr)
        return juce::Result::fail(juce::String::fromUTF8("Este app não aceita pacotes de firmware."));
    collectRetired();
    const auto result = packs_->install(file, allowDowngrade);
    if (result.wasOk())
        packIds_.addArray(packs::registerInstalled(packs_));
    return result;
}
juce::Result AppController::removeFirmwarePack(const juce::String &id) {
    if (packs_ == nullptr || !packIds_.contains(id))
        return juce::Result::fail(juce::String::fromUTF8("Este firmware não é um pacote instalado."));
    if (activeFirmwareId() == id)
        return juce::Result::fail(juce::String::fromUTF8("Troque de firmware antes de remover este."));
    collectRetired();
    const auto result = packs_->remove(id);
    if (result.wasOk()) {
        FirmwareRegistry::instance().remove(id);
        packIds_.removeString(id);
    }
    return result;
}
#else
void AppController::configurePacks(const juce::String &, const juce::String &) {}
bool AppController::packsConfigured() const { return false; }
bool AppController::firmwarePackIsDowngrade(const juce::File &) const { return false; }
juce::Result AppController::installFirmwarePack(const juce::File &, bool) {
    return juce::Result::fail(juce::String::fromUTF8("Este app não aceita pacotes de firmware."));
}
juce::Result AppController::removeFirmwarePack(const juce::String &) {
    return juce::Result::fail(juce::String::fromUTF8("Este app não aceita pacotes de firmware."));
}
#endif

std::vector<AppController::FirmwareEntry> AppController::firmwareEntries() const {
    std::vector<FirmwareEntry> result;
    const auto active = activeFirmwareId();
#if CARTUCHO_HAS_PACKS
    if (packs_ != nullptr)
        for (const auto &m : packs_->installed())
            if (packIds_.contains(m.id))
                result.push_back(
                    {m.id, m.name, m.version, m.license, m.sourceUrl, true, m.commercialUse, m.id == active});
#endif
    for (const auto &id : FirmwareRegistry::instance().ids()) {
        if (packIds_.contains(id))
            continue;
        if (const auto module = FirmwareRegistry::instance().create(id)) {
            const auto info = module->info();
            result.push_back({id,
                              info.name,
                              info.version,
                              info.license,
                              {},
                              false,
                              id != "smktron" && id != "fmel1",
                              id == active});
        }
    }
    return result;
}

std::unique_ptr<Track> AppController::createFirmwareTrack(const juce::String &id, juce::String &error) const {
    // O painel da pista recebe eventos já traduzidos (tipo + índice) de qualquer aparelho. Ele
    // precisa dos 4 faders: sem eles o AutoFit usava K5-K8 no lugar de F1-F4 e os faders físicos se
    // perdiam.
    auto profile = genericProfile();
    for (uint16_t i = 0; i < 4; ++i) {
        ProfileControl fader;
        fader.id = ("fader" + juce::String(i + 1)).toRawUTF8();
        fader.kind = ControlKind::Fader;
        fader.index = i;
        fader.msg = ProfileMsg::Cc;
        fader.channel = 0;
        fader.number = static_cast<uint8_t>(102 + i); // só identifica o controle; não é lido do MIDI
        profile.controls.push_back(fader);
    }
    auto module = FirmwareRegistry::instance().create(id);
    if (!module) {
        error = "firmware desconhecido: " + id;
        return std::unique_ptr<Track>{};
    }
    if (id == "sf2player")
        if (auto *player = dynamic_cast<Sf2PlayerModule *>(module.get()))
            player->setEngine(sf2Engine_.get());
    AutoFitResult mapping;
    if (auto r = Overrides::applyFor(appFolder_, id, profile, VirtualPanel{}, mapping); r.failed()) {
        error = r.getErrorMessage();
        return std::unique_ptr<Track>{};
    }
    return std::unique_ptr<Track>(std::make_unique<FirmwareTrack>(
        std::move(module), profile, mapping, VirtualPanel{}, appFolder_.getChildFile("flash")));
}

void AppController::createLive() {
    live::Host host;
    host.createTrack = [this](const juce::String &id, juce::String &error) {
        return createFirmwareTrack(id, error);
    };
    host.leavingNormal = [this] {
        captureFirmwarePanel(true);
        panelCaptureFor_.clear(); // os controles de uma cena não viram os do firmware
        pendingRestore_.clear();
    };
    host.trackChanged = [this](const juce::String &id, bool scene) {
        if (scene)
            loadFirmwareMappings(id);
        else
            activateFirmwareMappings(id);
    };
    host.audioRunning = [this] { return audio_.isActive(); };
    host.songLoading = [this] { return songPreparation_.valid(); };
    host.playControl = [this](ControlKind kind, int index, float value, bool relative) {
        playFirmwareControl(kind, index, value, relative);
    };
    host.findSoundFont = [this](const juce::String &name) {
        const auto file = sf2::LibraryStore(appFolder_).folder().getChildFile(name + ".sf2");
        return file.existsAsFile() ? file : juce::File{};
    };
    host.soundFont = sf2Engine_.get();
    live_ = std::make_unique<live::Engine>(*sceneLoader_, mixer_, appFolder_.getChildFile("live"),
                                           std::move(host));
}

live::LiveBackend &AppController::live() noexcept { return *live_; }

AppController::AppController(juce::File appFolder, juce::File assetFolder,
                             MidiHub::DeviceProvider midiProvider)
    // Pasta pedida que ainda não existe é criada: cair na pasta padrão gravaria nos dados do usuário.
    : appFolder_(appFolder != juce::File() ? appFolder : defaultAppFolder()),
      assetFolder_(resolveAssets(assetFolder, appFolder_)), midi_(std::move(midiProvider)) {
    sf2Engine_ = std::make_unique<sf2::Sf2PlaybackEngine>();
    appFolder_.createDirectory();
    {
        sf2::LibraryStore soundFonts(appFolder_);
        const auto selected = soundFonts.lastSelected();
        if (selected.isNotEmpty()) {
            const auto file = soundFonts.folder().getChildFile(selected);
            if (file.existsAsFile())
                loadSoundFont(file);
        }
    }
#if CARTUCHO_HAS_PACKS
    configurePacks(CARTUCHO_PACK_KEY_ID, CARTUCHO_PACK_PUBLIC_KEY);
#endif
    mixer_.prepare(48000.0, 2048);
    audio_.setRenderer(this);
    for (const auto &file :
         assetFolder_.getChildFile("profiles").findChildFiles(juce::File::findFiles, false, "*.json")) {
        Profile profile;
        if (ProfileLoader::loadFile(file, profile).wasOk())
            profiles_.push_back(std::move(profile));
    }
    const auto userProfiles = appFolder_.getChildFile("profiles");
    for (const auto &file : userProfiles.findChildFiles(juce::File::findFiles, false, "*.json")) {
        Profile profile;
        if (ProfileLoader::loadFile(file, profile).wasOk())
            profiles_.push_back(std::move(profile));
    }

    SceneLibrary library{assetFolder_.getChildFile("routing"), appFolder_.getChildFile("routing")};
    sceneLoader_ = std::make_unique<SceneLoader>(
        mixer_, router_, library,
        [this](const SongTrack &spec, juce::String &error) {
            return createFirmwareTrack(spec.firmware, error);
        },
        48000.0, 2048);
    createLive();
    {
        const auto saved = appFolder_.getChildFile("active-controller.txt");
        if (saved.existsAsFile())
            chosenController_ = saved.loadFileAsString().trim();
    }
    for (auto &row : heldPanelKey_)
        row.fill(-1);
    heldOutgoingKey_ = heldPanelKey_;
    midi_.setDisabledPolicy(
        [this](const std::vector<MidiHub::Device> &devices) { return controllerPolicy(devices); });
    midi_.refreshDevices(); // aplica a escolha: o MidiHub abriu todas as portas antes de a política existir
    midi_.onDevicesChanged = [this] { refreshDevices(); };
    refreshDevices();
    loadFirmwarePanelValues();
    juce::String ignored;
    openDefaultScene(ignored);
    activateFirmwareMappings(activeFirmwareId());
    if (juce::MessageManager::getInstanceWithoutCreating() != nullptr)
        startTimerHz(30);
}

AppController::~AppController() {
    stopTimer();
    captureFirmwarePanel(true);
    sf2PreviewJobs_.removeAllJobs(true, -1);
    stopAudio();
    audio_.setRenderer(nullptr);
    live_.reset();
    if (sceneLoader_) {
        for (int i = 0; i < 8; ++i)
            if (auto *track = sceneLoader_->track(i + 1))
                if (auto *firmware = dynamic_cast<FirmwareTrack *>(track))
                    firmware->saveState();
        collectRetired();
    }
    for (const auto &id : packIds_)
        FirmwareRegistry::instance().remove(id);
}

bool AppController::startAudio() { return audio_.start(); }
void AppController::stopAudio() { audio_.stop(); }
void AppController::prepareForAudio(double sampleRate, int maxBlock) {
    if (sceneLoader_)
        sceneLoader_->prepareAudio(sampleRate, maxBlock);
    else
        mixer_.prepare(sampleRate, maxBlock);
}

namespace {
// Portas virtuais não são teclados: continuam abertas e fora da escolha de controlador.
bool isPhysicalController(const juce::String &name) {
    return !name.containsIgnoreCase("midi through") && !name.containsIgnoreCase("virtual") &&
           !name.containsIgnoreCase("loopback");
}
// ALSA: "cliente-porta"; portas do mesmo cliente são o mesmo aparelho. Fora do ALSA, cada porta é um
// aparelho.
juce::String physicalKey(const MidiHub::Device &device) {
    const auto client = device.stableId.upToFirstOccurrenceOf("-", false, false);
    const auto port = device.stableId.fromFirstOccurrenceOf("-", false, false);
    if (client.isNotEmpty() && port.isNotEmpty() && client.containsOnly("0123456789") &&
        port.containsOnly("0123456789"))
        return "alsa:" + client;
    return "id:" + device.stableId;
}
} // namespace

std::vector<AppController::ControllerInfo> AppController::controllers() const {
    const auto devices = midi_.devices();
    std::map<juce::String, std::vector<const MidiHub::Device *>> groups;
    std::vector<juce::String> order;
    for (const auto &device : devices)
        if (device.connected && isPhysicalController(device.name)) {
            const auto key = physicalKey(device);
            if (groups.count(key) == 0)
                order.push_back(key);
            groups[key].push_back(&device);
        }
    std::vector<ControllerInfo> result;
    for (const auto &key : order) {
        const auto &members = groups[key];
        // A mesma porta que mirrorPorts mantém: a primeira do aparelho.
        const auto *representative = members.front();
        ControllerInfo info;
        info.id = representative->stableId;
        info.name = representative->name;
        for (const char *suffix : {"-Private", "-Master"})
            if (info.name.endsWithIgnoreCase(suffix))
                info.name = info.name.dropLastCharacters(static_cast<int>(std::strlen(suffix)));
        info.connected = true;
        info.index = representative->index;
        info.active = std::any_of(members.begin(), members.end(), [](auto *d) { return d->enabled; });
        const auto match = DeviceMatcher::choose(profiles_, representative->name, {});
        info.profile = match.index >= 0 ? profiles_[static_cast<size_t>(match.index)].name
                                        : juce::String::fromUTF8("Sem perfil");
        result.push_back(std::move(info));
    }
    return result;
}

std::set<juce::String> AppController::controllerPolicy(const std::vector<MidiHub::Device> &devices) const {
    std::map<juce::String, std::vector<const MidiHub::Device *>> groups;
    std::vector<juce::String> order;
    for (const auto &device : devices)
        if (device.connected && isPhysicalController(device.name)) {
            const auto key = physicalKey(device);
            if (groups.count(key) == 0)
                order.push_back(key);
            groups[key].push_back(&device);
        }
    std::set<juce::String> disabled;
    if (groups.size() < 2)
        return disabled; // um aparelho só: sempre ligado
    // Escolha do usuário; sem ela (ou desconectado), o SMK-37 e depois o primeiro da lista.
    juce::String keep;
    for (const auto &key : order)
        for (const auto *device : groups[key])
            if (chosenController_.isNotEmpty() && device->stableId == chosenController_)
                keep = key;
    if (keep.isEmpty())
        for (const auto &key : order)
            for (const auto *device : groups[key])
                if (keep.isEmpty() && device->name.containsIgnoreCase("smk-37"))
                    keep = key;
    if (keep.isEmpty())
        keep = order.front();
    for (const auto &key : order)
        if (key != keep)
            for (const auto *device : groups[key])
                disabled.insert(device->stableId);
    return disabled;
}

void AppController::selectController(const juce::String &id) {
    if (id == chosenController_)
        return;
    chosenController_ = id;
    appFolder_.getChildFile("active-controller.txt").replaceWithText(id);
    midi_.refreshDevices(); // fecha as portas dos outros e abre a escolhida
}

std::set<uint16_t> AppController::mirrorPorts(const std::vector<MidiHub::Device> &devices) const {
    // No Linux (ALSA) o identificador é "cliente-porta": portas do mesmo cliente são o mesmo aparelho.
    const auto alsaClient = [](const juce::String &id) {
        const auto client = id.upToFirstOccurrenceOf("-", false, false);
        const auto port = id.fromFirstOccurrenceOf("-", false, false);
        return client.isNotEmpty() && port.isNotEmpty() && client.containsOnly("0123456789") &&
                       port.containsOnly("0123456789")
                   ? client
                   : juce::String{};
    };
    std::set<uint16_t> skipped;
    std::map<juce::String, uint16_t> keptByClient;
    std::map<int, uint16_t> keptByProfile;
    for (const auto &device : devices) {
        if (!device.connected || !device.enabled)
            continue;
        const int profile = DeviceMatcher::choose(profiles_, device.name, {}).index;
        if (profile < 0)
            continue;
        const auto client = alsaClient(device.stableId);
        if (client.isNotEmpty() && keptByClient.count(client) > 0) {
            skipped.insert(device.index);
            continue;
        }
        // Fora do ALSA: a porta "Private" é o espelho da "Master" do mesmo perfil.
        const auto other = keptByProfile.find(profile);
        if (other != keptByProfile.end() && device.name.containsIgnoreCase("private")) {
            skipped.insert(device.index);
            continue;
        }
        if (other != keptByProfile.end()) {
            for (const auto &previous : devices)
                if (previous.index == other->second && previous.name.containsIgnoreCase("private"))
                    skipped.insert(previous.index);
        }
        keptByProfile[profile] = device.index;
        if (client.isNotEmpty())
            keptByClient[client] = device.index;
    }
    // Portas sem perfil de um cliente ALSA que já tem um aparelho reconhecido.
    for (const auto &device : devices) {
        const auto client = alsaClient(device.stableId);
        if (device.connected && client.isNotEmpty() && keptByClient.count(client) > 0 &&
            keptByClient[client] != device.index)
            skipped.insert(device.index);
    }
    return skipped;
}

Profile AppController::genericProfile() const {
    Profile profile;
    profile.id = "generic-keyboard";
    profile.name = juce::String::fromUTF8("Teclado MIDI genérico");
    profile.keys.count = 128;
    profile.keys.lowestNote = 0;
    profile.keys.channel = 0; // wildcard for a profile-less MIDI keyboard
    auto addCc = [&](const char *id, ControlKind kind, uint16_t index, uint8_t cc) {
        ProfileControl c;
        c.id = id;
        c.kind = kind;
        c.index = index;
        c.msg = ProfileMsg::Cc;
        c.channel = 0;
        c.number = cc;
        profile.controls.push_back(c);
    };
    addCc("mod-wheel", ControlKind::ModWheel, 0, 1);
    addCc("sustain", ControlKind::Pedal, 0, 64);
    for (uint16_t i = 0; i < 8; ++i)
        addCc(("knob" + juce::String(i + 1)).toRawUTF8(), ControlKind::Knob, i, static_cast<uint8_t>(16 + i));
    ProfileControl pitch;
    pitch.id = "pitch-wheel";
    pitch.kind = ControlKind::PitchWheel;
    pitch.msg = ProfileMsg::PitchBend;
    pitch.channel = 0;
    profile.controls.push_back(pitch);
    for (uint16_t i = 0; i < 16; ++i) {
        ProfileControl pad;
        pad.id = "pad" + juce::String(i + 1);
        pad.kind = ControlKind::Pad;
        pad.index = i;
        pad.msg = ProfileMsg::Note;
        // Pads no canal 10, notas 36-51 (padrão GM de bateria). No canal 1 eles tomavam as notas 24-39 do
        // teclado: as teclas graves de um teclado de 61 teclas acionavam pads em vez de tocar.
        pad.channel = 10;
        pad.number = static_cast<uint8_t>(36 + i);
        profile.controls.push_back(pad);
    }
    return profile;
}

void AppController::refreshDevices() {
    const auto devices = midi_.devices();
    bool changed = false;
    previousConnected_ = connected_;
    previousStableIds_ = deviceStableIds_;
    profileDevices_.clear();
    routedDevices_.clear();
    connected_.fill(false);
    deviceStableIds_.fill(juce::String{});
    for (size_t i = 0; i < panelMappings_.size(); ++i) {
        panelMappingPointers_[i].store(nullptr, std::memory_order_release);
        if (panelMappings_[i])
            retiredPanelMappings_.push_back(std::move(panelMappings_[i]));
    }
    panelMapKeys_.fill(juce::String{});
    for (size_t i = 0; i < mappers_.size(); ++i) {
        auto old = std::move(mappers_[i]);
        mapperPointers_[i].store(nullptr, std::memory_order_release);
        if (old)
            retiredMappers_.push_back(std::move(old));
    }
    // Um aparelho com perfil próprio pode expor várias portas que repetem as mesmas mensagens (o SMK-37 tem
    // "Private", "Master" e uma terceira porta sem nome). Fica só uma porta por aparelho; as outras seriam
    // notas em dobro ou, na porta sem nome, notas soltas ao apertar botões.
    const auto skipped = mirrorPorts(devices);
    for (const auto &device : devices) {
        if (device.index >= mappers_.size() || !device.connected || !device.enabled ||
            skipped.count(device.index) > 0)
            continue;
        const auto match = DeviceMatcher::choose(profiles_, device.name, {});
        Profile profile = match.index >= 0 ? profiles_[static_cast<size_t>(match.index)] : genericProfile();
        genericDevices_[device.index].store(match.index < 0, std::memory_order_release);
        deviceProfiles_[device.index] = profile;
        mappers_[device.index] = std::make_unique<ProfileMapper>(deviceProfiles_[device.index], device.index);
        mapperPointers_[device.index].store(mappers_[device.index].get(), std::memory_order_release);
        connected_[device.index] = true;
        deviceStableIds_[device.index] = device.stableId;
        panelMapKeys_[device.index] = device.stableId.isNotEmpty() ? device.stableId : device.name;
        auto mappings = std::make_unique<ControlMappings>();
        const auto key = panelMapKeys_[device.index];
        const auto destination = panelMappingFile(activeFirmwareId(), key);
        auto legacy = appFolder_.getChildFile("midi-mappings").getChildFile(safeDeviceKey(key) + ".json");
        if (sceneLoader_ && sceneLoader_->hasScene() && !destination.existsAsFile() &&
            legacy.existsAsFile() && ControlMappings::load(legacy, key, *mappings).wasOk() &&
            mappings->save(destination, key).wasOk())
            legacy.moveFileTo(legacy.getSiblingFile(legacy.getFileNameWithoutExtension() + ".migrado"));
        ControlMappings::load(destination, key, *mappings);
        panelMappingPointers_[device.index].store(mappings.get(), std::memory_order_release);
        panelMappings_[device.index] = std::move(mappings);
        panelHasPrevious_[device.index].fill(false);
        // Um teclado de verdade tem preferência sobre portas virtuais de loopback ("Midi Through").
        const bool virtualPort = device.name.containsIgnoreCase("midi through");
        if (!virtualPort || profileDevices_.count(profile.id) == 0)
            profileDevices_[profile.id] = device.index;
        routedDevices_.emplace(profile.id, device.index);
        changed = true;
    }
    // The generic mapper is always available to an injected/offline device 0.
    if (!connected_[0]) {
        deviceProfiles_[0] = genericProfile();
        genericDevices_[0].store(true, std::memory_order_release);
        mappers_[0] = std::make_unique<ProfileMapper>(deviceProfiles_[0], 0);
        mapperPointers_[0].store(mappers_[0].get(), std::memory_order_release);
        if (profileDevices_.count("generic-keyboard") == 0)
            profileDevices_["generic-keyboard"] = 0;
        routedDevices_.emplace("generic-keyboard", 0);
        panelMapKeys_[0] = "generic-keyboard";
        auto mappings = std::make_unique<ControlMappings>();
        const auto destination = panelMappingFile(activeFirmwareId(), panelMapKeys_[0]);
        auto legacy = appFolder_.getChildFile("midi-mappings").getChildFile("generic-keyboard.json");
        if (sceneLoader_ && sceneLoader_->hasScene() && !destination.existsAsFile() &&
            legacy.existsAsFile() && ControlMappings::load(legacy, panelMapKeys_[0], *mappings).wasOk() &&
            mappings->save(destination, panelMapKeys_[0]).wasOk())
            legacy.moveFileTo(legacy.getSiblingFile("generic-keyboard.migrado"));
        ControlMappings::load(destination, panelMapKeys_[0], *mappings);
        panelMappingPointers_[0].store(mappings.get(), std::memory_order_release);
        panelMappings_[0] = std::move(mappings);
        panelHasPrevious_[0].fill(false);
    }
    changed = previousConnected_ != connected_;
    for (size_t i = 0; i < deviceStableIds_.size(); ++i)
        changed |= previousStableIds_[i] != deviceStableIds_[i];
    if (sceneLoader_)
        sceneLoader_->setDevices(profileDevices_);
    if (sceneLoader_ && sceneLoader_->hasScene()) {
        if (songIndex_ >= 0 && !setlist_.songs[static_cast<size_t>(songIndex_)].routing.isEmpty()) {
            RoutingConfig updated;
            auto routeFile = appFolder_.getChildFile("routing").getChildFile(
                setlist_.songs[static_cast<size_t>(songIndex_)].routing);
            if (!routeFile.existsAsFile())
                routeFile = assetFolder_.getChildFile("routing").getChildFile(
                    setlist_.songs[static_cast<size_t>(songIndex_)].routing);
            if (RoutingLoader::loadFile(routeFile, updated).wasOk())
                activeRouting_ = std::move(updated);
        }
        router_.publishAll(activeRouting_.zones, routedDevices_);
        rebuildParameterTargets();
    }
    if (changed) {
        uint32_t disconnectedMask = 0;
        for (size_t i = 0; i < connected_.size(); ++i)
            if (previousConnected_[i] && (!connected_[i] || previousStableIds_[i] != deviceStableIds_[i]))
                disconnectedMask |= uint32_t{1} << i;
        pendingDisconnects_.fetch_or(disconnectedMask, std::memory_order_release);
    }
}

bool AppController::openDefaultScene(juce::String &error) {
    const auto lastSetlist = appFolder_.getChildFile("setlists/last.json");
    const auto example =
        lastSetlist.existsAsFile() ? lastSetlist : assetFolder_.getChildFile("setlists/default.json");
    if (example.existsAsFile()) {
        if (auto r = SetlistLoader::loadFile(example, setlist_); r.failed()) {
            error = r.getErrorMessage();
            return false;
        }
    } else {
        setlist_.name = juce::String::fromUTF8("Setlist padrão");
        Song song;
        song.name = "Inicial";
        song.routing = "default.json";
        SongTrack fw;
        fw.slot = 1;
        fw.type = "firmware";
        fw.firmware = "atelier";
        song.tracks.push_back(fw);
        setlist_.songs.push_back(song);
    }
    if (setlist_.songs.empty()) {
        error = juce::String::fromUTF8("setlist padrão sem músicas");
        return false;
    }
    return loadSong(0, error);
}

bool AppController::loadSong(int index, juce::String &error) {
    if (!requestLoadSong(index, error))
        return false;
    auto result = songPreparation_.get();
    preparedSongIndex_ = -1;
    error = result.second;
    return commitPreparedSong(index, std::move(result.first), error);
}

bool AppController::requestLoadSong(int index, juce::String &error) {
    if (live_->ownsTrack()) {
        error = juce::String::fromUTF8("Saia do Modo Live para trocar de música.");
        return false;
    }
    if (index < 0 || index >= static_cast<int>(setlist_.songs.size())) {
        error = juce::String::fromUTF8("índice de música inválido");
        return false;
    }
    if (songPreparation_.valid()) {
        error = juce::String::fromUTF8("preparação de música já em andamento");
        return false;
    }
    const Song candidate = setlist_.songs[static_cast<size_t>(index)];
    pendingSongUpdate_.reset();
    preparedSongIndex_ = index;
    songPreparation_ = std::async(std::launch::async, [this, candidate] {
        juce::String message;
        auto prepared = sceneLoader_->prepare(candidate, message);
        return std::make_pair(std::move(prepared), message);
    });
    return true;
}

bool AppController::commitPreparedSong(int index, std::unique_ptr<SceneLoader::Prepared> prepared,
                                       juce::String &error) {
    if (!prepared)
        return false;
    if (live_->ownsTrack()) { // uma cena entrou enquanto a música carregava
        error = juce::String::fromUTF8("Saia do Modo Live para trocar de música.");
        return false;
    }
    const auto previousFirmware = activeFirmwareId();
    if (!sceneLoader_->commit(std::move(prepared), error))
        return false;
    songIndex_ = index;
    if (activeFirmwareId() != previousFirmware)
        activateFirmwareMappings(activeFirmwareId());
    activeRouting_ = {};
    if (!setlist_.songs[static_cast<size_t>(index)].routing.isEmpty()) {
        auto routeFile = appFolder_.getChildFile("routing").getChildFile(
            setlist_.songs[static_cast<size_t>(index)].routing);
        if (!routeFile.existsAsFile())
            routeFile = assetFolder_.getChildFile("routing").getChildFile(
                setlist_.songs[static_cast<size_t>(index)].routing);
        RoutingLoader::loadFile(routeFile, activeRouting_);
    }
    rebuildParameterTargets();
    return true;
}
bool AppController::nextSong(juce::String &error) {
    if (setlist_.songs.empty()) {
        error = "setlist vazia";
        return false;
    }
    return requestLoadSong((songIndex_ + 1) % static_cast<int>(setlist_.songs.size()), error);
}

void AppController::render(juce::AudioBuffer<float> &buffer) noexcept {
    followPedal();
    const uint32_t disconnects = pendingDisconnects_.exchange(0, std::memory_order_acq_rel);
    if (disconnects != 0) {
        RoutedEvent releases[Router::kMaxOutputs]{};
        for (uint16_t device = 0; device < 16; ++device) {
            if ((disconnects & (uint32_t{1} << device)) == 0)
                continue;
            int released;
            do {
                released = router_.releaseDevice(device, releases, Router::kMaxOutputs);
                for (int i = 0; i < released; ++i) {
                    const auto &event = releases[i].event;
                    if (releases[i].track == 1 && event.kind == ControlKind::Pedal)
                        pedalNow_ = event.value;
                    if (auto *track = mixer_.track(releases[i].track - 1))
                        track->handle(event);
                    releaseOnOutgoing(releases[i].track, event);
                }
            } while (released == Router::kMaxOutputs);
        }
    }
    RawMidi raw[256];
    int count = midi_.drain(raw, 256);
    for (int i = 0; i < count; ++i)
        processMidi(raw[i]);
    auto read = virtualMidiRead_.load(std::memory_order_relaxed);
    const auto write = virtualMidiWrite_.load(std::memory_order_acquire);
    while (read != write) {
        processMidi(virtualMidi_[read % virtualMidi_.size()]);
        ++read;
    }
    virtualMidiRead_.store(read, std::memory_order_release);
    auto panelRead = panelRead_.load(std::memory_order_relaxed);
    const auto panelWrite = panelWrite_.load(std::memory_order_acquire);
    while (panelRead != panelWrite) {
        applyToPanel(panelEvents_[panelRead % panelEvents_.size()]);
        ++panelRead;
    }
    panelRead_.store(panelRead, std::memory_order_release);
    pumpGenericOctave();
    mixer_.process(buffer);
    sf2PreviewReading_.store(true, std::memory_order_release);
    if (auto *preview = sf2Preview_.load(std::memory_order_acquire)) {
        const int channels = buffer.getNumChannels();
        const int total = buffer.getNumSamples();
        if (channels <= 0) {
            sf2PreviewReading_.store(false, std::memory_order_release);
            return;
        }
        int offset = 0;
        auto remaining = sf2PreviewFrames_.load(std::memory_order_relaxed);
        if (remaining > 0) {
            remaining = sf2PreviewFrames_.fetch_sub(total, std::memory_order_relaxed) - total;
            if (remaining <= 0)
                preview->allNotesOff(0);
        }
        // Soma linear (sem saturar a mixagem); quando a nota de pré-escuta e a soltura acabam, para de somar.
        // Antes havia um tanh aqui, aplicado à mixagem inteira e para sempre depois da primeira pré-escuta.
        const bool idle = remaining <= 0 && preview->activeVoices() == 0;
        while (!idle && offset < total) {
            const int n = std::min<int>(static_cast<int>(sf2PreviewLeft_.size()), total - offset);
            preview->render(sf2PreviewLeft_.data(), sf2PreviewRight_.data(), n);
            auto *outL = buffer.getWritePointer(0) + offset;
            auto *outR = channels > 1 ? buffer.getWritePointer(1) + offset : nullptr;
            for (int i = 0; i < n; ++i) {
                outL[i] += 0.5f * sf2PreviewLeft_[static_cast<size_t>(i)];
                if (outR != nullptr)
                    outR[i] += 0.5f * sf2PreviewRight_[static_cast<size_t>(i)];
            }
            offset += n;
        }
    }
    sf2PreviewReading_.store(false, std::memory_order_release);
}

void AppController::renderRawMidi(const RawMidi &raw) noexcept { processMidi(raw); }

void AppController::processMidi(const RawMidi &raw) noexcept {
    bool waiting = true;
    if (panelLearnArmed_.compare_exchange_strong(waiting, false, std::memory_order_acq_rel)) {
        const auto write = panelLearnWrite_.load(std::memory_order_relaxed);
        const auto read = panelLearnRead_.load(std::memory_order_acquire);
        if (write - read < panelLearnEvents_.size()) {
            panelLearnEvents_[write % panelLearnEvents_.size()].raw = raw;
            panelLearnWrite_.store(write + 1, std::memory_order_release);
        }
        return;
    }
    if (learningActive_.load(std::memory_order_relaxed)) {
        const auto write = learnWrite_.load(std::memory_order_relaxed);
        const auto read = learnRead_.load(std::memory_order_acquire);
        if (write - read < learnEvents_.size()) {
            learnEvents_[write % learnEvents_.size()] = raw;
            learnWrite_.store(write + 1, std::memory_order_release);
        }
    }
    if (raw.device >= mapperPointers_.size())
        return;
    mapperReaders_.fetch_add(1, std::memory_order_acquire);
    const auto *panelMap = panelMappingPointers_[raw.device].load(std::memory_order_acquire);
    ControlEvent panelEvent{};
    if (panelMap &&
        panelMap->map(raw, panelEvent, panelPreviousValues_[raw.device], panelHasPrevious_[raw.device])) {
        handlePanelControl(panelEvent);
        mapperReaders_.fetch_sub(1, std::memory_order_release);
        return;
    }
    auto *mapper = mapperPointers_[raw.device].load(std::memory_order_acquire);
    ControlEvent event{};
    if (mapper && mapper->map(raw, event))
        handleControl(event);
    mapperReaders_.fetch_sub(1, std::memory_order_release);
}

juce::String AppController::activeFirmwareId() const {
    if (sceneLoader_)
        if (auto *track = dynamic_cast<FirmwareTrack *>(sceneLoader_->track(1)))
            return track->info().id;
    if (live_ != nullptr && live_->firmwareOnTheWay().isNotEmpty())
        return live_->firmwareOnTheWay();
    return "atelier";
}

namespace {
const FirmwareModule *activeModule(const SceneLoader *loader) {
    if (loader)
        if (auto *track = dynamic_cast<const FirmwareTrack *>(loader->track(1)))
            return track->module();
    return nullptr;
}
} // namespace

AppController::SoundCatalog AppController::soundCatalog() const {
    SoundCatalog catalog;
    catalog.firmwareId = activeFirmwareId();
    if (const auto *module = activeModule(sceneLoader_.get())) {
        catalog.version = module->presetCatalogVersion();
        catalog.current = module->currentPreset();
        catalog.layers = module->supportsLayers();
        const int count = module->presetCount();
        catalog.presets.reserve(static_cast<size_t>(juce::jmax(0, count)));
        for (int i = 0; i < count; ++i) {
            catalog.presets.push_back(module->presetInfo(i));
            catalog.layered.push_back(catalog.layers && module->presetIsLayer(i));
        }
    }
    return catalog;
}
uint32_t AppController::soundCatalogVersion() const {
    const auto *module = activeModule(sceneLoader_.get());
    return module ? module->presetCatalogVersion() : 0;
}
int AppController::currentSound() const {
    const auto *module = activeModule(sceneLoader_.get());
    return module ? module->currentPreset() : -1;
}
void AppController::selectSound(int index) {
    if (auto *module = const_cast<FirmwareModule *>(activeModule(sceneLoader_.get())))
        module->requestPreset(index);
}
int AppController::stepSound(int delta) {
    auto *module = const_cast<FirmwareModule *>(activeModule(sceneLoader_.get()));
    const int count = module ? module->presetCount() : 0;
    if (count <= 0)
        return -1;
    const int current = juce::jmax(0, module->currentPreset());
    const int next = ((current + delta) % count + count) % count;
    module->requestPreset(next);
    return next;
}
void AppController::toggleSoundLayer(int index) {
    if (auto *module = const_cast<FirmwareModule *>(activeModule(sceneLoader_.get())))
        module->requestLayerToggle(index);
}

juce::File AppController::panelMappingFile(const juce::String &firmwareId,
                                           const juce::String &deviceKey) const {
    const auto safe = safeDeviceKey(firmwareId) + "--" + safeDeviceKey(deviceKey);
    return appFolder_.getChildFile("midi-mappings").getChildFile(safe + ".json");
}

void AppController::loadFirmwarePanelValues() {
    juce::var root;
    const auto file = appFolder_.getChildFile("firmware-panel.json");
    if (!file.existsAsFile() || !juce::JSON::parse(file.loadFileAsString(), root).wasOk() || !root.isObject())
        return;
    for (const auto &property : root.getDynamicObject()->getProperties()) {
        const auto &entry = property.value;
        if (!entry.isObject() || !entry["knobs"].isArray() || !entry["faders"].isArray())
            continue;
        PanelValues values;
        for (int i = 0; i < 8 && i < entry["knobs"].size(); ++i)
            values.knobs[static_cast<size_t>(i)] =
                juce::jlimit(0.0f, 1.0f, static_cast<float>(entry["knobs"][i]));
        for (int i = 0; i < 4 && i < entry["faders"].size(); ++i)
            values.faders[static_cast<size_t>(i)] = juce::jmin(1.0f, static_cast<float>(entry["faders"][i]));
        firmwarePanelValues_[property.name.toString()] = values;
    }
}

void AppController::saveFirmwarePanelValues() {
    auto *root = new juce::DynamicObject();
    for (const auto &[id, values] : firmwarePanelValues_) {
        auto *entry = new juce::DynamicObject();
        juce::Array<juce::var> knobs, faders;
        for (const float v : values.knobs)
            knobs.add(static_cast<double>(v));
        for (const float v : values.faders)
            faders.add(static_cast<double>(v));
        entry->setProperty("knobs", knobs);
        entry->setProperty("faders", faders);
        root->setProperty(id, juce::var(entry));
    }
    const auto file = appFolder_.getChildFile("firmware-panel.json");
    juce::TemporaryFile temporary(file);
    if (file.getParentDirectory().createDirectory().wasOk() &&
        temporary.getFile().replaceWithText(juce::JSON::toString(juce::var(root))))
        temporary.overwriteTargetFileWithTemporary();
    panelValuesDirty_ = false;
    panelLastSaveAt_ = juce::Time::getMillisecondCounter();
}

void AppController::captureFirmwarePanel(bool force) {
    const auto now = juce::Time::getMillisecondCounter();
    // A pista nova só entra no áudio depois do fade da troca: reaplicar antes disso vai para a pista antiga.
    if (pendingRestore_.isNotEmpty() && !mixer_.swapInProgress(0) && activeFirmwareId() == pendingRestore_) {
        const auto id = pendingRestore_;
        pendingRestore_.clear();
        FirmwarePanelState initial;
        if (copyFirmwarePanelState(1, initial)) {
            activationDefaults_.knobs = initial.knobs;
            activationDefaults_.faders = initial.faders;
        }
        const auto found = firmwarePanelValues_.find(id);
        if (found != firmwarePanelValues_.end()) {
            // Atelier e o tocador SF2 já guardam os knobs (por timbre) na própria flash; os faders, ninguém
            // guarda.
            if (id != "atelier" && id != "sf2player")
                for (int i = 0; i < 8; ++i)
                    if (found->second.knobs[static_cast<size_t>(i)] >= 0.0f)
                        playFirmwareControl(ControlKind::Knob, i,
                                            found->second.knobs[static_cast<size_t>(i)]);
            for (int i = 0; i < 4; ++i)
                if (found->second.faders[static_cast<size_t>(i)] >= 0.0f)
                    playFirmwareControl(ControlKind::Fader, i, found->second.faders[static_cast<size_t>(i)]);
        }
        // Até os valores chegarem à placa, o que se lê dela ainda é o padrão: não gravar por cima do
        // guardado.
        panelCaptureMark_ = static_cast<uint64_t>(panelWrite_.load(std::memory_order_acquire));
        panelCaptureFor_ = id;
    }
    const auto id = activeFirmwareId();
    if (pendingRestore_.isEmpty() && id.isNotEmpty() && id == panelCaptureFor_ &&
        static_cast<uint64_t>(panelRead_.load(std::memory_order_acquire)) >= panelCaptureMark_) {
        FirmwarePanelState state;
        if (copyFirmwarePanelState(1, state)) {
            PanelValues values;
            const auto changed = [](float now, float initial) { return std::abs(now - initial) > 1.0e-3f; };
            for (size_t i = 0; i < 8; ++i)
                values.knobs[i] =
                    changed(state.knobs[i], activationDefaults_.knobs[i]) ? state.knobs[i] : -1.0f;
            for (size_t i = 0; i < 4; ++i)
                values.faders[i] =
                    changed(state.faders[i], activationDefaults_.faders[i]) ? state.faders[i] : -1.0f;
            auto &stored = firmwarePanelValues_[id];
            if (stored.knobs != values.knobs || stored.faders != values.faders) {
                stored = values;
                panelValuesDirty_ = true;
            }
        }
    }
    if (panelValuesDirty_ && (force || now - panelLastSaveAt_ >= 1500))
        saveFirmwarePanelValues();
}

void AppController::restoreFirmwarePanel(const juce::String &firmwareId) {
    panelCaptureFor_.clear();
    pendingRestore_ = firmwareId;
}

void AppController::activateFirmwareMappings(const juce::String &firmwareId) {
    restoreFirmwarePanel(firmwareId);
    loadFirmwareMappings(firmwareId);
}

void AppController::loadFirmwareMappings(const juce::String &firmwareId) {
    cancelPanelLearn();
    panelLearnRead_.store(panelLearnWrite_.load(std::memory_order_acquire), std::memory_order_release);
    for (uint16_t device = 0; device < panelMappings_.size(); ++device) {
        const auto key = panelMapKeys_[device];
        if (key.isEmpty())
            continue;
        const auto destination = panelMappingFile(firmwareId, key);
        auto legacy = appFolder_.getChildFile("midi-mappings").getChildFile(safeDeviceKey(key) + ".json");
        if (!destination.existsAsFile() && legacy.existsAsFile()) {
            ControlMappings old;
            if (ControlMappings::load(legacy, key, old).wasOk() && old.save(destination, key).wasOk())
                legacy.moveFileTo(legacy.getSiblingFile(legacy.getFileNameWithoutExtension() + ".migrado"));
        }
        ControlMappings mappings;
        ControlMappings::load(destination, key, mappings);
        publishPanelMappings(device, std::move(mappings));
    }
}

void AppController::publishPanelMappings(uint16_t device, ControlMappings mappings) {
    if (device >= panelMappings_.size())
        return;
    auto next = std::make_unique<ControlMappings>(std::move(mappings));
    auto *published = next.get();
    if (panelMappings_[device])
        retiredPanelMappings_.push_back(std::move(panelMappings_[device]));
    panelMappings_[device] = std::move(next);
    panelHasPrevious_[device].fill(false);
    panelMappingPointers_[device].store(published, std::memory_order_release);
}

bool AppController::beginPanelLearn(const juce::String &targetId, ControlKind kind, int index) {
    if (targetId.trim().isEmpty() || index < 0 || index > 65535 ||
        panelLearnStatus_ == PanelLearnStatus::Waiting)
        return false;
    bool hasDevice = false;
    for (size_t i = 0; i < connected_.size(); ++i)
        hasDevice |= connected_[i];
    if (!hasDevice)
        hasDevice = panelMapKeys_[0].isNotEmpty();
    if (!hasDevice)
        return false;
    panelLearnTarget_ = targetId;
    panelLearnKind_ = kind;
    panelLearnIndex_ = static_cast<uint16_t>(index);
    panelLearnMessage_ = juce::String::fromUTF8("Mexa um controle no seu teclado… (Esc cancela)");
    panelLearnStatus_ = PanelLearnStatus::Waiting;
    panelLearnDeadlineMs_ = juce::Time::getMillisecondCounter() + 10000;
    panelLearnArmed_.store(true, std::memory_order_release);
    return true;
}

void AppController::cancelPanelLearn() noexcept {
    panelLearnArmed_.store(false, std::memory_order_release);
    panelLearnStatus_ = PanelLearnStatus::Idle;
    panelLearnTarget_.clear();
    panelLearnMessage_.clear();
}

bool AppController::hasPanelMapping(const juce::String &targetId) const {
    for (const auto &mapping : panelMappings_)
        if (mapping && mapping->contains(targetId))
            return true;
    return false;
}

bool AppController::forgetPanelMapping(const juce::String &targetId) {
    bool removed = false;
    for (uint16_t device = 0; device < panelMappings_.size(); ++device) {
        if (!panelMappings_[device] || !panelMappings_[device]->contains(targetId))
            continue;
        auto next = *panelMappings_[device];
        if (!next.forget(targetId))
            continue;
        const auto key = panelMapKeys_[device];
        if (next.save(panelMappingFile(activeFirmwareId(), key), key).failed())
            return false;
        publishPanelMappings(device, std::move(next));
        removed = true;
    }
    return removed;
}

bool AppController::forgetPanelMapping(uint16_t device, const juce::String &targetId) {
    if (device >= panelMappings_.size() || !panelMappings_[device])
        return false;
    auto next = *panelMappings_[device];
    if (!next.forget(targetId))
        return false;
    const auto key = panelMapKeys_[device];
    if (next.save(panelMappingFile(activeFirmwareId(), key), key).failed())
        return false;
    publishPanelMappings(device, std::move(next));
    return true;
}

int AppController::resetFirmwareMappings(const juce::String &firmwareId) {
    if (firmwareId.trim().isEmpty())
        return 0;
    int removed = 0;
    auto folder = appFolder_.getChildFile("midi-mappings");
    for (const auto &file : folder.findChildFiles(juce::File::findFiles, false, "*.json")) {
        const auto prefix = safeDeviceKey(firmwareId) + "--";
        if (!file.getFileName().startsWith(prefix))
            continue;
        juce::var root;
        if (juce::JSON::parse(file.loadFileAsString(), root).wasOk() && root.isObject() &&
            root["mappings"].isArray())
            removed += root["mappings"].size();
        file.deleteFile();
    }
    if (firmwareId == activeFirmwareId())
        activateFirmwareMappings(firmwareId);
    return removed;
}

int AppController::firmwareMappingsCount(const juce::String &firmwareId) const {
    if (firmwareId.trim().isEmpty())
        return 0;
    int count = 0;
    const auto prefix = safeDeviceKey(firmwareId) + "--";
    for (const auto &file :
         appFolder_.getChildFile("midi-mappings").findChildFiles(juce::File::findFiles, false, "*.json")) {
        if (!file.getFileName().startsWith(prefix))
            continue;
        juce::var root;
        if (juce::JSON::parse(file.loadFileAsString(), root).wasOk() && root.isObject() &&
            root["mappings"].isArray())
            count += root["mappings"].size();
    }
    return count;
}

std::vector<ControlMappings::Entry> AppController::panelMappingsForDevice(uint16_t device) const {
    if (device >= panelMappings_.size() || !panelMappings_[device])
        return {};
    return panelMappings_[device]->entries();
}

void AppController::handlePanelControl(const ControlEvent &event) noexcept {
    if (event.kind == ControlKind::Pad && live_->takePad(event.index, event.value))
        return;
    applyToPanel(event);
}

void AppController::applyToPanel(const ControlEvent &event) noexcept {
    if (event.kind == ControlKind::Pedal)
        pedalNow_ = event.value;
    if (auto *firmware = dynamic_cast<FirmwareTrack *>(mixer_.track(0))) {
        firmware->applyToBoard(event);
        noteUiOctave(event);
    }
    if (event.value <= 0.0f && (event.kind == ControlKind::Key || event.kind == ControlKind::Pad ||
                                event.kind == ControlKind::Button || event.kind == ControlKind::Pedal))
        if (auto *old = dynamic_cast<FirmwareTrack *>(mixer_.outgoing(0)))
            old->applyToBoard(event);
}

void AppController::releaseOnOutgoing(int slot, const ControlEvent &event) noexcept {
    if (event.value > 0.0f || (event.kind != ControlKind::Key && event.kind != ControlKind::Pad &&
                               event.kind != ControlKind::Button && event.kind != ControlKind::Pedal))
        return;
    auto *old = mixer_.outgoing(slot - 1);
    if (old == nullptr)
        return;
    auto released = event;
    if (event.kind == ControlKind::Key && event.device < genericDevices_.size() &&
        genericDevices_[event.device].load(std::memory_order_acquire)) {
        auto &key = heldOutgoingKey_[event.device][static_cast<size_t>(event.note & 127)];
        if (key < 0)
            return;
        released.index = static_cast<uint16_t>(key);
        key = -1;
    }
    old->handle(released);
}

// [audio-thread] A pista da vez mudou: as teclas que seguem apertadas são da que está saindo.
void AppController::resetGenericKeys() noexcept {
    heldOutgoingKey_ = heldPanelKey_;
    for (size_t i = 0; i < pendingKeyCount_; ++i)
        releaseOnOutgoing(octSlot_, pendingKeys_[i]);
    for (auto &row : heldPanelKey_)
        row.fill(-1);
    fwOctave_ = 0;
    octSteps_ = octPhase_ = 0;
    pendingKeyCount_ = 0;
}

// [audio-thread] Pedal já pisado quando a pista 1 muda: a nova começa com ele pisado.
void AppController::followPedal() noexcept {
    auto *track = mixer_.track(0);
    if (track == pedalTrack_)
        return;
    pedalTrack_ = track;
    if (pedalNow_ >= 0.5f)
        if (auto *firmware = dynamic_cast<FirmwareTrack *>(track))
            firmware->board().setPedal(pedalNow_);
}

void AppController::handleControl(const ControlEvent &event) noexcept {
    if (event.kind == ControlKind::Pad && live_->takePad(event.index, event.value))
        return;
    parameterTargets_.handle(event, *this);
    RoutedEvent routed[Router::kMaxOutputs]{};
    const int count = router_.route(event, routed, Router::kMaxOutputs);
    for (int i = 0; i < count; ++i) {
        auto *track = mixer_.track(routed[i].track - 1);
        auto routedEvent = routed[i].event;
        if (routed[i].track == 1 && routedEvent.kind == ControlKind::Pedal)
            pedalNow_ = routedEvent.value;
        if (track == nullptr) {
            releaseOnOutgoing(routed[i].track, routedEvent);
            continue;
        }
        // The generic profile can route the full MIDI range: follow the real note across octaves.
        if (track->type() == TrackType::Firmware && routedEvent.kind == ControlKind::Key &&
            routedEvent.device < genericDevices_.size() &&
            genericDevices_[routedEvent.device].load(std::memory_order_acquire)) {
            handleGenericKey(track, routed[i].track, routedEvent);
        } else {
            track->handle(routedEvent);
        }
        releaseOnOutgoing(routed[i].track, routedEvent);
    }
}

void AppController::tickUi() {
    live_->advance();
    captureFirmwarePanel(false);
    auto learnRead = panelLearnRead_.load(std::memory_order_relaxed);
    const auto learnWrite = panelLearnWrite_.load(std::memory_order_acquire);
    while (learnRead != learnWrite) {
        const auto raw = panelLearnEvents_[learnRead % panelLearnEvents_.size()].raw;
        ++learnRead;
        if (raw.device >= panelMappings_.size() || !panelMappings_[raw.device])
            continue;
        auto mappings = *panelMappings_[raw.device];
        if (!mappings.learn(panelLearnTarget_, panelLearnKind_, panelLearnIndex_, raw)) {
            panelLearnStatus_ = PanelLearnStatus::Error;
            panelLearnMessage_ = juce::String::fromUTF8("Não foi possível mapear essa mensagem MIDI");
            continue;
        }
        const auto key = panelMapKeys_[raw.device];
        if (mappings.save(panelMappingFile(activeFirmwareId(), key), key).failed()) {
            panelLearnStatus_ = PanelLearnStatus::Error;
            panelLearnMessage_ = juce::String::fromUTF8("Não foi possível salvar o mapeamento");
            continue;
        }
        publishPanelMappings(raw.device, std::move(mappings));
        panelLearnStatus_ = PanelLearnStatus::Learned;
        panelLearnMessage_ = juce::String::fromUTF8("Controle mapeado");
    }
    panelLearnRead_.store(learnRead, std::memory_order_release);
    if (panelLearnStatus_ == PanelLearnStatus::Waiting &&
        static_cast<int32_t>(juce::Time::getMillisecondCounter() - panelLearnDeadlineMs_) >= 0) {
        panelLearnArmed_.store(false, std::memory_order_release);
        panelLearnStatus_ = PanelLearnStatus::Error;
        panelLearnMessage_ = "Tempo esgotado para aprender MIDI";
    }
    if (songPreparation_.valid() &&
        songPreparation_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        const int index = preparedSongIndex_;
        auto result = songPreparation_.get();
        preparedSongIndex_ = -1;
        juce::String error = result.second;
        if (!commitPreparedSong(index, std::move(result.first), error)) {
            lastError_ = error;
            pendingSongUpdate_.reset();
        } else {
            if (pendingSongUpdate_ && index >= 0 && index < static_cast<int>(setlist_.songs.size()))
                setlist_.songs[static_cast<size_t>(index)] = std::move(*pendingSongUpdate_);
            pendingSongUpdate_.reset();
            lastError_.clear();
        }
    }
    auto read = learnRead_.load(std::memory_order_relaxed);
    const auto write = learnWrite_.load(std::memory_order_acquire);
    while (read != write) {
        learn_.feed(learnEvents_[read % learnEvents_.size()]);
        ++read;
    }
    learnRead_.store(read, std::memory_order_release);
    for (int i = 0; i < 8; ++i)
        if (auto *track = mixer_.track(i)) {
            if (auto *firmware = dynamic_cast<FirmwareTrack *>(track))
                firmware->tickUi();
        }
    const int nextCount = pendingNextSong_.exchange(0, std::memory_order_acq_rel);
    juce::String ignored;
    if (nextCount > 0 && !songPreparation_.valid())
        nextSong(ignored);
}

void AppController::timerCallback() {
    tickUi();
    if (++maintenanceTicks_ >= 30) {
        collectRetired();
        maintenanceTicks_ = 0;
    }
}

void AppController::collectRetired() {
    if (mapperReaders_.load(std::memory_order_acquire) == 0) {
        retiredMappers_.clear();
        retiredPanelMappings_.clear();
    }
    if (sceneLoader_)
        sceneLoader_->collectRetired();
    parameterTargets_.collectRetired();
}

AppController::State AppController::state() const {
    State out;
    out.devices = midi_.devices();
    out.cpu = audio_.cpuLoad();
    out.loadingSong = songPreparation_.valid();
    out.firmwareIds = FirmwareRegistry::instance().ids();
    for (const auto &device : out.devices)
        if (device.index < deviceProfiles_.size() && device.connected) {
            const auto &profile = deviceProfiles_[device.index];
            out.recognizedDevices.push_back({device.index, profile.id, profile.name});
        }
    if (sceneLoader_) {
        const auto scene = sceneLoader_->state();
        out.song = scene.name;
        out.key = scene.key;
        out.minor = scene.minor;
        out.bpm = scene.bpm;
        for (int i = 0; i < 8; ++i) {
            auto &entry = out.tracks[static_cast<size_t>(i)];
            entry.slot = i + 1;
            if (auto *track = sceneLoader_->track(i + 1)) {
                entry.type = track->type();
                entry.name = typeName(entry.type);
                entry.peak = mixer_.peakLevel(i);
                entry.volume = mixer_.volume(i);
                entry.muted = mixer_.muted(i);
                entry.solo = mixer_.solo(i);
                if (auto *fw = dynamic_cast<FirmwareTrack *>(track)) {
                    entry.firmwareActive = true;
                    const auto info = fw->info();
                    entry.name = info.name;
                    entry.origin = info.id;
                }
                const auto &songTracks = setlist_.songs[static_cast<size_t>(songIndex_)].tracks;
                const auto spec = std::find_if(songTracks.begin(), songTracks.end(),
                                               [i](const auto &t) { return t.slot == i + 1; });
                if (spec != songTracks.end()) {
                    if (spec->type == "firmware")
                        entry.origin = spec->firmware;
                }
            }
        }
    }
    return out;
}

bool AppController::copyFirmwareDisplay(int slot, Framebuffer &display, LedState &leds) const {
    auto *track = sceneLoader_ ? sceneLoader_->track(slot) : nullptr;
    auto *fw = dynamic_cast<FirmwareTrack *>(track);
    if (!fw)
        return false;
    display = fw->board().display();
    leds = fw->board().leds();
    return true;
}

bool AppController::copyFirmwarePanelState(int slot, FirmwarePanelState &out) const {
    if (slot < 1 || slot > Mixer::kTrackCount)
        return false;
    auto *firmware = dynamic_cast<FirmwareTrack *>(mixer_.track(slot - 1));
    if (firmware == nullptr)
        return false;
    const auto &board = firmware->board();
    out.keys = board.keysHeld();
    out.pads = board.padsHeld();
    out.buttons = board.buttonsHeld();
    for (int i = 0; i < 16; ++i)
        out.padPressure[(size_t)i] = board.padPressure(i);
    for (int i = 0; i < 8; ++i)
        out.knobs[(size_t)i] = board.knob(i);
    for (int i = 0; i < 4; ++i)
        out.faders[(size_t)i] = board.fader(i);
    out.master = static_cast<float>(board.masterRaw()) / 4096.0f;
    return true;
}
int AppController::octaveForNote(int note, int current) noexcept {
    const auto fits = [note](int octave) { return note >= 48 + 12 * octave && note <= 84 + 12 * octave; };
    if (fits(current))
        return current;
    int best = current;
    for (int distance = 1; distance <= 4; ++distance)
        for (const int candidate : {current - distance, current + distance})
            if (candidate >= -2 && candidate <= 2 && fits(candidate))
                return candidate;
    return best; // fora de C1..C8: dobra por oitava em deliverGenericKey
}

void AppController::deliverGenericKey(Track *track, ControlEvent event) noexcept {
    const int device = event.device & 15, note = event.note & 127;
    if (event.value <= 0.0f) {
        const int key = heldPanelKey_[static_cast<size_t>(device)][static_cast<size_t>(note)];
        if (key < 0)
            return; // nunca soou
        heldPanelKey_[static_cast<size_t>(device)][static_cast<size_t>(note)] = -1;
        event.index = static_cast<uint16_t>(key);
        track->handle(event);
        return;
    }
    int key = note - (48 + 12 * fwOctave_);
    while (key < 0)
        key += 12;
    while (key > 36)
        key -= 12;
    heldPanelKey_[static_cast<size_t>(device)][static_cast<size_t>(note)] = static_cast<int8_t>(key);
    event.index = static_cast<uint16_t>(key);
    track->handle(event);
}

void AppController::handleGenericKey(Track *track, int slot, const ControlEvent &event) noexcept {
    if (octTrack_ != nullptr && octTrack_ != track) // firmware trocado: a oitava volta ao início
        resetGenericKeys();
    octTrack_ = track;
    octSlot_ = slot;
    if (octSteps_ != 0 || octPhase_ != 0 || pendingKeyCount_ > 0) {
        if (pendingKeyCount_ < kPendingKeys)
            pendingKeys_[pendingKeyCount_++] = event; // atrás da troca de oitava, em ordem
        return;
    }
    if (event.value > 0.0f) {
        const int target = octaveForNote(event.note & 127, fwOctave_);
        if (target != fwOctave_) {
            octSteps_ = target - fwOctave_;
            pendingKeys_[pendingKeyCount_++] = event;
            return;
        }
    }
    deliverGenericKey(track, event);
}

void AppController::pumpGenericOctave() noexcept {
    if (octTrack_ == nullptr)
        return;
    auto *track = mixer_.track(octSlot_ - 1);
    if (track != octTrack_) { // a pista foi substituída
        resetGenericKeys();
        octTrack_ = nullptr;
        return;
    }
    auto &board = static_cast<FirmwareTrack *>(track)->board();
    if (octPhase_ == 1) { // solta o botão; a oitava do firmware já mudou no bloco anterior
        const int step = octSteps_ > 0 ? 1 : -1;
        board.setButton(step > 0 ? ButtonId::OctUp : ButtonId::OctDown, false);
        fwOctave_ += step;
        octSteps_ -= step;
        octPhase_ = 0;
        return;
    }
    if (octSteps_ != 0) {
        board.setButton(octSteps_ > 0 ? ButtonId::OctUp : ButtonId::OctDown, true);
        octPhase_ = 1;
        return;
    }
    for (size_t i = 0; i < pendingKeyCount_; ++i)
        deliverGenericKey(track, pendingKeys_[i]);
    pendingKeyCount_ = 0;
}

void AppController::noteUiOctave(const ControlEvent &event) noexcept {
    if (event.kind != ControlKind::Button || event.value <= 0.0f)
        return;
    if (event.index == static_cast<uint16_t>(ButtonId::OctDown))
        fwOctave_ = std::max(-2, fwOctave_ - 1);
    else if (event.index == static_cast<uint16_t>(ButtonId::OctUp))
        fwOctave_ = std::min(2, fwOctave_ + 1);
}

int AppController::genericFirmwarePanelKey(int midiNote) noexcept {
    int key = midiNote - 48;
    while (key < 0)
        key += 12;
    while (key > 36)
        key -= 12;
    return key;
}

void AppController::rebuildParameterTargets() {
    auto generic = genericProfile();
    std::map<juce::String, const Profile *> profileMap;
    for (const auto &profile : profiles_)
        profileMap[profile.id] = &profile;
    profileMap[generic.id] = &generic;
    parameterTargets_.build(activeRouting_.controls, profileMap, profileDevices_);
}

bool AppController::profileForDevice(uint16_t device, Profile &profile) const {
    if (device >= deviceProfiles_.size() || deviceProfiles_[device].id.isEmpty())
        return false;
    profile = deviceProfiles_[device];
    return true;
}
AutoFitResult AppController::autoFitForDevice(uint16_t device) const {
    Profile profile;
    if (!profileForDevice(device, profile))
        return {};
    for (int slot = 1; slot <= 8; ++slot)
        if (auto *firmware = dynamic_cast<FirmwareTrack *>(sceneLoader_->track(slot))) {
            AutoFitResult mapping;
            if (Overrides::applyFor(appFolder_, firmware->info().id, profile, VirtualPanel{}, mapping)
                    .wasOk())
                return mapping;
            break;
        }
    return AutoFit::run(profile, VirtualPanel{});
}

bool AppController::setFirmware(int slot, const juce::String &id, juce::String &error) {
    if (slot < 1 || slot > 8 || songIndex_ < 0) {
        error = juce::String::fromUTF8("pista ou música inválida");
        return false;
    }
    auto song = setlist_.songs[static_cast<size_t>(songIndex_)];
    SongTrack replacement;
    replacement.slot = slot;
    replacement.type = "firmware";
    replacement.firmware = id;
    auto found = std::find_if(song.tracks.begin(), song.tracks.end(),
                              [slot](const auto &t) { return t.slot == slot; });
    if (found == song.tracks.end())
        song.tracks.push_back(replacement);
    else
        *found = replacement;
    if (slot == 1 && live_->ownsTrack()) {
        if (!FirmwareRegistry::instance().ids().contains(id)) {
            error = "firmware desconhecido: " + id;
            return false;
        }
        live_->leaveTo(id);
        setlist_.songs[static_cast<size_t>(songIndex_)] = std::move(song);
        return true;
    }
    captureFirmwarePanel(true); // guarda os knobs/faders do firmware que vai sair
    auto prepared = sceneLoader_->prepare(song, error);
    if (!prepared)
        return false;
    prepared->fadeSeconds = 0.02f;
    const auto previousFirmware = activeFirmwareId();
    const bool committed = sceneLoader_->commit(std::move(prepared), error);
    if (committed) {
        const auto active = activeFirmwareId();
        if (active != previousFirmware)
            activateFirmwareMappings(active);
        setlist_.songs[static_cast<size_t>(songIndex_)] = std::move(song);
    }
    return committed;
}

void AppController::setTrackVolume(int slot, float value) { mixer_.setVolume(slot - 1, value); }
float AppController::getTrackVolume(int slot) const { return mixer_.volume(slot - 1); }
void AppController::setTrackPan(int slot, float value) { mixer_.setPan(slot - 1, value); }
void AppController::setTrackMuted(int slot, bool muted) { mixer_.setMuted(slot - 1, muted); }
bool AppController::getTrackMuted(int slot) const { return mixer_.muted(slot - 1); }
void AppController::setTrackReverbSend(int slot, float value) { mixer_.setReverbSend(slot - 1, value); }
void AppController::setTrackSolo(int slot, bool solo) { mixer_.setSolo(slot - 1, solo); }
bool AppController::getTrackSolo(int slot) const { return mixer_.solo(slot - 1); }
void AppController::requestNextSong() { pendingNextSong_.fetch_add(1, std::memory_order_relaxed); }
void AppController::playVirtualNote(int note, float velocity, uint8_t channel, uint16_t device) {
    const auto write = virtualMidiWrite_.load(std::memory_order_relaxed);
    const auto read = virtualMidiRead_.load(std::memory_order_acquire);
    if (write - read >= virtualMidi_.size())
        return;
    RawMidi raw;
    raw.device = device;
    const auto noteNumber = static_cast<uint8_t>(juce::jlimit(0, 127, note));
    const auto midiChannel = static_cast<uint8_t>(juce::jlimit(1, 16, static_cast<int>(channel)) - 1);
    raw.bytes = {static_cast<uint8_t>((velocity > 0 ? 0x90 : 0x80) | midiChannel), noteNumber,
                 static_cast<uint8_t>(std::lround(juce::jlimit(0.0f, 1.0f, velocity) * 127.0f))};
    raw.size = 3;
    virtualMidi_[write % virtualMidi_.size()] = raw;
    virtualMidiWrite_.store(write + 1, std::memory_order_release);
}

bool AppController::previewSoundFont(const juce::File &file, int bank, int program, int note, int velocity) {
    if (!audio_.isActive() || !file.existsAsFile() || bank < 0 || program < 0 || note < 0 || note > 127)
        return false;
    sf2PreviewJobs_.addJob(new Sf2PreviewJob(*this, file, bank, program, note, std::clamp(velocity, 1, 127)),
                           true);
    return true;
}

void AppController::publishSf2Preview(std::unique_ptr<sf2::Synth> synth) {
    if (!synth)
        return;
    sf2PreviewOwners_.push_back(std::move(synth));
    auto *published = sf2PreviewOwners_.back().get();
    sf2PreviewFrames_.store(static_cast<int64_t>(audioSampleRate() > 0 ? audioSampleRate() : 44100.0) / 2,
                            std::memory_order_relaxed);
    sf2Preview_.store(published, std::memory_order_release);
    while (sf2PreviewReading_.load(std::memory_order_acquire))
        juce::Thread::sleep(1);
    for (auto it = sf2PreviewOwners_.begin(); it != sf2PreviewOwners_.end();) {
        if (it->get() != published)
            it = sf2PreviewOwners_.erase(it);
        else
            ++it;
    }
}

bool AppController::loadSoundFont(const juce::File &file) {
    if (!file.existsAsFile() || !sf2Engine_)
        return false;
    if (live_ != nullptr)
        live_->soundFontChosen();
    sf2PreviewJobs_.addJob(
        new Sf2LoadJob(*sf2Engine_, file, audioSampleRate() > 0.0 ? audioSampleRate() : 44100.0), true);
    return true;
}

bool AppController::loadSoundFont(const juce::File &file, int bank, int program) {
    if (!file.existsAsFile() || !sf2Engine_ || bank < 0 || program < 0)
        return false;
    live_->soundFontChosen();
    sf2PreviewJobs_.addJob(new Sf2LoadJob(*sf2Engine_, file,
                                          audioSampleRate() > 0.0 ? audioSampleRate() : 44100.0, bank,
                                          program),
                           true);
    return true;
}

void AppController::clearSoundFont() {
    live_->soundFontChosen();
    if (sf2Engine_)
        sf2Engine_->clear();
}

void AppController::playSoundFont() {
    juce::String error;
    setFirmware(1, "sf2player", error);
}

void AppController::playFirmwareControl(ControlKind kind, int index, float value, bool relative,
                                        uint8_t note) {
    const auto write = panelWrite_.load(std::memory_order_relaxed);
    const auto read = panelRead_.load(std::memory_order_acquire);
    if (write - read >= panelEvents_.size())
        return;
    ControlEvent event{};
    event.kind = kind;
    event.index = static_cast<uint16_t>(juce::jmax(0, index));
    event.note = note;
    event.channel = 1;
    event.value = value;
    event.relative = relative;
    panelEvents_[write % panelEvents_.size()] = event;
    panelWrite_.store(write + 1, std::memory_order_release);
}
bool AppController::setlistSong(int index, Song song, juce::String &error) {
    if (index < 0 || index >= static_cast<int>(setlist_.songs.size())) {
        error = juce::String::fromUTF8("índice inválido");
        return false;
    }
    auto copy = setlist_;
    copy.songs[static_cast<size_t>(index)] = std::move(song);
    Setlist validated;
    if (auto r = SetlistLoader::parse(SetlistLoader::serialize(copy), validated); r.failed()) {
        error = r.getErrorMessage();
        return false;
    }
    const auto old = setlist_;
    setlist_ = std::move(validated);
    if (index == songIndex_ && !loadSong(index, error)) {
        setlist_ = old;
        return false;
    }
    return true;
}
bool AppController::removeSetlistSong(int index, juce::String &error) {
    if (index < 0 || index >= static_cast<int>(setlist_.songs.size()) || setlist_.songs.size() <= 1) {
        error = juce::String::fromUTF8("índice inválido ou última música");
        return false;
    }
    auto old = setlist_;
    auto copy = setlist_;
    copy.songs.erase(copy.songs.begin() + index);
    const int next =
        index < songIndex_ ? songIndex_ - 1 : std::min(songIndex_, static_cast<int>(copy.songs.size()) - 1);
    setlist_ = std::move(copy);
    if (loadSong(next, error))
        return true;
    setlist_ = std::move(old);
    return false;
}
bool AppController::appendSetlistSong(Song song, juce::String &error) {
    auto candidate = setlist_;
    candidate.songs.push_back(std::move(song));
    Setlist validated;
    if (auto r = SetlistLoader::parse(SetlistLoader::serialize(candidate), validated); r.failed()) {
        error = r.getErrorMessage();
        return false;
    }
    setlist_ = std::move(validated);
    return true;
}
bool AppController::reorderSetlistSong(int from, int to) {
    if (from < 0 || to < 0 || from >= static_cast<int>(setlist_.songs.size()) ||
        to >= static_cast<int>(setlist_.songs.size()))
        return false;
    std::swap(setlist_.songs[static_cast<size_t>(from)], setlist_.songs[static_cast<size_t>(to)]);
    if (songIndex_ == from)
        songIndex_ = to;
    else if (songIndex_ == to)
        songIndex_ = from;
    return true;
}
void AppController::setSetlistName(juce::String name) {
    if (name.trim().isNotEmpty())
        setlist_.name = std::move(name);
}
bool AppController::addRoutingZone(RoutingZone zone) {
    const auto previous = activeRouting_;
    activeRouting_.zones.push_back(std::move(zone));
    if (persistActiveRouting().failed()) {
        activeRouting_ = previous;
        router_.publishAll(activeRouting_.zones, routedDevices_);
        rebuildParameterTargets();
        return false;
    }
    return true;
}
bool AppController::removeRoutingZone(int index) {
    if (index < 0 || index >= static_cast<int>(activeRouting_.zones.size()))
        return false;
    const auto previous = activeRouting_;
    activeRouting_.zones.erase(activeRouting_.zones.begin() + index);
    if (persistActiveRouting().failed()) {
        activeRouting_ = previous;
        router_.publishAll(activeRouting_.zones, routedDevices_);
        rebuildParameterTargets();
        return false;
    }
    return true;
}
bool AppController::setRoutingZone(int index, RoutingZone zone) {
    if (index < 0 || index >= static_cast<int>(activeRouting_.zones.size()))
        return false;
    const auto previous = activeRouting_;
    activeRouting_.zones[static_cast<size_t>(index)] = std::move(zone);
    if (persistActiveRouting().failed()) {
        activeRouting_ = previous;
        router_.publishAll(activeRouting_.zones, routedDevices_);
        rebuildParameterTargets();
        return false;
    }
    return true;
}
juce::Result AppController::persistActiveRouting() {
    juce::String filename = "default.json";
    if (songIndex_ >= 0 && songIndex_ < static_cast<int>(setlist_.songs.size()) &&
        setlist_.songs[static_cast<size_t>(songIndex_)].routing.isNotEmpty())
        filename = setlist_.songs[static_cast<size_t>(songIndex_)].routing;
    return saveRouting(appFolder_.getChildFile("routing").getChildFile(filename), activeRouting_);
}
juce::Result AppController::saveRouting(const juce::File &file, const RoutingConfig &config) {
    auto target = appFolder_.getChildFile("routing").getChildFile(file.getFileName());
    target.getParentDirectory().createDirectory();
    auto result = RoutingLoader::saveFile(target, config);
    if (result.wasOk()) {
        activeRouting_ = config;
        if (songIndex_ >= 0) {
            setlist_.songs[static_cast<size_t>(songIndex_)].routing = target.getFileName();
            SetlistLoader::saveFile(appFolder_.getChildFile("setlists/last.json"), setlist_);
        }
        router_.publishAll(config.zones, routedDevices_);
        rebuildParameterTargets();
    }
    return result;
}
juce::Result AppController::saveSetlist(const juce::File &file, const Setlist &setlist) {
    auto folder = appFolder_.getChildFile("setlists");
    folder.createDirectory();
    auto result = SetlistLoader::saveFile(folder.getChildFile(file.getFileName()), setlist);
    if (result.wasOk()) {
        setlist_ = setlist;
        SetlistLoader::saveFile(folder.getChildFile("last.json"), setlist_);
    }
    return result;
}
bool AppController::replaceSetlist(Setlist setlist, juce::String &error) {
    Setlist validated;
    if (auto result = SetlistLoader::parse(SetlistLoader::serialize(setlist), validated); result.failed()) {
        error = result.getErrorMessage();
        return false;
    }
    auto old = setlist_;
    setlist_ = std::move(validated);
    if (loadSong(0, error))
        return true;
    setlist_ = std::move(old);
    return false;
}
LearnSession &AppController::beginLearnProfile(juce::String id, juce::String name, juce::String portName) {
    learn_ = LearnSession(std::move(id), std::move(name), std::move(portName));
    learnRead_.store(learnWrite_.load(std::memory_order_acquire), std::memory_order_release);
    learningActive_.store(true, std::memory_order_release);
    return learn_;
}
juce::Result AppController::saveLearnedProfile() {
    Profile profile;
    if (auto result = learn_.buildProfile(profile); result.failed())
        return result;
    const auto folder = appFolder_.getChildFile("profiles");
    if (auto result = folder.createDirectory(); result.failed())
        return juce::Result::fail(juce::String::fromUTF8("não foi possível criar a pasta de perfis"));
    return saveLearnedProfile(folder.getChildFile(profile.id + ".json"));
}
juce::Result AppController::saveLearnedProfile(const juce::File &file) {
    learningActive_.store(false, std::memory_order_release);
    auto result = learn_.saveProfile(file);
    if (result.failed())
        return result;
    Profile learned;
    if (auto loaded = ProfileLoader::loadFile(file, learned); loaded.failed())
        return loaded;
    const auto existing =
        std::find_if(profiles_.begin(), profiles_.end(), [&](const auto &p) { return p.id == learned.id; });
    if (existing == profiles_.end())
        profiles_.push_back(std::move(learned));
    else
        *existing = std::move(learned);
    refreshDevices();
    return juce::Result::ok();
}
juce::Result AppController::saveOverrides(const juce::String &firmware, const juce::String &profile,
                                          const std::vector<RouteOverride> &overrides) {
    const auto file = Overrides::fileFor(appFolder_, firmware, profile);
    if (!file.getParentDirectory().createDirectory())
        return juce::Result::fail(juce::String::fromUTF8("não foi possível criar overrides"));
    auto result = Overrides::save(file, firmware, profile, overrides);
    if (result.wasOk() && profile == "generic-keyboard" && songIndex_ >= 0) {
        auto &tracks = setlist_.songs[static_cast<size_t>(songIndex_)].tracks;
        for (const auto &track : tracks)
            if (track.type == "firmware" && track.firmware == firmware) {
                juce::String ignored;
                setFirmware(track.slot, firmware, ignored);
                break;
            }
    }
    return result;
}
} // namespace cartucho
