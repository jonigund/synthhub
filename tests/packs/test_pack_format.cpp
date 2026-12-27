#include "packs/PackManager.h"
#include "packs/shfw_abi.h"
#include <catch2/catch_test_macros.hpp>

using namespace cartucho;
using namespace cartucho::packs;

namespace {
SecretSeed seed(uint8_t value) {
    SecretSeed s{};
    s.fill(value);
    return s;
}
VerifyOptions options() {
    return {
        {{"teste", publicKeyFor(seed(7))}}, currentPlatform(), "1.0.0", {"atelier", "sf2player", "smksynth"}};
}
Manifest manifest() {
    Manifest m;
    m.id = "fmini1";
    m.name = "FMini-1";
    m.version = "2.6.0";
    m.license = "GPL-3.0-only";
    m.platform = currentPlatform();
    m.keyId = "teste";
    m.library = "lib/fw.so";
    m.abiMajor = SHFW_ABI_MAJOR;
    m.abiMinor = SHFW_ABI_MINOR;
    m.maxInstances = 2;
    return m;
}
std::vector<PackFile> files(const juce::MemoryBlock &library) {
    return {{"lib/fw.so", library}, {"LICENSE", juce::MemoryBlock("GPL", 3)}};
}
std::vector<PackFile> fakeFiles() { return files(juce::MemoryBlock("nao e uma biblioteca", 20)); }

struct Temp {
    juce::File dir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                         .getNonexistentChildFile("shfw-teste", "", false);
    Temp() { dir.createDirectory(); }
    ~Temp() { dir.deleteRecursively(); }
    juce::File pack(const Manifest &m, const std::vector<PackFile> &content, uint8_t key = 7) {
        const auto file = dir.getNonexistentChildFile("p", ".shfw", false);
        REQUIRE(writePack(m, content, seed(key), file).wasOk());
        return file;
    }
};
juce::Result verify(const juce::File &file) {
    juce::MemoryBlock bytes;
    file.loadFileAsData(bytes);
    Pack pack;
    return verifyPack(bytes, options(), pack);
}
// Reescreve o ZIP trocando, acrescentando ou duplicando uma entrada, sem reassinar.
juce::File tamper(Temp &temp, const juce::File &source, const juce::String &name, const juce::String &content,
                  bool replace) {
    juce::ZipFile zip(source);
    juce::ZipFile::Builder builder;
    for (int i = 0; i < zip.getNumEntries(); ++i) {
        const auto entry = zip.getEntry(i)->filename;
        if (replace && entry == name)
            continue;
        std::unique_ptr<juce::InputStream> stream(zip.createStreamForEntry(i));
        juce::MemoryBlock data;
        stream->readIntoMemoryBlock(data);
        builder.addEntry(new juce::MemoryInputStream(data, true), 9, entry, juce::Time());
    }
    builder.addEntry(new juce::MemoryInputStream(content.toRawUTF8(), content.getNumBytesAsUTF8(), true), 9,
                     name, juce::Time());
    const auto out = temp.dir.getNonexistentChildFile("t", ".shfw", false);
    juce::FileOutputStream stream(out);
    builder.writeToStream(stream, nullptr);
    return out;
}
} // namespace

TEST_CASE("Pacote íntegro e assinado é aceito", "[packs]") {
    Temp temp;
    CHECK(verify(temp.pack(manifest(), fakeFiles())).wasOk());
}

TEST_CASE("Pacotes adulterados, truncados ou incompatíveis são recusados", "[packs]") {
    Temp temp;
    const auto good = temp.pack(manifest(), fakeFiles());
    CHECK(verify(temp.pack(manifest(), fakeFiles(), 8)).failed()); // outra chave com o mesmo key_id
    CHECK(verify(tamper(temp, good, "lib/fw.so", "trocado", true)).failed());
    CHECK(verify(tamper(temp, good, "manifest.json", "{\"key_id\":\"teste\"}", true)).failed());
    CHECK(verify(tamper(temp, good, "extra.txt", "x", false)).failed());
    CHECK(verify(tamper(temp, good, "../fora.txt", "x", false)).failed());
    CHECK(verify(tamper(temp, good, "LICENSE", "duplicada", false)).failed());

    juce::MemoryBlock bytes;
    good.loadFileAsData(bytes);
    for (size_t size : {size_t(0), size_t(10), bytes.getSize() / 2, bytes.getSize() - 1}) {
        Pack pack;
        CHECK(verifyPack(juce::MemoryBlock(bytes.getData(), size), options(), pack).failed());
    }

    auto m = manifest();
    m.platform = "outro-sistema";
    CHECK(verify(temp.pack(m, fakeFiles())).failed());
    m = manifest();
    m.abiMajor = 2;
    CHECK(verify(temp.pack(m, fakeFiles())).failed());
    m = manifest();
    m.abiMinor = static_cast<int>(SHFW_ABI_MINOR) + 1;
    CHECK(verify(temp.pack(m, fakeFiles())).failed());
    m = manifest();
    m.id = "atelier";
    CHECK(verify(temp.pack(m, fakeFiles())).failed());
    m = manifest();
    m.id = "../x";
    CHECK(verify(temp.pack(m, fakeFiles())).failed());
    m = manifest();
    m.minAppVersion = "2.0";
    CHECK(verify(temp.pack(m, fakeFiles())).failed());
    m = manifest();
    m.keyId = "desconhecida";
    CHECK(verify(temp.pack(m, fakeFiles())).failed());
    auto unsafe = fakeFiles();
    unsafe.push_back({"../../fora", juce::MemoryBlock("x", 1)});
    CHECK(verify(temp.pack(manifest(), unsafe)).failed());
}

TEST_CASE("Instalação: rebaixamento, adulteração depois de instalado e biblioteca inválida", "[packs]") {
    Temp temp;
    PackManager manager(temp.dir.getChildFile("packs"), options());
    auto newer = manifest();
    newer.version = "2.10.0";
    REQUIRE(manager.install(temp.pack(newer, fakeFiles())).wasOk());
    CHECK(manager.install(temp.pack(manifest(), fakeFiles())).failed()); // 2.6.0 < 2.10.0
    CHECK(manager.installed().size() == 1);
    juce::String error;
    CHECK(manager.createModule("fmini1", error) == nullptr); // dlopen falha sem derrubar nada
    CHECK(error.isNotEmpty());
    REQUIRE(manager.install(temp.pack(manifest(), fakeFiles()), true).wasOk());
    REQUIRE(manager.installed().size() == 1);
    CHECK(manager.installed()[0].version == "2.6.0");
    temp.dir.getChildFile("packs/fmini1/2.6.0/lib/fw.so").replaceWithText("alterado");
    CHECK(manager.installed().empty());
    CHECK(manager.createModule("fmini1", error) == nullptr);
    CHECK(manager.remove("fmini1").wasOk());
    CHECK(manager.remove("fmini1").failed());
}

TEST_CASE("Pacote real: instalar, abrir duas instâncias independentes e remover", "[packs]") {
    Temp temp;
    juce::MemoryBlock library;
    REQUIRE(juce::File(SHFW_FMINI1_PATH).loadFileAsData(library));
    PackManager manager(temp.dir.getChildFile("packs"), options());
    REQUIRE(manager.install(temp.pack(manifest(), files(library))).wasOk());

    juce::String error;
    auto a = manager.createModule("fmini1", error);
    auto b = manager.createModule("fmini1", error);
    INFO(error);
    REQUIRE(a);
    REQUIRE(b); // cada uma com a própria cópia da biblioteca
    CHECK(manager.createModule("fmini1", error) == nullptr);
    CHECK(manager.remove("fmini1").failed());

    VirtualBoard boardA, boardB;
    FlashStore flashA, flashB;
    a->init(boardA, flashA);
    b->init(boardB, flashB);
    boardA.setKey(12, 0.9f); // só a instância A toca
    float peakA = 0, peakB = 0, left[256], right[256];
    for (int block = 0; block < 100; ++block) {
        a->processBlock(left, right, 256);
        for (float s : left)
            peakA = std::max(peakA, std::abs(s));
        b->processBlock(left, right, 256);
        for (float s : left)
            peakB = std::max(peakB, std::abs(s));
    }
    CHECK(peakA > 0.01f);
    CHECK(peakB < peakA / 100.0f);
    a.reset();
    b.reset();
    CHECK(manager.remove("fmini1").wasOk());
}
