#pragma once
// A partição "logs" de cada placa (128 KiB), na memória do PC. Fica fora do namespace das placas:
// sobrevive ao reinício simulado (as instâncias "_r"), como a flash de verdade.
#include <stdint.h>
#include <vector>
#include "sim_host.h"

inline std::vector<uint8_t>& flashDoDiario() {
  static std::vector<uint8_t> flash[3];
  std::vector<uint8_t>& f = flash[sim::dispositivo()];
  if (f.empty()) f.assign(128 * 1024, 0xFF);  // flash nova: tudo apagado
  return f;
}
