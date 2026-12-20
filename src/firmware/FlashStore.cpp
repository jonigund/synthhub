#include "FlashStore.h"
#include <algorithm>
#include <cstring>

// Keep the registry object in the existing firmware archive translation unit. This forces the
// registered module factory into static links; otherwise a TU with only static registration can be
// discarded by the linker. FirmwareRegistry.cpp is the implementation source included here.
#include "FirmwareRegistry.cpp"

namespace cartucho {
namespace {
constexpr uint32_t kObjectMagic = 0x4352544Fu;
struct ObjectHeader {
    uint32_t magic;
    uint32_t sequence;
    uint32_t size;
    uint32_t checksum;
};
static_assert(sizeof(ObjectHeader) == 16);

uint32_t checksum(const uint8_t *data, uint32_t size) {
    uint32_t value = 2166136261u;
    for (uint32_t i = 0; i < size; ++i)
        value = (value ^ data[i]) * 16777619u;
    return value;
}

uint32_t objectOffset(uint32_t object, uint32_t bank) { return 0x9D000u + (object * 2u + bank) * 4096u; }
bool firmwareRange(uint32_t offset, uint32_t size) {
    if (offset >= 0xC2000u && offset <= 0xEB000u)
        return size <= 0xEB000u - offset;
    return (offset >= 0x97000u && offset <= 0x9D000u && size <= 0x9D000u - offset) ||
           (offset >= 0xA3000u && offset <= 0xC0000u && size <= 0xC0000u - offset);
}

bool readObject(const std::array<uint8_t, FlashStore::kCapacity> &bytes, uint32_t object, uint32_t bank,
                ObjectHeader &header) {
    const auto offset = objectOffset(object, bank);
    std::memcpy(&header, bytes.data() + offset, sizeof(header));
    if (header.magic != kObjectMagic || header.size > 4096u - sizeof(header))
        return false;
    return checksum(bytes.data() + offset + sizeof(header), header.size) == header.checksum;
}
} // namespace

FlashStore::FlashStore() { bytes_.fill(0xff); }
FlashStore::FlashStore(const juce::File &backingFile) : backingFile_(backingFile) {
    bytes_.fill(0xff);
    juce::MemoryBlock data;
    if (backingFile_.existsAsFile() && backingFile_.loadFileAsData(data) && data.getSize() == bytes_.size())
        std::memcpy(bytes_.data(), data.getData(), bytes_.size());
}
FlashStore::~FlashStore() { flush(); }
void FlashStore::copyFrom(const FlashStore &other) noexcept {
    constexpr size_t begin = 0x97000, end = 0xEB000; // os limites de firmwareRange()
    std::memcpy(bytes_.data() + begin, other.bytes_.data() + begin, end - begin);
}
bool FlashStore::loadImage(const void *data, size_t size) {
    if (data == nullptr || size != bytes_.size())
        return false;
    std::memcpy(bytes_.data(), data, size);
    return true;
}
bool FlashStore::flush() {
    if (backingFile_.getFullPathName().isEmpty() || !dirty_)
        return true;
    if (!backingFile_.getParentDirectory().createDirectory().wasOk())
        return false;
    juce::TemporaryFile temporary(backingFile_);
    if (!temporary.getFile().replaceWithData(bytes_.data(), bytes_.size()) ||
        !temporary.overwriteTargetFileWithTemporary())
        return false;
    dirty_ = false;
    return true;
}
const uint8_t *FlashStore::data(uint32_t offset) const {
    return firmwareRange(offset, 1) ? bytes_.data() + offset : nullptr;
}
int FlashStore::erase(uint32_t offset) {
    if (offset % kSectorSize || !firmwareRange(offset, kSectorSize))
        return -1;
    std::fill_n(bytes_.data() + offset, kSectorSize, uint8_t{0xff});
    dirty_ = true;
    return 0;
}
int FlashStore::write(uint32_t offset, const void *source, uint32_t size) {
    if (source == nullptr || !firmwareRange(offset, size))
        return -1;
    const auto *input = static_cast<const uint8_t *>(source);
    for (uint32_t i = 0; i < size; ++i) {
        if ((bytes_[offset + i] & input[i]) != input[i])
            return -1;
    }
    for (uint32_t i = 0; i < size; ++i)
        bytes_[offset + i] &= input[i];
    dirty_ = true;
    return 0;
}
int FlashStore::load(uint32_t object, void *destination, uint32_t maximum) const {
    if (!destination || object >= kObjectCount || maximum == 0)
        return -1;
    ObjectHeader a{}, b{};
    const bool validA = readObject(bytes_, object, 0, a);
    const bool validB = readObject(bytes_, object, 1, b);
    if (!validA && !validB)
        return -1;
    const uint32_t bank = !validA || (validB && b.sequence > a.sequence) ? 1u : 0u;
    const auto offset = objectOffset(object, bank);
    const auto &header = bank == 0 ? a : b;
    const uint32_t count = std::min<uint32_t>(maximum, header.size);
    std::memcpy(destination, bytes_.data() + offset + sizeof(ObjectHeader), count);
    return static_cast<int>(count);
}
int FlashStore::save(uint32_t object, const void *source, uint32_t size) {
    if (object >= kObjectCount || source == nullptr || size > 4096u - sizeof(ObjectHeader))
        return -1;
    ObjectHeader a{}, b{};
    const bool validA = readObject(bytes_, object, 0, a);
    const bool validB = readObject(bytes_, object, 1, b);
    const uint32_t active = !validA || (validB && b.sequence > a.sequence) ? 1u : 0u;
    const uint32_t bank = (validA || validB) ? 1u - active : 0u;
    const auto offset = objectOffset(object, bank);
    std::fill_n(bytes_.data() + offset, kSectorSize, uint8_t{0xff});
    if (size > 0)
        std::memcpy(bytes_.data() + offset + sizeof(ObjectHeader), source, size);
    const auto *payload = bytes_.data() + offset + sizeof(ObjectHeader);
    ObjectHeader header{kObjectMagic, std::max(validA ? a.sequence : 0u, validB ? b.sequence : 0u) + 1u, size,
                        checksum(payload, size)};
    std::memcpy(bytes_.data() + offset, &header, sizeof(header));
    dirty_ = true;
    return 0;
}

} // namespace cartucho
