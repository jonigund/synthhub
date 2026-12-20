#pragma once
#include "FirmwareModule.h"
#include <functional>
#include <map>
#include <mutex>
#include <vector>

namespace cartucho {
class FirmwareRegistry final {
  public:
    using Factory = std::function<std::unique_ptr<FirmwareModule>()>;
    static FirmwareRegistry &instance();
    bool add(const juce::String &id, Factory factory);
    std::unique_ptr<FirmwareModule> create(const juce::String &id) const;
    juce::StringArray ids() const;
    bool remove(const juce::String &id); // usado pelos pacotes de firmware

  private:
    mutable std::mutex mutex_;
    std::map<juce::String, Factory> factories_;
};
} // namespace cartucho

// Registration lives in a TU that the linker must retain. Registry.cpp references builtin
// registrations directly so static archive dead stripping cannot omit them.
#define CARTUCHO_FIRMWARE_JOIN_IMPL(A, B) A##B
#define CARTUCHO_FIRMWARE_JOIN(A, B) CARTUCHO_FIRMWARE_JOIN_IMPL(A, B)
#define CARTUCHO_REGISTER_FIRMWARE_IMPL(ID, TYPE, N)                                                         \
    namespace {                                                                                              \
    const bool CARTUCHO_FIRMWARE_JOIN(cartucho_firmware_registered_,                                         \
                                      N) = ::cartucho::FirmwareRegistry::instance().add(ID, [] {             \
        return std::make_unique<TYPE>();                                                                     \
    });                                                                                                      \
    }
#define CARTUCHO_REGISTER_FIRMWARE(ID, TYPE) CARTUCHO_REGISTER_FIRMWARE_IMPL(ID, TYPE, __COUNTER__)
