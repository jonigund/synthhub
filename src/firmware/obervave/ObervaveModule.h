#pragma once
#include "../Fm1HostModule.h"

namespace cartucho {
// OberVave (zvenson, GPL-3.0-only), build SMK-37.
class ObervaveModule final : public Fm1HostModule {
  public:
    ObervaveModule();
    FirmwareInfo info() const override;
    void init(VirtualBoard &, FlashStore &) override;
};
} // namespace cartucho
