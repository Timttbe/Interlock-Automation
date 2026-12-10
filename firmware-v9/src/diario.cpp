#include "diario.h"
#include <string.h>
#include "crc32.h"

namespace {

constexpr size_t TAM_REG = sizeof(RegistroDiario);
constexpr size_t POR_SETOR = TAM_SETOR_DIARIO / TAM_REG;

uint32_t crcDe(const RegistroDiario& r) { return crc32(&r, offsetof(RegistroDiario, crc)); }

}  // namespace

bool Diario::valido(const RegistroDiario& r) {
  return r.seq != 0 && r.seq != 0xFFFFFFFFu && r.texto[TAM_TEXTO_DIARIO - 1] == 0 && r.crc == crcDe(r);
}

bool Diario::slotApagado(size_t slot) {
  uint8_t buf[TAM_REG];
  if (!memoria_->ler(slot * TAM_REG, buf, TAM_REG)) return false;
  for (uint8_t b : buf) {
    if (b != 0xFF) return false;
  }
  return true;
}

bool Diario::iniciar(MemoriaDiario* memoria) {
  memoria_ = nullptr;
  if (!memoria || memoria->tamanho() < 2 * TAM_SETOR_DIARIO) return false;
  memoria_ = memoria;
  slots_ = (memoria->tamanho() / TAM_SETOR_DIARIO) * POR_SETOR;

  uint32_t maiorSeq = 0;
  uint16_t maiorBoot = 0;
  temUltimo_ = false;
  for (size_t s = 0; s < slots_; s++) {
    RegistroDiario r;
    if (!memoria_->ler(s * TAM_REG, &r, TAM_REG) || !valido(r)) continue;
    if (r.boot > maiorBoot) maiorBoot = r.boot;
    if (r.seq > maiorSeq) {
      maiorSeq = r.seq;
      ultimo_ = s;
      temUltimo_ = true;
    }
  }
  proximoSeq_ = maiorSeq + 1;
  boot_ = maiorBoot == 0xFFFF ? 1 : maiorBoot + 1;
  proximo_ = temUltimo_ ? (ultimo_ + 1) % slots_ : 0;

  // Uma gravação interrompida pode ter deixado lixo no próximo lugar (a flash só grava em cima de
  // área apagada). Pula até um lugar apagado no mesmo setor; se não houver, vai para o começo do
  // próximo setor, que é apagado antes de gravar.
  if (proximo_ % POR_SETOR != 0) {
    while (proximo_ % POR_SETOR != 0 && !slotApagado(proximo_)) proximo_ = (proximo_ + 1) % slots_;
  }
  return true;
}

bool Diario::gravar(RegistroDiario r) {
  if (!memoria_) return false;
  if (proximo_ % POR_SETOR == 0 && !memoria_->apagarSetor(proximo_ * TAM_REG)) return false;
  r.seq = proximoSeq_;
  r.texto[TAM_TEXTO_DIARIO - 1] = 0;
  r.crc = crcDe(r);
  if (!memoria_->gravar(proximo_ * TAM_REG, &r, TAM_REG)) {
    // A gravação pode ter mudado parte do lugar, e a flash só grava em cima de área apagada: a
    // próxima tentativa vai para o lugar seguinte. O que ficou pela metade tem CRC errado e é ignorado.
    proximo_ = (proximo_ + 1) % slots_;
    return false;
  }
  ultimo_ = proximo_;
  temUltimo_ = true;
  proximo_ = (proximo_ + 1) % slots_;
  proximoSeq_++;
  return true;
}

size_t Diario::lerAntes(uint32_t antes, RegistroDiario* saida, size_t max) {
  if (!memoria_ || !temUltimo_ || max == 0) return 0;
  size_t n = 0;
  uint32_t anterior = 0xFFFFFFFFu;  // a sequência tem que cair a cada passo para trás
  size_t s = ultimo_;
  for (size_t passo = 0; passo < slots_ && n < max; passo++) {
    RegistroDiario r;
    if (memoria_->ler(s * TAM_REG, &r, TAM_REG) && valido(r) && r.seq < anterior) {
      anterior = r.seq;
      if (antes == 0 || r.seq < antes) saida[n++] = r;
    }
    s = s == 0 ? slots_ - 1 : s - 1;
  }
  return n;
}

bool Diario::limpar() {
  if (!memoria_) return false;
  bool ok = true;
  for (size_t e = 0; e < slots_ * TAM_REG; e += TAM_SETOR_DIARIO) ok = memoria_->apagarSetor(e) && ok;
  proximo_ = 0;
  temUltimo_ = false;
  // A sequência continua crescendo: um registro de antes nunca se confunde com um novo.
  return ok;
}
