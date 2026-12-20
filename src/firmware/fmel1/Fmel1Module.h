#pragma once
#include "../Fm1HostModule.h"

namespace cartucho {
// FMEL-1, de AntonioAltea (GPL-3.0-only); as fitas são só para uso não comercial (licencas/LICENCAS.md).
class Fmel1Module final : public Fm1HostModule {
  public:
    Fmel1Module();
    FirmwareInfo info() const override;
    void init(VirtualBoard &, FlashStore &) override;
};
} // namespace cartucho
