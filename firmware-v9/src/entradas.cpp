#include "entradas.h"
#include <driver/gpio.h>
#include "config.h"
#include "registro.h"

void avisarSePresa(Entrada& e, const char* nome, unsigned long agora) {
  bool presa = e.ativa() && agora - e.mudouEm() >= ENTRADA_TRAVADA_MS;
  if (presa == e.presaAvisada) return;
  e.presaAvisada = presa;
  if (presa) registrar("ATENÇÃO: \"%s\" acionado há mais de %d s (fio em curto ou leitor travado?)", nome, ENTRADA_TRAVADA_MS / 1000);
  else registrar("\"%s\" voltou ao normal", nome);
}

void Entrada::iniciar() {
  pinMode(pino_, INPUT_PULLUP);
  delayMicroseconds(50);  // tempo do pull-up carregar a fiação antes da primeira leitura
  ativa_ = leituraAtiva_ = digitalRead(pino_) == nivelAtivo_;
  leituraMudouEm_ = mudouEm_ = millis();
}

bool Entrada::atualizar(unsigned long agora) {
  bool leitura = digitalRead(pino_) == nivelAtivo_;
  if (leitura != leituraAtiva_) {
    leituraAtiva_ = leitura;
    leituraMudouEm_ = agora;
  }
  if (leituraAtiva_ == ativa_ || agora - leituraMudouEm_ < debounceMs_) return false;
  ativa_ = leituraAtiva_;
  mudouEm_ = agora;
  if (ativa_) acionamentos_++;
  return true;
}

void Saida::iniciar() {
  if (pino_ < 0) return;
  // O nível de desligado vai para o pino antes de ele virar saída: o relé não dá pulso. Pelo
  // gpio_set_level, porque o digitalWrite do Arduino 3.x não escreve num pino antes do pinMode.
  gpio_set_level(static_cast<gpio_num_t>(pino_), nivelDesligado());
  pinMode(pino_, OUTPUT);
  ligar(false);
}

void Saida::cortar() const {
  if (pino_ >= 0) gpio_set_level(static_cast<gpio_num_t>(pino_), nivelDesligado());
}

void Saida::ligar(bool ligada) {
  ligada_ = ligada;
  if (pino_ < 0) return;
  digitalWrite(pino_, ligada ? nivelAtivo_ : nivelDesligado());
}
