// Memória do firmware no navegador: as mesmas regras de src/firmware/FlashStore.cpp, sem arquivo por trás.
#include "firmware/FirmwareRegistry.h"
#include "firmware/FlashStore.h"
#include <algorithm>
#include <cstring>
#include <vector>

namespace cartucho {
namespace {
bool firmwareRange(uint32_t offset, uint32_t size) {
    if (offset >= 0xC2000u && offset <= 0xEB000u)
        return size <= 0xEB000u - offset;
    return (offset >= 0x97000u && offset <= 0x9D000u && size <= 0x9D000u - offset) ||
           (offset >= 0xA3000u && offset <= 0xC0000u && size <= 0xC0000u - offset);
}
} // namespace

// Cada .wasm tem um instrumento só, criado direto em simulador.cpp.
FirmwareRegistry &FirmwareRegistry::instance() {
    static FirmwareRegistry registry;
    return registry;
}
bool FirmwareRegistry::add(const juce::String &, Factory) { return true; }

FlashStore::FlashStore() { bytes_.fill(0xff); }
FlashStore::~FlashStore() = default;
void FlashStore::copyFrom(const FlashStore &other) noexcept { bytes_ = other.bytes_; }
const uint8_t *FlashStore::data(uint32_t offset) const {
    return firmwareRange(offset, 1) ? bytes_.data() + offset : nullptr;
}
int FlashStore::erase(uint32_t offset) {
    if (offset % kSectorSize || !firmwareRange(offset, kSectorSize))
        return -1;
    std::fill_n(bytes_.data() + offset, kSectorSize, uint8_t{0xff});
    return 0;
}
int FlashStore::write(uint32_t offset, const void *source, uint32_t size) {
    if (source == nullptr || !firmwareRange(offset, size))
        return -1;
    const auto *input = static_cast<const uint8_t *>(source);
    for (uint32_t i = 0; i < size; ++i)
        if ((bytes_[offset + i] & input[i]) != input[i])
            return -1;
    for (uint32_t i = 0; i < size; ++i)
        bytes_[offset + i] &= input[i];
    return 0;
}
// Os objetos avulsos (projeto, ajustes) ficam à parte: aqui não há dois bancos a alternar.
static std::array<std::vector<uint8_t>, 3> objects;
int FlashStore::load(uint32_t object, void *destination, uint32_t maximum) const {
    if (!destination || object >= objects.size() || objects[object].empty())
        return -1;
    const size_t count = std::min<size_t>(maximum, objects[object].size());
    std::memcpy(destination, objects[object].data(), count);
    return static_cast<int>(count);
}
int FlashStore::save(uint32_t object, const void *source, uint32_t size) {
    if (object >= objects.size() || source == nullptr || size > 4096u - 16u)
        return -1;
    const auto *bytes = static_cast<const uint8_t *>(source);
    objects[object].assign(bytes, bytes + size);
    return 0;
}
} // namespace cartucho

// Trechos dos simuladores de origem que abrem outro programa; no navegador isso não existe.
extern "C" {
int sim_sem_pipe(int *) { return -1; }
int sim_sem_fork() { return -1; }
int sim_sem_waitpid(int, int *, int) { return -1; }
int sim_sem_system(const char *) { return -1; }
}
