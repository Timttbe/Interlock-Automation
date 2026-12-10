#include "registro.h"
#include <Arduino.h>
#include <stdarg.h>
#include <time.h>
#include "diario.h"
#include "json.h"

// A memória do diário: a partição "logs" no ESP32 (diario_esp32.cpp) ou um vetor no simulador.
MemoriaDiario* abrirMemoriaDoDiario();

namespace {

constexpr uint8_t QUANTIDADE_RAM = 32;  // o que a página mostra sem ler a flash
constexpr uint8_t FILA = 16;            // eventos esperando para ir para a flash
constexpr uint8_t LOTE = 4;             // no máximo isso por volta do loop
constexpr unsigned long ESPERA_LOTE_MS = 1000;
constexpr unsigned long NOVA_TENTATIVA_MS = 60000;
constexpr time_t HORA_VALIDA = 1700000000;  // antes disso o relógio ainda não foi acertado pela internet

struct Evento {
  unsigned long ms;
  time_t hora;          // 0 = relógio ainda não acertado
  uint8_t repeticoes;
  char texto[TAM_TEXTO_DIARIO];
};

Evento eventos[QUANTIDADE_RAM];
uint8_t proximo = 0;
uint8_t total = 0;

RegistroDiario fila[FILA];
uint8_t naFila = 0;
unsigned long primeiroNaFilaEm = 0;
uint32_t perdidos = 0;        // não couberam na fila e ainda não foram avisados no diário
uint32_t perdidosTotal = 0;

Diario diario;
bool semDiario = false;  // a partição não existe: nada vai para a flash
bool falhou = false;
unsigned long falhouEm = 0;

// Se o texto foi cortado no meio de uma letra acentuada (UTF-8 de 2 ou mais bytes), tira o pedaço.
void cortarLetraPelaMetade(char* texto) {
  size_t n = strlen(texto);
  size_t i = n;
  while (i > 0 && (static_cast<uint8_t>(texto[i - 1]) & 0xC0) == 0x80) i--;  // bytes de continuação
  if (i == 0) return;
  uint8_t inicio = static_cast<uint8_t>(texto[i - 1]);
  if (inicio < 0xC0) return;  // último caractere é ASCII: nada cortado
  size_t esperado = inicio >= 0xF0 ? 4 : inicio >= 0xE0 ? 3 : 2;
  if (n - (i - 1) < esperado) texto[i - 1] = 0;
}

void preencherTempo(RegistroDiario& r, unsigned long ms, time_t hora) {
  if (hora) {
    r.flags |= DIARIO_HORA_REAL;
    r.tempo = static_cast<uint32_t>(hora);
  } else {
    r.tempo = ms / 1000;
  }
}

void enfileirar(const char* texto, unsigned long ms, time_t hora) {
  if (semDiario) return;
  if (naFila && strcmp(fila[naFila - 1].texto, texto) == 0) {
    if (fila[naFila - 1].repeticoes < 255) fila[naFila - 1].repeticoes++;
    return;
  }
  if (naFila >= FILA) {
    perdidos++;
    perdidosTotal++;
    return;
  }
  RegistroDiario& r = fila[naFila++];
  memset(&r, 0, sizeof(r));
  r.boot = diario.boot();
  preencherTempo(r, ms, hora);
  strlcpy(r.texto, texto, sizeof(r.texto));
  if (naFila == 1) primeiroNaFilaEm = ms;
}

bool gravarNaFlash(const RegistroDiario& r) {
  if (diario.gravar(r)) return true;
  falhou = true;
  falhouEm = millis();
  Serial.println("[registro] ERRO: a flash do diário falhou; seguindo só com a RAM");
  return false;
}

}  // namespace

void registrar(const char* formato, ...) {
  char texto[TAM_TEXTO_DIARIO];
  va_list args;
  va_start(args, formato);
  int n = vsnprintf(texto, sizeof(texto), formato, args);
  va_end(args);
  if (n >= static_cast<int>(sizeof(texto))) cortarLetraPelaMetade(texto);
  unsigned long ms = millis();
  time_t agora = time(nullptr);
  time_t hora = agora > HORA_VALIDA ? agora : 0;
  Serial.printf("[%8.1f] %s\n", ms / 1000.0, texto);

  uint8_t ultimo = (proximo + QUANTIDADE_RAM - 1) % QUANTIDADE_RAM;
  if (total && strcmp(eventos[ultimo].texto, texto) == 0) {
    Evento& e = eventos[ultimo];
    if (e.repeticoes < 255) e.repeticoes++;
    e.ms = ms;
    e.hora = hora;
  } else {
    Evento& e = eventos[proximo];
    e.ms = ms;
    e.hora = hora;
    e.repeticoes = 0;
    strlcpy(e.texto, texto, sizeof(e.texto));
    proximo = (proximo + 1) % QUANTIDADE_RAM;
    if (total < QUANTIDADE_RAM) total++;
  }
  enfileirar(texto, ms, hora);
}

void iniciarRegistro() {
  if (!diario.iniciar(abrirMemoriaDoDiario())) {
    semDiario = true;
    naFila = 0;
    Serial.println("[registro] sem a partição \"logs\": o registro fica só na RAM");
    return;
  }
  // Os eventos que entraram na fila antes do diário abrir ganham o número deste boot.
  for (uint8_t i = 0; i < naFila; i++) fila[i].boot = diario.boot();
}

namespace {

// Descarrega até LOTE eventos da fila na flash.
void descarregarFila(unsigned long agora) {
  if (perdidos) {
    RegistroDiario aviso;
    memset(&aviso, 0, sizeof(aviso));
    aviso.boot = diario.boot();
    time_t t = time(nullptr);
    preencherTempo(aviso, agora, t > HORA_VALIDA ? t : 0);
    snprintf(aviso.texto, sizeof(aviso.texto), "%lu eventos não foram para a flash (fila cheia)",
             static_cast<unsigned long>(perdidos));
    if (!gravarNaFlash(aviso)) return;
    perdidos = 0;
  }
  uint8_t gravados = 0;
  while (gravados < naFila && gravados < LOTE) {
    if (!gravarNaFlash(fila[gravados])) break;
    gravados++;
  }
  if (gravados) {
    memmove(fila, fila + gravados, sizeof(RegistroDiario) * (naFila - gravados));
    naFila -= gravados;
    primeiroNaFilaEm = agora;
  }
}

}  // namespace

void atualizarRegistro(unsigned long agora) {
  if (!diario.pronto() || naFila == 0) return;
  if (falhou) {
    if (agora - falhouEm < NOVA_TENTATIVA_MS) return;
    falhou = false;
  }
  if (naFila < FILA / 2 && agora - primeiroNaFilaEm < ESPERA_LOTE_MS) return;
  descarregarFila(agora);
}

void descarregarRegistro() {
  // A fila inteira, LOTE por vez; se a flash parar de aceitar, desiste (o reinício não pode esperar).
  while (diario.pronto() && naFila) {
    uint8_t antes = naFila;
    descarregarFila(millis());
    if (naFila >= antes) break;
  }
}

uint16_t numeroDoBoot() { return diario.boot(); }

void registroJson(JsonEscritor& j) {
  unsigned long agoraMs = millis();
  time_t agora = time(nullptr);
  bool horaValida = agora > HORA_VALIDA;
  for (uint8_t k = 0; k < total; k++) {
    const Evento& e = eventos[(proximo + QUANTIDADE_RAM - 1 - k) % QUANTIDADE_RAM];
    unsigned long ha = (agoraMs - e.ms) / 1000;
    // Eventos de antes do relógio ser acertado: calcula a hora pelo tempo que passou.
    time_t hora = e.hora ? e.hora : horaValida ? agora - static_cast<time_t>(ha) : 0;
    j.abrirObjeto();
    j.numeroU("ha", ha);
    j.numeroU("hora", static_cast<unsigned long>(hora));
    j.numero("rep", e.repeticoes);
    j.texto("m", e.texto);
    j.fecharObjeto();
  }
}

void historicoJson(JsonEscritor& j, uint32_t antes, uint8_t max) {
  static RegistroDiario lidos[25];  // fora da pilha: 3,2 KB
  if (max > 25) max = 25;
  size_t n = diario.lerAntes(antes, lidos, max);
  for (size_t i = 0; i < n; i++) {
    const RegistroDiario& r = lidos[i];
    j.abrirObjeto();
    j.numeroU("seq", r.seq);
    j.numero("boot", r.boot);
    j.logico("horaReal", r.flags & DIARIO_HORA_REAL);
    j.numeroU("t", r.tempo);
    j.numero("rep", r.repeticoes);
    j.texto("m", r.texto);
    j.fecharObjeto();
  }
}

void diarioJson(JsonEscritor& j) {
  j.abrirObjeto("diario");
  j.logico("pronto", diario.pronto());
  j.logico("falhou", falhou);
  j.numeroU("capacidade", diario.capacidade());
  j.numeroU("proximo", diario.proximoSeq());
  j.numero("boot", diario.boot());
  j.numeroU("perdidos", perdidosTotal);
  j.fecharObjeto();
}

bool limparHistorico(const char* quem) {
  bool ok = diario.limpar();
  naFila = 0;
  perdidos = 0;
  registrar("Diário de eventos apagado pela página (%s)", quem);
  if (ok && diario.pronto()) descarregarFila(millis());
  return ok;
}
