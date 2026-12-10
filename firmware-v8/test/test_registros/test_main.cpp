// Testes do formato dos registros da NVS (registro_nvs.cpp) e do CRC-32 (crc32.cpp).
//   No PC (precisa de gcc):  pio test -e testes_pc

#include <string.h>
#include <unity.h>
#include "crc32.h"
#include "registro_nvs.h"

namespace {

constexpr uint32_t MAGIC = 0x54455354;  // "TEST"

struct Exemplo {
  uint32_t numero;
  char nome[12];
  bool ligado;
};

Exemplo exemplo() {
  Exemplo e;
  memset(&e, 0, sizeof(e));
  e.numero = 123456;
  strcpy(e.nome, "portaria");
  e.ligado = true;
  return e;
}

uint8_t bloco[sizeof(Exemplo) + TAM_EXTRA_REGISTRO];

size_t montarExemplo() {
  Exemplo e = exemplo();
  return montarRegistro(MAGIC, 1, &e, sizeof(e), bloco, sizeof(bloco));
}

}  // namespace

void setUp() {}
void tearDown() {}

void test_crc32_do_valor_de_referencia() {
  TEST_ASSERT_EQUAL_HEX32(0xCBF43926u, crc32("123456789", 9));  // o valor de conferência do CRC-32
}

void test_crc32_em_partes_da_o_mesmo() {
  TEST_ASSERT_EQUAL_HEX32(crc32("123456789", 9), crc32("6789", 4, crc32("12345", 5)));
}

void test_registro_vai_e_volta() {
  TEST_ASSERT_EQUAL(sizeof(Exemplo) + TAM_EXTRA_REGISTRO, montarExemplo());
  Exemplo lido;
  memset(&lido, 0xAA, sizeof(lido));
  TEST_ASSERT_TRUE(abrirRegistro(MAGIC, 1, bloco, sizeof(bloco), &lido, sizeof(lido)));
  Exemplo e = exemplo();
  TEST_ASSERT_EQUAL_MEMORY(&e, &lido, sizeof(e));
}

void test_magic_errado_e_recusado() {
  montarExemplo();
  Exemplo lido;
  TEST_ASSERT_FALSE(abrirRegistro(MAGIC + 1, 1, bloco, sizeof(bloco), &lido, sizeof(lido)));
}

void test_versao_errada_e_recusada() {
  montarExemplo();
  Exemplo lido;
  TEST_ASSERT_FALSE(abrirRegistro(MAGIC, 2, bloco, sizeof(bloco), &lido, sizeof(lido)));
}

// A struct cresceu num firmware novo: o registro antigo não serve, e a placa usa o padrão.
void test_tamanho_diferente_e_recusado() {
  montarExemplo();
  uint8_t maior[sizeof(Exemplo) + 4];
  TEST_ASSERT_FALSE(abrirRegistro(MAGIC, 1, bloco, sizeof(bloco), maior, sizeof(maior)));
}

void test_bit_trocado_e_recusado() {
  Exemplo lido;
  for (size_t i = 0; i < sizeof(bloco); i++) {
    montarExemplo();
    bloco[i] ^= 0x01;
    TEST_ASSERT_FALSE_MESSAGE(abrirRegistro(MAGIC, 1, bloco, sizeof(bloco), &lido, sizeof(lido)),
                              "um bit trocado em qualquer byte precisa ser percebido");
  }
}

void test_bloco_cortado_e_recusado() {
  montarExemplo();
  Exemplo lido;
  TEST_ASSERT_FALSE(abrirRegistro(MAGIC, 1, bloco, sizeof(bloco) - 1, &lido, sizeof(lido)));
}

void test_nao_monta_sem_espaco() {
  Exemplo e = exemplo();
  TEST_ASSERT_EQUAL(0, montarRegistro(MAGIC, 1, &e, sizeof(e), bloco, sizeof(bloco) - 1));
}

static int rodarTestes() {
  UNITY_BEGIN();
  RUN_TEST(test_crc32_do_valor_de_referencia);
  RUN_TEST(test_crc32_em_partes_da_o_mesmo);
  RUN_TEST(test_registro_vai_e_volta);
  RUN_TEST(test_magic_errado_e_recusado);
  RUN_TEST(test_versao_errada_e_recusada);
  RUN_TEST(test_tamanho_diferente_e_recusado);
  RUN_TEST(test_bit_trocado_e_recusado);
  RUN_TEST(test_bloco_cortado_e_recusado);
  RUN_TEST(test_nao_monta_sem_espaco);
  return UNITY_END();
}

int main() { return rodarTestes(); }
