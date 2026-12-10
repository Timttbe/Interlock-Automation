#include "registro_nvs.h"
#include <string.h>
#include "crc32.h"

size_t montarRegistro(uint32_t magic, uint16_t versao, const void* dados, size_t n, uint8_t* saida,
                      size_t capacidade) {
  if (n > 0xFFFF || n + TAM_EXTRA_REGISTRO > capacidade) return 0;
  CabecalhoRegistro c = {magic, versao, static_cast<uint16_t>(n)};
  memcpy(saida, &c, sizeof(c));
  memcpy(saida + sizeof(c), dados, n);
  uint32_t crc = crc32(saida, sizeof(c) + n);
  memcpy(saida + sizeof(c) + n, &crc, sizeof(crc));
  return n + TAM_EXTRA_REGISTRO;
}

bool abrirRegistro(uint32_t magic, uint16_t versao, const uint8_t* bloco, size_t tamanhoBloco, void* dados,
                   size_t n) {
  if (tamanhoBloco != n + TAM_EXTRA_REGISTRO) return false;
  CabecalhoRegistro c;
  memcpy(&c, bloco, sizeof(c));
  if (c.magic != magic || c.versao != versao || c.tamanho != n) return false;
  uint32_t crc;
  memcpy(&crc, bloco + sizeof(c) + n, sizeof(crc));
  if (crc != crc32(bloco, sizeof(c) + n)) return false;
  memcpy(dados, bloco + sizeof(c), n);
  return true;
}
