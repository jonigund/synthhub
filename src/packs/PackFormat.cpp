#include "PackFormat.h"
#include "shfw_abi.h"
#include <cstring>
#include <juce_cryptography/juce_cryptography.h>

extern "C" {
#include "monocypher-ed25519.h"
#include "monocypher.h"
}

namespace cartucho::packs {
namespace {
constexpr juce::int64 kMaxPackBytes = 128 * 1024 * 1024;
constexpr juce::int64 kMaxManifestBytes = 256 * 1024;
constexpr int kMaxEntries = 64;
const char *const kManifestName = "manifest.json";
const char *const kSignatureName = "SIGNATURE";

juce::Result fail(const juce::String &message) { return juce::Result::fail(message); }

juce::String sha256(const juce::MemoryBlock &data) {
    return juce::SHA256(data.getData(), data.getSize()).toHexString();
}

void secretKeys(const SecretSeed &seed, uint8_t secret[64], uint8_t publicKey[32]) {
    SecretSeed copy = seed; // a biblioteca apaga a semente recebida
    crypto_ed25519_key_pair(secret, publicKey, copy.data());
}
} // namespace

juce::String currentPlatform() {
#if JUCE_MAC && JUCE_ARM
    return "macos-arm64";
#elif JUCE_MAC
    return "macos-x86_64";
#elif JUCE_ARM
    return "linux-aarch64";
#else
    return "linux-x86_64";
#endif
}

bool isValidId(const juce::String &id) {
    return id.isNotEmpty() && id.length() <= 32 && id.containsOnly("abcdefghijklmnopqrstuvwxyz0123456789_");
}

bool isValidVersion(const juce::String &version) {
    const auto parts = juce::StringArray::fromTokens(version, ".", "");
    if (parts.isEmpty() || parts.size() > 4)
        return false;
    for (const auto &part : parts)
        if (part.isEmpty() || part.length() > 6 || !part.containsOnly("0123456789"))
            return false;
    return true;
}

int compareVersions(const juce::String &a, const juce::String &b) {
    const auto left = juce::StringArray::fromTokens(a, ".", "");
    const auto right = juce::StringArray::fromTokens(b, ".", "");
    for (int i = 0; i < juce::jmax(left.size(), right.size()); ++i) {
        const int difference = left[i].getIntValue() - right[i].getIntValue();
        if (difference != 0)
            return difference;
    }
    return 0;
}

bool isSafePath(const juce::String &path) {
    if (path.isEmpty() || path.length() > 200 || path.startsWithChar('/') || path.endsWithChar('/') ||
        path.containsAnyOf("\\:"))
        return false;
    for (const auto &part : juce::StringArray::fromTokens(path, "/", ""))
        if (part.isEmpty() || part == "." || part == "..")
            return false;
    return true;
}

juce::Result verifyManifest(const juce::MemoryBlock &manifestBytes, const juce::MemoryBlock &signature,
                            const VerifyOptions &options, Manifest &out,
                            std::vector<std::pair<juce::String, juce::String>> &hashes) {
    const auto json = juce::JSON::parse(manifestBytes.toString());
    if (!json.isObject())
        return fail(juce::String::fromUTF8("O manifesto do pacote está ilegível."));
    // O key_id só escolhe a chave; nada mais do manifesto é usado antes de a assinatura conferir.
    const auto keyId = json["key_id"].toString();
    const TrustedKey *trusted = nullptr;
    for (const auto &key : options.trustedKeys)
        if (key.id == keyId)
            trusted = &key;
    if (trusted == nullptr)
        return fail(
            juce::String::fromUTF8("O pacote foi assinado com uma chave que este app não reconhece."));
    if (signature.getSize() != 64 ||
        crypto_ed25519_check(static_cast<const uint8_t *>(signature.getData()), trusted->key.data(),
                             static_cast<const uint8_t *>(manifestBytes.getData()),
                             manifestBytes.getSize()) != 0)
        return fail(
            juce::String::fromUTF8("A assinatura do pacote não confere. O arquivo pode ter sido alterado."));

    Manifest m;
    m.keyId = keyId;
    m.id = json["id"].toString();
    m.name = json["name"].toString();
    m.version = json["version"].toString();
    m.license = json["license"].toString();
    m.platform = json["platform"].toString();
    m.minAppVersion = json["min_app_version"].toString();
    m.library = json["library"].toString();
    m.sourceUrl = json["source_url"].toString();
    m.author = json["author"].toString();
    m.homepage = json["homepage"].toString();
    m.abiMajor = static_cast<int>(json["abi_major"]);
    m.abiMinor = static_cast<int>(json["abi_minor"]);
    m.maxInstances = static_cast<int>(json["max_instances"]);
    m.commercialUse = static_cast<bool>(json["commercial_use"]);
    if (static_cast<int>(json["format"]) != 1)
        return fail(juce::String::fromUTF8("Formato de pacote desconhecido. Atualize o app."));
    if (!isValidId(m.id) || !isValidVersion(m.version) || m.name.isEmpty() || m.license.isEmpty() ||
        m.maxInstances < 1 || m.maxInstances > 8 || !isSafePath(m.library))
        return fail(juce::String::fromUTF8("O manifesto do pacote tem campos inválidos."));
    if (options.builtinIds.contains(m.id))
        return fail(juce::String::fromUTF8("O pacote usa o nome de um firmware que já vem no app."));
    if (m.platform != options.platform)
        return fail(juce::String::fromUTF8("Este pacote é de outro sistema ou processador."));
    if (m.abiMajor != static_cast<int>(SHFW_ABI_MAJOR) || m.abiMinor > static_cast<int>(SHFW_ABI_MINOR))
        return fail(juce::String::fromUTF8("O pacote usa uma interface que esta versão do app não suporta."));
    if (m.minAppVersion.isNotEmpty() &&
        (!isValidVersion(m.minAppVersion) || compareVersions(options.appVersion, m.minAppVersion) < 0))
        return fail(juce::String::fromUTF8("O pacote exige uma versão mais nova do app."));

    hashes.clear();
    bool hasLibrary = false;
    juce::StringArray seen;
    const auto *files = json["files"].getArray();
    if (files == nullptr)
        return fail(juce::String::fromUTF8("O manifesto do pacote não lista arquivos."));
    for (const auto &entry : *files) {
        const auto path = entry["path"].toString();
        if (!isSafePath(path) || path == kManifestName || path == kSignatureName || seen.contains(path, true))
            return fail(juce::String::fromUTF8("O manifesto do pacote lista um caminho inválido."));
        seen.add(path);
        hasLibrary = hasLibrary || path == m.library;
        hashes.emplace_back(path, entry["sha256"].toString());
    }
    if (!hasLibrary)
        return fail(juce::String::fromUTF8("O manifesto do pacote não inclui a biblioteca do firmware."));
    out = m;
    return juce::Result::ok();
}

juce::Result verifyPack(const juce::MemoryBlock &zipBytes, const VerifyOptions &options, Pack &pack) {
    if (static_cast<juce::int64>(zipBytes.getSize()) > kMaxPackBytes)
        return fail(juce::String::fromUTF8("O pacote é grande demais."));
    // O leitor de ZIP tolera arquivo cortado no fim: exige o registro final (sem comentário) inteiro.
    const auto *raw = static_cast<const uint8_t *>(zipBytes.getData());
    const auto size = zipBytes.getSize();
    if (size < 22 || std::memcmp(raw + size - 22, "PK\x05\x06", 4) != 0 || raw[size - 2] != 0 ||
        raw[size - 1] != 0)
        return fail(
            juce::String::fromUTF8("O arquivo não é um pacote de firmware válido ou está incompleto."));
    juce::MemoryInputStream input(zipBytes, false);
    juce::ZipFile zip(input);
    const int count = zip.getNumEntries();
    if (count == 0 || count > kMaxEntries)
        return fail(
            juce::String::fromUTF8("O arquivo não é um pacote de firmware válido ou está incompleto."));

    juce::StringArray names;
    juce::int64 total = 0;
    for (int i = 0; i < count; ++i) {
        const auto *entry = zip.getEntry(i);
        total += entry->uncompressedSize;
        if (!isSafePath(entry->filename) || entry->isSymbolicLink || names.contains(entry->filename, true) ||
            entry->uncompressedSize < 0 || total > kMaxPackBytes)
            return fail(juce::String::fromUTF8("O pacote contém uma entrada não permitida."));
        names.add(entry->filename);
    }

    const auto read = [&zip, &names](const juce::String &name, juce::int64 limit, juce::MemoryBlock &out) {
        const int index = names.indexOf(name);
        if (index < 0)
            return false;
        const auto size = zip.getEntry(index)->uncompressedSize;
        std::unique_ptr<juce::InputStream> stream(zip.createStreamForEntry(index));
        if (size > limit || stream == nullptr)
            return false;
        out.reset();
        stream->readIntoMemoryBlock(out, static_cast<ssize_t>(size) + 1);
        return static_cast<juce::int64>(out.getSize()) == size;
    };

    Pack result;
    if (!read(kManifestName, kMaxManifestBytes, result.manifestBytes) ||
        !read(kSignatureName, 64, result.signature))
        return fail(juce::String::fromUTF8("O pacote não tem manifesto ou assinatura."));
    std::vector<std::pair<juce::String, juce::String>> hashes;
    const auto checked =
        verifyManifest(result.manifestBytes, result.signature, options, result.manifest, hashes);
    if (checked.failed())
        return checked;
    if (static_cast<size_t>(count) != hashes.size() + 2)
        return fail(juce::String::fromUTF8("O conteúdo do pacote não corresponde ao manifesto."));
    for (const auto &[path, hash] : hashes) {
        PackFile file{path, {}};
        if (!read(path, kMaxPackBytes, file.data) || sha256(file.data) != hash)
            return fail(juce::String::fromUTF8("Um arquivo do pacote está ausente ou foi alterado."));
        result.files.push_back(std::move(file));
    }
    pack = std::move(result);
    return juce::Result::ok();
}

PublicKey publicKeyFor(const SecretSeed &seed) {
    uint8_t secret[64];
    PublicKey publicKey{};
    secretKeys(seed, secret, publicKey.data());
    crypto_wipe(secret, sizeof(secret));
    return publicKey;
}

juce::Result writePack(const Manifest &m, const std::vector<PackFile> &files, const SecretSeed &seed,
                       const juce::File &output) {
    juce::Array<juce::var> list;
    for (const auto &file : files) {
        auto *item = new juce::DynamicObject();
        item->setProperty("path", file.path);
        item->setProperty("sha256", sha256(file.data));
        list.add(juce::var(item));
    }
    auto *object = new juce::DynamicObject();
    const juce::var json(object);
    object->setProperty("format", 1);
    object->setProperty("id", m.id);
    object->setProperty("name", m.name);
    object->setProperty("version", m.version);
    object->setProperty("license", m.license);
    object->setProperty("platform", m.platform);
    object->setProperty("abi_major", m.abiMajor);
    object->setProperty("abi_minor", m.abiMinor);
    object->setProperty("min_app_version", m.minAppVersion);
    object->setProperty("max_instances", m.maxInstances);
    object->setProperty("commercial_use", m.commercialUse);
    object->setProperty("key_id", m.keyId);
    object->setProperty("library", m.library);
    object->setProperty("source_url", m.sourceUrl);
    object->setProperty("author", m.author);
    object->setProperty("homepage", m.homepage);
    object->setProperty("files", list);
    const auto text = juce::JSON::toString(json);
    const juce::MemoryBlock manifestBytes(text.toRawUTF8(), text.getNumBytesAsUTF8());

    uint8_t secret[64], publicKey[32], signature[64];
    secretKeys(seed, secret, publicKey);
    crypto_ed25519_sign(signature, secret, static_cast<const uint8_t *>(manifestBytes.getData()),
                        manifestBytes.getSize());
    crypto_wipe(secret, sizeof(secret));

    juce::ZipFile::Builder builder;
    const auto add = [&builder](const juce::String &path, const void *data, size_t size) {
        builder.addEntry(new juce::MemoryInputStream(data, size, true), 9, path,
                         juce::Time(2000, 0, 1, 0, 0));
    };
    add(kManifestName, manifestBytes.getData(), manifestBytes.getSize());
    add(kSignatureName, signature, sizeof(signature));
    for (const auto &file : files)
        add(file.path, file.data.getData(), file.data.getSize());
    output.deleteFile();
    juce::FileOutputStream stream(output);
    if (!stream.openedOk() || !builder.writeToStream(stream, nullptr))
        return fail(juce::String::fromUTF8("Não foi possível gravar o pacote."));
    return juce::Result::ok();
}

} // namespace cartucho::packs
