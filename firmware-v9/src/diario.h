#pragma once
// Diário de eventos numa partição crua da flash (partição "logs", 128 KiB), sem sistema de
// arquivos: um buffer circular de registros de 128 bytes.
//
// - 32 registros por setor de 4 KiB: nenhum registro atravessa dois setores.
// - Cada registro tem número de sequência crescente, número do boot, tempo, texto e CRC. Registro
//   com CRC errado (gravação interrompida pela queda de energia) é ignorado na leitura.
// - Grava sempre no próximo lugar livre. Ao entrar num setor, apaga o setor antes: os 32 registros
//   mais antigos saem. A rotação espalha o desgaste pela partição toda.
// - Ao ligar, varre a partição e acha o maior número de sequência: o próximo lugar é o seguinte.
//   Não precisa guardar ponteiro em nenhum outro lugar.
//
// A memória fica atrás de MemoriaDiario: no ESP32 é a partição; nos testes no PC, um vetor.
// A fila em RAM, o agrupamento de repetições e o texto ficam em registro.cpp.
#include <stddef.h>
#include <stdint.h>

constexpr size_t TAM_SETOR_DIARIO = 4096;
constexpr size_t TAM_TEXTO_DIARIO = 112;  // com o zero do fim

struct RegistroDiario {
  uint32_t seq;         // 1, 2, 3...: nunca se repete (0 = vazio)
  uint16_t boot;        // número do boot em que o evento aconteceu
  uint8_t flags;        // DIARIO_HORA_REAL: 'tempo' é hora UTC; senão, segundos desde o boot
  uint8_t repeticoes;   // quantas vezes a mesma mensagem se repetiu em seguida (0 = uma vez)
  uint32_t tempo;
  char texto[TAM_TEXTO_DIARIO];
  uint32_t crc;
};
constexpr uint8_t DIARIO_HORA_REAL = 0x01;
static_assert(sizeof(RegistroDiario) == 128, "o registro do diário tem 128 bytes");
static_assert(TAM_SETOR_DIARIO % sizeof(RegistroDiario) == 0, "registros inteiros em cada setor");

class MemoriaDiario {
 public:
  virtual ~MemoriaDiario() {}
  virtual size_t tamanho() const = 0;
  virtual bool ler(size_t endereco, void* dados, size_t n) = 0;
  virtual bool gravar(size_t endereco, const void* dados, size_t n) = 0;
  virtual bool apagarSetor(size_t endereco) = 0;  // apaga TAM_SETOR_DIARIO bytes a partir dali
};

class Diario {
 public:
  // Varre a memória. Falso se não há memória utilizável (partição ausente ou pequena demais).
  bool iniciar(MemoriaDiario* memoria);
  bool pronto() const { return memoria_ != nullptr; }
  uint16_t boot() const { return boot_; }        // número deste boot (o maior gravado + 1)
  uint32_t proximoSeq() const { return proximoSeq_; }
  size_t capacidade() const { return slots_; }
  // Grava no próximo lugar (preenche seq e crc). Falso se a memória falhou.
  bool gravar(RegistroDiario r);
  // Copia até 'max' registros com seq menor que 'antes' (0 = os mais novos), do mais novo para o
  // mais velho. Devolve quantos.
  size_t lerAntes(uint32_t antes, RegistroDiario* saida, size_t max);
  bool limpar();  // apaga a partição inteira (só no comando explícito de limpar o diário)

  static bool valido(const RegistroDiario& r);

 private:
  bool slotApagado(size_t slot);
  MemoriaDiario* memoria_ = nullptr;
  size_t slots_ = 0;
  size_t proximo_ = 0;  // próximo slot a gravar
  uint32_t proximoSeq_ = 1;
  uint16_t boot_ = 1;
  bool temUltimo_ = false;
  size_t ultimo_ = 0;  // slot do registro mais novo
};
