#include "crc32.h"

uint32_t crc32(const void* dados, size_t n, uint32_t crcAnterior) {
  const uint8_t* p = static_cast<const uint8_t*>(dados);
  uint32_t crc = ~crcAnterior;
  for (size_t i = 0; i < n; i++) {
    crc ^= p[i];
    for (int b = 0; b < 8; b++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}
