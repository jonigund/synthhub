#pragma once
#include "../Fm1HostModule.h"

namespace cartucho {
// Jr-106, de Fabio Lopes Music (GPL-3.0-only), sobre o Felucca e o porte para o SMK-37 de genkigenki.
class Jr106Module final : public Fm1HostModule {
  public:
    Jr106Module();
    FirmwareInfo info() const override;
    void init(VirtualBoard &, FlashStore &) override;
};
} // namespace cartucho
