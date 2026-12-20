#pragma once
// O simulador do site roda os módulos do app sem o JUCE. Aqui está só o que eles usam: texto simples e, para
// a flash, um "arquivo" que não existe (no navegador a memória do firmware vive enquanto a página está
// aberta).
#include <array>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace std {
struct mutex { // uma linha de execução só: nada a travar
    void lock() {}
    void unlock() {}
    bool try_lock() { return true; }
};
} // namespace std

namespace juce {
class String {
  public:
    String() = default;
    String(const char *text) : text_(text ? text : "") {}
    static String fromUTF8(const char *text) { return String(text); }
    bool isEmpty() const { return text_.empty(); }
    const char *toRawUTF8() const { return text_.c_str(); }

  private:
    std::string text_;
};
using StringArray = std::vector<String>;
class File {};
class MemoryBlock {
  public:
    MemoryBlock(const void *, size_t) {}
};
template <typename... T> void ignoreUnused(T &&...) {}
} // namespace juce
