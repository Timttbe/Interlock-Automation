#pragma once
// gpio_set_level do ESP-IDF, para o simulador: escreve no mesmo pino simulado do digitalWrite.
#include "../Arduino.h"
typedef int gpio_num_t;
inline int gpio_set_level(gpio_num_t pino, uint32_t nivel) {
  sim::host()->digitalWrite(sim::dispositivo(), pino, static_cast<int>(nivel));
  return 0;
}
