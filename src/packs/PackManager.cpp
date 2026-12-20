#include "PackManager.h"
#include "../firmware/FirmwareRegistry.h"
#include <juce_cryptography/juce_cryptography.h>
#include <sys/stat.h>

namespace cartucho::packs {
namespace {
juce::Result fail(const juce::String &message) { return juce::Result::fail(message); }

void restrictToOwner(const juce::File &directory) { chmod(directory.getFullPathName().toRawUTF8(), 0700); }

bool writeFile(const juce::File &file, const juce::MemoryBlock &data) {
    return file.getParentDirectory().createDirectory().wasOk() &&
           file.replaceWithData(data.getData(), data.getSize());
}
} // namespace

PackManager::PackManager(juce::File root, VerifyOptions options)
    : root_(std::move(root)), options_(std::move(options)), slots_(std::make_shared<Slots>()) {}

juce::File PackManager::versionDirectory(const juce::String &id) const {
    juce::File best;
    if (!isValidId(id))
        return best;
    for (const auto &directory : root_.getChildFile(id).findChildFiles(juce::File::findDirectories, false))
        if (isValidVersion(directory.getFileName()) &&
            (best == juce::File() || compareVersions(directory.getFileName(), best.getFileName()) > 0))
            best = directory;
    return best;
}

juce::Result PackManager::checkInstalled(const juce::File &directory, Manifest &manifest,
                                         juce::MemoryBlock *library) const {
    juce::MemoryBlock manifestBytes, signature;
    if (!directory.getChildFile("manifest.json").loadFileAsData(manifestBytes) ||
        !directory.getChildFile("SIGNATURE").loadFileAsData(signature))
        return fail(juce::String::fromUTF8("A instalação do pacote está incompleta."));
    std::vector<std::pair<juce::String, juce::String>> hashes;
    const auto result = verifyManifest(manifestBytes, signature, options_, manifest, hashes);
    if (result.failed())
        return result;
    if (manifest.id != directory.getParentDirectory().getFileName() ||
        manifest.version != directory.getFileName())
        return fail(juce::String::fromUTF8("A instalação do pacote não corresponde ao manifesto."));
    for (const auto &[path, hash] : hashes) {
        juce::MemoryBlock data;
        if (!directory.getChildFile(path).loadFileAsData(data) ||
            juce::SHA256(data.getData(), data.getSize()).toHexString() != hash)
            return fail(
                juce::String::fromUTF8("Um arquivo do pacote instalado está ausente ou foi alterado."));
        if (library != nullptr && path == manifest.library)
            *library = std::move(data);
    }
    return juce::Result::ok();
}

juce::Result PackManager::install(const juce::File &packFile, bool allowDowngrade) {
    const std::lock_guard<std::mutex> operation(operations_);
    if (packFile.getSize() > 128 * 1024 * 1024)
        return fail(juce::String::fromUTF8("O pacote é grande demais."));
    juce::MemoryBlock bytes; // lido uma única vez: o que é verificado é o que é gravado
    if (!packFile.loadFileAsData(bytes))
        return fail(juce::String::fromUTF8("Não foi possível ler o arquivo."));
    Pack pack;
    const auto verified = verifyPack(bytes, options_, pack);
    if (verified.failed())
        return verified;

    const auto &id = pack.manifest.id;
    const auto current = versionDirectory(id);
    const bool exists = current != juce::File();
    if (exists && !allowDowngrade && compareVersions(pack.manifest.version, current.getFileName()) < 0)
        return fail(juce::String::fromUTF8("Já existe uma versão mais nova deste firmware instalada."));

    const auto idDirectory = root_.getChildFile(id);
    const auto target = idDirectory.getChildFile(pack.manifest.version);
    const auto inUse = [this, &id] {
        const std::lock_guard<std::mutex> lock(slots_->mutex);
        return !slots_->busy[id].empty();
    };
    if (target.exists() && inUse())
        return fail(
            juce::String::fromUTF8("Este firmware está em uso. Troque para outro e instale de novo."));
    const auto staging = root_.getChildFile(".instalando");
    staging.deleteRecursively();
    if (staging.createDirectory().failed() || idDirectory.createDirectory().failed())
        return fail(juce::String::fromUTF8("Não foi possível criar a pasta dos pacotes."));
    restrictToOwner(root_);
    restrictToOwner(staging);
    bool written = writeFile(staging.getChildFile("manifest.json"), pack.manifestBytes) &&
                   writeFile(staging.getChildFile("SIGNATURE"), pack.signature);
    for (const auto &file : pack.files)
        written = written && writeFile(staging.getChildFile(file.path), file.data);
    if (written)
        target.deleteRecursively();
    if (!written || !staging.moveFileTo(target)) {
        staging.deleteRecursively();
        return fail(juce::String::fromUTF8("Não foi possível gravar o pacote."));
    }
    // Remove as outras versões (a biblioteca já mapeada por um firmware aberto continua válida).
    for (const auto &directory : idDirectory.findChildFiles(juce::File::findDirectories, false))
        if (directory != target)
            directory.deleteRecursively();
    return juce::Result::ok();
}

bool PackManager::isDowngrade(const juce::File &packFile) const {
    juce::MemoryBlock bytes;
    Pack pack;
    if (packFile.getSize() > 128 * 1024 * 1024 || !packFile.loadFileAsData(bytes) ||
        verifyPack(bytes, options_, pack).failed())
        return false;
    const auto current = versionDirectory(pack.manifest.id);
    return current != juce::File() && compareVersions(pack.manifest.version, current.getFileName()) < 0;
}

juce::Result PackManager::remove(const juce::String &id) {
    const std::lock_guard<std::mutex> operation(operations_);
    if (versionDirectory(id) == juce::File())
        return fail(juce::String::fromUTF8("Este firmware não está instalado."));
    const std::lock_guard<std::mutex> lock(slots_->mutex);
    if (!slots_->busy[id].empty())
        return fail(juce::String::fromUTF8("Troque de firmware antes de remover este."));
    return root_.getChildFile(id).deleteRecursively()
               ? juce::Result::ok()
               : fail(juce::String::fromUTF8("Não foi possível remover o pacote."));
}

std::vector<Manifest> PackManager::installed() const {
    std::vector<Manifest> result;
    for (const auto &directory : root_.findChildFiles(juce::File::findDirectories, false)) {
        Manifest manifest;
        const auto version = versionDirectory(directory.getFileName());
        if (version != juce::File() && checkInstalled(version, manifest, nullptr).wasOk())
            result.push_back(manifest);
    }
    return result;
}

std::unique_ptr<FirmwareModule> PackManager::createModule(const juce::String &id, juce::String &error) {
    const std::lock_guard<std::mutex> operation(operations_);
    const auto directory = versionDirectory(id);
    if (directory == juce::File()) {
        error = juce::String::fromUTF8("Este firmware não está instalado.");
        return nullptr;
    }
    Manifest manifest;
    juce::MemoryBlock library;
    const auto checked = checkInstalled(directory, manifest, &library);
    if (checked.failed()) {
        error = checked.getErrorMessage();
        return nullptr;
    }
    // O firmware guarda estado estático: cada instância viva usa a sua própria cópia da biblioteca.
    int slot = 0;
    {
        const std::lock_guard<std::mutex> lock(slots_->mutex);
        while (slots_->busy[id].count(slot) != 0)
            ++slot;
    }
    if (slot >= manifest.maxInstances) {
        error = juce::String::fromUTF8("Este firmware já está no número máximo de instâncias.");
        return nullptr;
    }
    const auto copy =
        directory.getChildFile(".instancia-" + juce::String(slot) +
                               juce::File(directory.getChildFile(manifest.library)).getFileExtension());
    copy.deleteFile();
    if (!writeFile(copy, library)) {
        error = juce::String::fromUTF8("Não foi possível preparar o firmware.");
        return nullptr;
    }
    auto module = PackFirmwareModule::load(copy.getFullPathName().toStdString(), error);
    if (module == nullptr)
        return nullptr;
    if (module->info().id != id) {
        error = juce::String::fromUTF8("A biblioteca não corresponde ao manifesto do pacote.");
        return nullptr;
    }
    {
        const std::lock_guard<std::mutex> lock(slots_->mutex);
        slots_->busy[id].insert(slot);
    }
    module->setCloseHandler([slots = slots_, id, slot] {
        const std::lock_guard<std::mutex> lock(slots->mutex);
        slots->busy[id].erase(slot);
    });
    return module;
}

juce::StringArray registerInstalled(const std::shared_ptr<PackManager> &manager) {
    juce::StringArray added;
    for (const auto &manifest : manager->installed()) {
        const auto id = manifest.id;
        const bool registered = FirmwareRegistry::instance().add(id, [manager, id] {
            juce::String error;
            auto module = manager->createModule(id, error);
            if (module == nullptr)
                juce::Logger::writeToLog(error);
            return module;
        });
        if (registered)
            added.add(id);
    }
    return added;
}

} // namespace cartucho::packs
