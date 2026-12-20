#pragma once
#include "packs/shfw_abi.h"

extern const ShfwHost *shfw_pack_host; // definido por create() do pacote
namespace cartucho {
class FlashStore;
}
// A FlashStore que representa a cópia entregue a storeState(); as outras são a flash do firmware.
extern const cartucho::FlashStore *shfw_pack_state_flash;
