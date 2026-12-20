#pragma once
#include <array>
#include <juce_core/juce_core.h>
#include <vector>

// Formato .shfw (ZIP): manifest.json, SIGNATURE (Ed25519 do manifesto) e os arquivos listados no manifesto
// com SHA-256. Nada é executado nem gravado antes de a assinatura e todos os hashes conferirem.
namespace cartucho::packs {

using PublicKey = std::array<uint8_t, 32>;
using SecretSeed = std::array<uint8_t, 32>;

struct TrustedKey {
    juce::String id;
    PublicKey key;
};

struct Manifest {
    juce::String id, name, version, license, platform, minAppVersion, keyId, library, sourceUrl, author,
        homepage;
    int abiMajor = 0, abiMinor = 0, maxInstances = 1;
    bool commercialUse = false;
};

struct PackFile {
    juce::String path;
    juce::MemoryBlock data;
};

struct Pack {
    Manifest manifest;
    juce::MemoryBlock manifestBytes, signature;
    std::vector<PackFile> files; // só os listados no manifesto, já conferidos
};

struct VerifyOptions {
    std::vector<TrustedKey> trustedKeys;
    juce::String platform, appVersion;
    juce::StringArray builtinIds;
};

juce::String currentPlatform();
int compareVersions(const juce::String &a, const juce::String &b); // <0, 0, >0
bool isValidId(const juce::String &id);
bool isValidVersion(const juce::String &version);
bool isSafePath(const juce::String &path);

// Devolve falha com mensagem em português; só preenche `pack` quando tudo confere.
juce::Result verifyPack(const juce::MemoryBlock &zip, const VerifyOptions &options, Pack &pack);
// Confere assinatura e manifesto isolados (usado também ao carregar um pacote já instalado).
juce::Result verifyManifest(const juce::MemoryBlock &manifestBytes, const juce::MemoryBlock &signature,
                            const VerifyOptions &options, Manifest &manifest,
                            std::vector<std::pair<juce::String, juce::String>> &hashes);

PublicKey publicKeyFor(const SecretSeed &seed);
// Monta e assina um .shfw. `manifest.keyId` etc. já preenchidos; os hashes são calculados aqui.
juce::Result writePack(const Manifest &manifest, const std::vector<PackFile> &files, const SecretSeed &seed,
                       const juce::File &output);

} // namespace cartucho::packs
