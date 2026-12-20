#pragma once
#include "../Fm1HostModule.h"

namespace cartucho {
// S1Vave, de Andrew GG (GPL-3.0-only), build SMK-37. Sem o logotipo do autor (TRADEMARK.md).
class S1vaveModule final : public Fm1HostModule {
  public:
    S1vaveModule();
    FirmwareInfo info() const override;
    void init(VirtualBoard &, FlashStore &) override;
};
} // namespace cartucho
