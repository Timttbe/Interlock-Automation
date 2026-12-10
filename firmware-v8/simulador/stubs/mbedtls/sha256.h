#pragma once
// SHA-256 de mentira (só a impressão da chave do grupo usa): FNV-1a, não é criptografia.
#include <stddef.h>
#include <stdint.h>
inline int mbedtls_sha256(const unsigned char* dados, size_t n, unsigned char saida[32], int) {
  for (int bloco = 0; bloco < 4; bloco++) {
    uint64_t h = 1469598103934665603ULL ^ (uint64_t)bloco;
    for (size_t i = 0; i < n; i++) h = (h ^ dados[i]) * 1099511628211ULL;
    for (int k = 0; k < 8; k++) saida[bloco * 8 + k] = (h >> (8 * k)) & 0xFF;
  }
  return 0;
}
