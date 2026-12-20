#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace cartucho {
// As rodas do SMK-37 como o conversor analógico do teclado as entrega (0..1023), para os firmwares que fazem
// a própria leitura. Cada prepare_*.py abre o curso da roda de afinação (SPAN0) para os 511 daqui: sem isso o
// firmware esperaria a roda física, de curso curto, e saturaria com um sexto do giro.
inline uint16_t rawPitchWheel(float value) {
    return static_cast<uint16_t>(511.0f + std::round(std::clamp(value, -1.0f, 1.0f) * 511.0f));
}
// Parada, a leitura é alta (620); para cima ela desce até 485. Entre 608 e 620 é a folga do repouso.
inline uint16_t rawModWheel(float value) {
    return value <= 0.0f ? uint16_t{620}
                         : static_cast<uint16_t>(608.0f - std::round(std::min(value, 1.0f) * 123.0f));
}
} // namespace cartucho
