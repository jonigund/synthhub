#include "Sf2LibraryStore.h"

namespace cartucho::sf2 {
LibraryStore::LibraryStore(juce::File appFolder) : folder_(appFolder.getChildFile("soundfonts")) {}

std::vector<Entry> LibraryStore::list() const {
    std::vector<Entry> entries;
    for (const auto &file : folder_.findChildFiles(juce::File::findFiles, false, "*.sf2")) {
        Library library;
        juce::String error;
        if (!Library::open(file, library, error, kMaximumLibraryBytes))
            continue;
        entries.push_back({file, library.metadata(), library.presets()});
    }
    return entries;
}

bool LibraryStore::add(const juce::File &source, Entry &entry, juce::String &error) {
    error.clear();
    if (!source.existsAsFile() || !source.hasFileExtension("sf2")) {
        error = juce::String::fromUTF8("Escolha um arquivo SoundFont SF2.");
        return false;
    }
    const auto size = source.getSize();
    if (size <= 0 || size > kMaximumLibraryBytes) {
        error = juce::String::fromUTF8("O banco SF2 está vazio ou excede o limite de 1 GiB.");
        return false;
    }
    if (!folder_.createDirectory()) {
        error = juce::String::fromUTF8("Não foi possível criar a pasta soundfonts do aplicativo.");
        return false;
    }
    auto destination = folder_.getChildFile(source.getFileName());
    for (int suffix = 2; destination.exists(); ++suffix) {
        const auto base = source.getFileNameWithoutExtension();
        destination = folder_.getChildFile(base + " (" + juce::String(suffix) + ").sf2");
    }
    const auto temporary = folder_.getNonexistentChildFile("importacao", ".sf2.part", false);
    if (!source.copyFileTo(temporary)) {
        error =
            juce::String::fromUTF8("Não foi possível copiar o banco SF2. Verifique o espaço livre no disco.");
        return false;
    }
    Library library;
    if (!Library::open(temporary, library, error, kMaximumLibraryBytes)) {
        temporary.deleteFile();
        return false;
    }
    if (!temporary.moveFileTo(destination)) {
        temporary.deleteFile();
        error =
            juce::String::fromUTF8("Não foi possível salvar o banco SF2. Verifique o espaço livre no disco.");
        return false;
    }
    entry = {destination, library.metadata(), library.presets()};
    return true;
}

bool LibraryStore::remove(const juce::File &file, juce::String &error) {
    error.clear();
    if (file.getParentDirectory() != folder_ || !file.hasFileExtension("sf2")) {
        error = juce::String::fromUTF8("Esta biblioteca não pertence à pasta do aplicativo.");
        return false;
    }
    if (!file.deleteFile()) {
        error = juce::String::fromUTF8("Não foi possível remover a biblioteca SoundFont.");
        return false;
    }
    if (lastSelected() == file.getFileName())
        setLastSelected({});
    return true;
}

juce::String LibraryStore::lastSelected() const {
    return folder_.getChildFile("last-selected.txt").loadFileAsString().trim();
}

void LibraryStore::setLastSelected(const juce::String &fileName) const {
    folder_.createDirectory();
    folder_.getChildFile("last-selected.txt").replaceWithText(fileName);
}
} // namespace cartucho::sf2
