// Ferramenta de linha de comando dos pacotes .shfw (usa o mesmo verificador do app).
#include "packs/PackFormat.h"
#include "packs/PackManager.h"
#include "packs/shfw_abi.h"
#include <iostream>
#include <sys/stat.h>

using namespace cartucho::packs;

namespace {
int die(const juce::String &message) {
    std::cerr << message.toRawUTF8() << std::endl;
    return 1;
}
bool readKey32(const juce::File &file, std::array<uint8_t, 32> &out) {
    juce::MemoryBlock data;
    data.loadFromHexString(file.loadFileAsString().trim());
    if (data.getSize() != out.size())
        return false;
    data.copyTo(out.data(), 0, out.size());
    return true;
}
juce::String hex(const std::array<uint8_t, 32> &key) {
    return juce::String::toHexString(key.data(), static_cast<int>(key.size()), 0);
}
juce::File path(const juce::String &text) {
    return juce::File::getCurrentWorkingDirectory().getChildFile(text);
}

const char *const usage =
    "uso:\n"
    "  shfw keygen <chave-secreta>            (grava também <chave-secreta>.pub)\n"
    "  shfw pack <descricao.json> <chave-secreta> <saida.shfw>\n"
    "  shfw inspect <pacote.shfw> <key_id> <chave.pub>   (verifica e mostra o manifesto)\n"
    "  shfw install <pacote.shfw> <key_id> <chave.pub> <pasta-de-pacotes>\n"
    "  shfw remove <id> <pasta-de-pacotes>\n";
} // namespace

int main(int argc, char **argv) {
    const juce::StringArray args(argv + 1, argc - 1);
    if (args.size() == 2 && args[0] == "keygen") {
        const auto secretFile = path(args[1]);
        if (secretFile.exists())
            return die(juce::String::fromUTF8("O arquivo de chave já existe; não vou sobrescrever."));
        SecretSeed seed{};
        juce::FileInputStream random(juce::File("/dev/urandom"));
        if (!random.openedOk() || random.read(seed.data(), 32) != 32)
            return die(juce::String::fromUTF8("Sem fonte de números aleatórios."));
        umask(0077);
        if (!secretFile.replaceWithText(hex(seed) + "\n") ||
            !path(args[1] + ".pub").replaceWithText(hex(publicKeyFor(seed)) + "\n"))
            return die(juce::String::fromUTF8("Não foi possível gravar a chave."));
        return 0;
    }
    if (args.size() == 4 && args[0] == "pack") {
        // descricao.json: campos do manifesto e "files": [{"path": "...", "from": "..."}]
        const auto description = path(args[1]);
        const auto json = juce::JSON::parse(description);
        const auto *list = json["files"].getArray();
        SecretSeed seed{};
        if (list == nullptr || !readKey32(path(args[2]), seed))
            return die(juce::String::fromUTF8("Descrição ou chave inválida."));
        Manifest m;
        m.id = json["id"].toString();
        m.name = json["name"].toString();
        m.version = json["version"].toString();
        m.license = json["license"].toString();
        m.platform = json.hasProperty("platform") ? json["platform"].toString() : currentPlatform();
        m.minAppVersion = json["min_app_version"].toString();
        m.keyId = json["key_id"].toString();
        m.library = json["library"].toString();
        m.sourceUrl = json["source_url"].toString();
        m.author = json["author"].toString();
        m.homepage = json["homepage"].toString();
        m.abiMajor = SHFW_ABI_MAJOR;
        m.abiMinor = SHFW_ABI_MINOR;
        m.maxInstances = json.hasProperty("max_instances") ? static_cast<int>(json["max_instances"]) : 1;
        m.commercialUse = static_cast<bool>(json["commercial_use"]);
        std::vector<PackFile> files;
        for (const auto &item : *list) {
            PackFile file{item["path"].toString(), {}};
            const auto source = description.getParentDirectory().getChildFile(item["from"].toString());
            if (!source.loadFileAsData(file.data))
                return die(juce::String::fromUTF8("Não foi possível ler ") + source.getFullPathName());
            files.push_back(std::move(file));
        }
        const auto output = path(args[3]);
        auto result = writePack(m, files, seed, output);
        if (result.wasOk()) { // o que a ferramenta gera tem de passar no verificador do app
            juce::MemoryBlock bytes;
            Pack pack;
            output.loadFileAsData(bytes);
            result = verifyPack(bytes, {{{m.keyId, publicKeyFor(seed)}}, m.platform, "9999", {}}, pack);
            if (result.failed())
                output.deleteFile();
        }
        return result.wasOk() ? 0 : die(result.getErrorMessage());
    }
    if (args.size() == 4 && args[0] == "inspect") {
        juce::MemoryBlock bytes;
        PublicKey key{};
        if (!path(args[1]).loadFileAsData(bytes) || !readKey32(path(args[3]), key))
            return die(juce::String::fromUTF8("Não foi possível ler o pacote ou a chave."));
        Pack pack;
        const auto platform = juce::JSON::parse([&bytes] {
                                  juce::MemoryInputStream input(bytes, false);
                                  juce::ZipFile zip(input);
                                  std::unique_ptr<juce::InputStream> s(
                                      zip.createStreamForEntry(zip.getIndexOfFileName("manifest.json")));
                                  return s != nullptr ? s->readEntireStreamAsString() : juce::String();
                              }())["platform"]
                                  .toString();
        const auto result = verifyPack(bytes, {{{args[2], key}}, platform, "9999", {}}, pack);
        if (result.failed())
            return die(result.getErrorMessage());
        std::cout << pack.manifestBytes.toString().toRawUTF8() << std::endl;
        return 0;
    }
    if ((args.size() == 5 && args[0] == "install") || (args.size() == 3 && args[0] == "remove")) {
        const bool installing = args[0] == "install";
        PublicKey key{};
        if (installing && !readKey32(path(args[3]), key))
            return die(juce::String::fromUTF8("Não foi possível ler a chave."));
        VerifyOptions options{{}, currentPlatform(), "9999", {"atelier", "sf2player"}};
        if (installing)
            options.trustedKeys.push_back({args[2], key});
        PackManager manager(path(args[installing ? 4 : 2]), options);
        const auto result = installing ? manager.install(path(args[1])) : manager.remove(args[1]);
        return result.wasOk() ? 0 : die(result.getErrorMessage());
    }
    std::cerr << usage;
    return 2;
}
