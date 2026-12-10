#pragma once
// Formato dos registros guardados na NVS: cabeçalho (magic, versão, tamanho), os dados e o CRC
// de tudo. Na leitura, magic, versão, tamanho e CRC precisam bater; senão o registro é ignorado e
// a placa usa o padrão de fábrica daquele registro (configuracao.cpp, contas.cpp).
//
// Mudou o formato de uma struct gravada? Suba a versão dela. Como ainda não há placas em campo,
// não há migração: a placa volta ao padrão daquele registro (ver README, Compatibilidade).
//
// Sem dependência do ESP32: testado no PC (test/test_registros).
#include <stddef.h>
#include <stdint.h>

struct CabecalhoRegistro {
  uint32_t magic;
  uint16_t versao;
  uint16_t tamanho;  // tamanho dos dados, sem cabeçalho e CRC
};

constexpr size_t TAM_EXTRA_REGISTRO = sizeof(CabecalhoRegistro) + sizeof(uint32_t);

// Monta o registro em 'saida' (precisa de n + TAM_EXTRA_REGISTRO bytes). Devolve o tamanho, ou 0.
size_t montarRegistro(uint32_t magic, uint16_t versao, const void* dados, size_t n, uint8_t* saida,
                      size_t capacidade);

// Confere o registro lido e copia os dados para 'dados' (com 'n' bytes). False se não bater.
bool abrirRegistro(uint32_t magic, uint16_t versao, const uint8_t* bloco, size_t tamanhoBloco, void* dados,
                   size_t n);
