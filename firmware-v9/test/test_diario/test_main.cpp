// Testes do diário de eventos na flash (diario.cpp), com uma flash de mentira na memória do PC que
// se comporta como a de verdade: gravar só muda bits de 1 para 0, e apagar é por setor de 4 KiB.
//   No PC (precisa de gcc):  pio test -e testes_pc

#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <unity.h>
#include <vector>
#include "diario.h"

namespace {

class FlashFalsa : public MemoriaDiario {
 public:
  explicit FlashFalsa(size_t setores) : dados(setores * TAM_SETOR_DIARIO, 0xFF) {}
  size_t tamanho() const override { return dados.size(); }
  bool ler(size_t e, void* d, size_t n) override {
    if (e + n > dados.size()) return false;
    memcpy(d, dados.data() + e, n);
    return true;
  }
  bool gravar(size_t e, const void* d, size_t n) override {
    if (falhar || e + n > dados.size()) return false;
    const uint8_t* b = static_cast<const uint8_t*>(d);
    size_t ate = falharNoMeio ? n / 2 : n;  // queda no meio da gravação: metade foi, metade não
    for (size_t i = 0; i < ate; i++) dados[e + i] &= b[i];
    return !falharNoMeio;
  }
  bool apagarSetor(size_t e) override {
    if (falhar || e % TAM_SETOR_DIARIO || e + TAM_SETOR_DIARIO > dados.size()) return false;
    apagados++;
    memset(dados.data() + e, 0xFF, TAM_SETOR_DIARIO);
    return true;
  }
  std::vector<uint8_t> dados;
  bool falhar = false;
  bool falharNoMeio = false;
  int apagados = 0;
};

constexpr size_t POR_SETOR = TAM_SETOR_DIARIO / sizeof(RegistroDiario);

RegistroDiario evento(const char* texto, uint16_t boot = 1) {
  RegistroDiario r;
  memset(&r, 0, sizeof(r));
  r.boot = boot;
  r.tempo = 42;
  strncpy(r.texto, texto, sizeof(r.texto) - 1);
  return r;
}

void gravarVarios(Diario& d, int quantos, uint16_t boot = 1) {
  char texto[32];
  for (int i = 0; i < quantos; i++) {
    snprintf(texto, sizeof(texto), "evento %d", i + 1);
    TEST_ASSERT_TRUE(d.gravar(evento(texto, boot)));
  }
}

RegistroDiario lidos[200];

}  // namespace

void setUp() {}
void tearDown() {}

void test_memoria_pequena_demais_nao_serve() {
  FlashFalsa f(1);
  Diario d;
  TEST_ASSERT_FALSE(d.iniciar(&f));
  TEST_ASSERT_FALSE(d.pronto());
  TEST_ASSERT_FALSE(d.iniciar(nullptr));
}

void test_flash_nova_comeca_vazia() {
  FlashFalsa f(4);
  Diario d;
  TEST_ASSERT_TRUE(d.iniciar(&f));
  TEST_ASSERT_EQUAL(1, d.boot());
  TEST_ASSERT_EQUAL(1, d.proximoSeq());
  TEST_ASSERT_EQUAL(4 * POR_SETOR, d.capacidade());
  TEST_ASSERT_EQUAL(0, d.lerAntes(0, lidos, 10));
}

void test_le_do_mais_novo_para_o_mais_velho() {
  FlashFalsa f(4);
  Diario d;
  d.iniciar(&f);
  gravarVarios(d, 3);
  TEST_ASSERT_EQUAL(3, d.lerAntes(0, lidos, 10));
  TEST_ASSERT_EQUAL(3, lidos[0].seq);
  TEST_ASSERT_EQUAL_STRING("evento 3", lidos[0].texto);
  TEST_ASSERT_EQUAL(1, lidos[2].seq);
  TEST_ASSERT_EQUAL_STRING("evento 1", lidos[2].texto);
}

void test_paginas_com_antes() {
  FlashFalsa f(4);
  Diario d;
  d.iniciar(&f);
  gravarVarios(d, 10);
  TEST_ASSERT_EQUAL(4, d.lerAntes(0, lidos, 4));
  TEST_ASSERT_EQUAL(7, lidos[3].seq);
  TEST_ASSERT_EQUAL(4, d.lerAntes(7, lidos, 4));
  TEST_ASSERT_EQUAL(6, lidos[0].seq);
  TEST_ASSERT_EQUAL(3, lidos[3].seq);
  TEST_ASSERT_EQUAL(2, d.lerAntes(3, lidos, 4));
  TEST_ASSERT_EQUAL(1, lidos[1].seq);
}

// Ao ligar de novo, acha o último registro sozinho e continua a sequência, com o boot seguinte.
void test_religar_continua_de_onde_parou() {
  FlashFalsa f(4);
  {
    Diario d;
    d.iniciar(&f);
    gravarVarios(d, 5, 1);
  }
  Diario d;
  TEST_ASSERT_TRUE(d.iniciar(&f));
  TEST_ASSERT_EQUAL(2, d.boot());
  TEST_ASSERT_EQUAL(6, d.proximoSeq());
  TEST_ASSERT_TRUE(d.gravar(evento("depois de religar", d.boot())));
  TEST_ASSERT_EQUAL(6, d.lerAntes(0, lidos, 10));
  TEST_ASSERT_EQUAL(6, lidos[0].seq);
  TEST_ASSERT_EQUAL(2, lidos[0].boot);
  TEST_ASSERT_EQUAL(5, lidos[1].seq);
}

// Cheio, volta ao começo: apaga um setor por vez e guarda sempre os mais novos, em sequência.
void test_da_a_volta_e_guarda_os_mais_novos() {
  FlashFalsa f(3);  // 96 lugares
  Diario d;
  d.iniciar(&f);
  gravarVarios(d, 200);
  size_t n = d.lerAntes(0, lidos, 200);
  TEST_ASSERT_TRUE(n >= 2 * POR_SETOR);
  TEST_ASSERT_TRUE(n <= 3 * POR_SETOR);
  TEST_ASSERT_EQUAL(200, lidos[0].seq);
  for (size_t i = 1; i < n; i++) TEST_ASSERT_EQUAL(lidos[i - 1].seq - 1, lidos[i].seq);
  // E continua certo depois de religar no meio da volta.
  Diario outro;
  outro.iniciar(&f);
  TEST_ASSERT_EQUAL(201, outro.proximoSeq());
  TEST_ASSERT_EQUAL(n, outro.lerAntes(0, lidos, 200));
}

// O desgaste se espalha: cada setor só é apagado quando a gravação chega nele.
void test_apaga_um_setor_por_vez() {
  FlashFalsa f(4);
  Diario d;
  d.iniciar(&f);
  gravarVarios(d, static_cast<int>(POR_SETOR));
  TEST_ASSERT_EQUAL(1, f.apagados);
  gravarVarios(d, 1);
  TEST_ASSERT_EQUAL(2, f.apagados);
}

// Queda de energia no meio de uma gravação: o registro pela metade é ignorado, e o próximo vai
// para um lugar apagado (a flash não grava por cima).
void test_gravacao_interrompida_e_ignorada() {
  FlashFalsa f(4);
  {
    Diario d;
    d.iniciar(&f);
    gravarVarios(d, 5);
  }
  RegistroDiario meio = evento("pela metade");
  meio.seq = 6;
  f.gravar(5 * sizeof(RegistroDiario), &meio, 40);  // só os primeiros 40 bytes chegaram à flash
  Diario d;
  d.iniciar(&f);
  TEST_ASSERT_EQUAL(5, d.lerAntes(0, lidos, 10));
  TEST_ASSERT_TRUE(d.gravar(evento("depois da queda")));
  TEST_ASSERT_EQUAL(6, d.lerAntes(0, lidos, 10));
  TEST_ASSERT_EQUAL_STRING("depois da queda", lidos[0].texto);
  TEST_ASSERT_EQUAL(5, lidos[1].seq);
}

void test_registro_estragado_e_ignorado() {
  FlashFalsa f(4);
  Diario d;
  d.iniciar(&f);
  gravarVarios(d, 3);
  f.dados[1 * sizeof(RegistroDiario) + offsetof(RegistroDiario, texto) + 2] = 0x00;  // estraga o texto do evento 2
  TEST_ASSERT_EQUAL(2, d.lerAntes(0, lidos, 10));
  TEST_ASSERT_EQUAL(3, lidos[0].seq);
  TEST_ASSERT_EQUAL(1, lidos[1].seq);
}

void test_texto_comprido_e_cortado_com_fim() {
  FlashFalsa f(4);
  Diario d;
  d.iniciar(&f);
  RegistroDiario r;
  memset(&r, 'x', sizeof(r));  // nem o texto nem o resto têm zero
  r.boot = 1;
  TEST_ASSERT_TRUE(d.gravar(r));
  TEST_ASSERT_EQUAL(1, d.lerAntes(0, lidos, 10));
  TEST_ASSERT_EQUAL(TAM_TEXTO_DIARIO - 1, strlen(lidos[0].texto));
}

// Limpar apaga tudo, mas a sequência continua: um registro de antes nunca passa por novo.
void test_limpar_apaga_e_a_sequencia_continua() {
  FlashFalsa f(4);
  Diario d;
  d.iniciar(&f);
  gravarVarios(d, 10);
  TEST_ASSERT_TRUE(d.limpar());
  TEST_ASSERT_EQUAL(0, d.lerAntes(0, lidos, 10));
  TEST_ASSERT_TRUE(d.gravar(evento("depois de limpar")));
  TEST_ASSERT_EQUAL(1, d.lerAntes(0, lidos, 10));
  TEST_ASSERT_EQUAL(11, lidos[0].seq);
}

void test_falha_da_flash_e_avisada() {
  FlashFalsa f(4);
  Diario d;
  d.iniciar(&f);
  f.falhar = true;
  TEST_ASSERT_FALSE(d.gravar(evento("não vai")));
  f.falhar = false;
  TEST_ASSERT_TRUE(d.gravar(evento("agora vai")));
  TEST_ASSERT_EQUAL(1, d.lerAntes(0, lidos, 10));
  TEST_ASSERT_EQUAL_STRING("agora vai", lidos[0].texto);
}

// Uma gravação que falha no meio deixa o lugar sujo. A próxima vai para o lugar seguinte: gravar
// por cima do lugar sujo daria um registro com CRC errado, perdido sem aviso.
void test_gravacao_que_falha_no_meio_nao_reaproveita_o_lugar() {
  FlashFalsa f(4);
  Diario d;
  d.iniciar(&f);
  TEST_ASSERT_TRUE(d.gravar(evento("primeiro")));
  f.falharNoMeio = true;
  TEST_ASSERT_FALSE(d.gravar(evento("cortado no meio")));
  f.falharNoMeio = false;
  TEST_ASSERT_TRUE(d.gravar(evento("depois da falha")));
  TEST_ASSERT_EQUAL(2, d.lerAntes(0, lidos, 10));
  TEST_ASSERT_EQUAL_STRING("depois da falha", lidos[0].texto);
  TEST_ASSERT_EQUAL_STRING("primeiro", lidos[1].texto);
  // E continua assim depois de religar.
  Diario religado;
  religado.iniciar(&f);
  TEST_ASSERT_EQUAL(2, religado.lerAntes(0, lidos, 10));
  TEST_ASSERT_TRUE(religado.gravar(evento("depois de religar")));
  TEST_ASSERT_EQUAL(3, religado.lerAntes(0, lidos, 10));
}

static int rodarTestes() {
  UNITY_BEGIN();
  RUN_TEST(test_memoria_pequena_demais_nao_serve);
  RUN_TEST(test_flash_nova_comeca_vazia);
  RUN_TEST(test_le_do_mais_novo_para_o_mais_velho);
  RUN_TEST(test_paginas_com_antes);
  RUN_TEST(test_religar_continua_de_onde_parou);
  RUN_TEST(test_da_a_volta_e_guarda_os_mais_novos);
  RUN_TEST(test_apaga_um_setor_por_vez);
  RUN_TEST(test_gravacao_interrompida_e_ignorada);
  RUN_TEST(test_registro_estragado_e_ignorado);
  RUN_TEST(test_texto_comprido_e_cortado_com_fim);
  RUN_TEST(test_limpar_apaga_e_a_sequencia_continua);
  RUN_TEST(test_falha_da_flash_e_avisada);
  RUN_TEST(test_gravacao_que_falha_no_meio_nao_reaproveita_o_lugar);
  return UNITY_END();
}

int main() { return rodarTestes(); }
