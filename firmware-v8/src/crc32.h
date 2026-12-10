#pragma once
// CRC-32 (o mesmo do zip e da Ethernet), sem depender do ESP32: roda também nos testes no PC.
#include <stddef.h>
#include <stdint.h>

uint32_t crc32(const void* dados, size_t n, uint32_t crcAnterior = 0);
