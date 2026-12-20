#pragma once
#include "../Fm1HostModule.h"

namespace cartucho {
// FoMni, de Charles Vestal (GPL-3.0-only), porte para o SMK-37 de genkigenki.
class FomniModule final : public Fm1HostModule {
  public:
    FomniModule();
    FirmwareInfo info() const override;
    void init(VirtualBoard &, FlashStore &) override;
};
} // namespace cartucho
