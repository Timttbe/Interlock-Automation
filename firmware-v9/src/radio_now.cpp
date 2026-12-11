#include "radio_now.h"
#include <atomic>
#include <esp_now.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include "rede_wifi.h"
#include "registro.h"

namespace {

constexpr unsigned long VALIDADE_MS = 250;
constexpr unsigned long PRAZO_CALLBACK_MS = 250;  // um broadcast confirma em poucos ms; sobra a sondagem de 120 ms
constexpr unsigned long AVISO_MS = 3600000UL;  // avisos repetidos: um por hora (o registro guarda ~1000 eventos)
constexpr unsigned long TENTATIVA_MS = 5000;
constexpr unsigned PROFUNDIDADE = 12;
constexpr uint8_t BROADCAST_NOW[] = {255, 255, 255, 255, 255, 255};

struct Quadro {
  unsigned long em;
  uint16_t n;
  uint8_t canal;
  char dados[TAM_ESP_NOW];
};
StaticQueue_t ctrlRx, ctrlTx;
uint8_t memRx[PROFUNDIDADE * sizeof(Quadro)], memTx[PROFUNDIDADE * sizeof(Quadro)];
QueueHandle_t rx = nullptr, tx = nullptr;
std::atomic<bool> enviando{false};
std::atomic<uint32_t> perdasNow{0};
bool ativoNow = false;
bool tentouNow = false;
unsigned long tentativaNow = 0, envioNow = 0, avisoNow = 0, perdasAvisadasEm = 0;
bool avisouNow = false, iniciouNow = false, avisouPerdas = false;

void recebeuNow(const esp_now_recv_info_t* info, const uint8_t* dados, int n) {
  if (!info || !info->rx_ctrl || n <= 0 || n > static_cast<int>(TAM_ESP_NOW)) return;
  if (n < 5 || memcmp(dados, "ITL1|", 5) != 0) return;  // ESP-NOW de outros aparelhos: nem entra na fila
  Quadro q;
  q.em = millis();
  q.n = n;
  q.canal = info->rx_ctrl->channel;
  memcpy(q.dados, dados, n);
  if (xQueueSend(rx, &q, 0) != pdTRUE) ++perdasNow;
}

void enviouNow(const esp_now_send_info_t*, esp_now_send_status_t status) {
  if (status != ESP_NOW_SEND_SUCCESS) ++perdasNow;
  enviando = false;
}

void pararNow() {
  esp_now_deinit();
  ativoNow = false;
  enviando = false;
  xQueueReset(rx);
  xQueueReset(tx);
}

void iniciarNow(unsigned long agora) {
  tentouNow = true;
  tentativaNow = agora;
  if (!rx) {
    rx = xQueueCreateStatic(PROFUNDIDADE, sizeof(Quadro), memRx, &ctrlRx);
    tx = xQueueCreateStatic(PROFUNDIDADE, sizeof(Quadro), memTx, &ctrlTx);
  }
  esp_err_t erro = esp_now_init();
  if (erro == ESP_OK) {
    esp_now_peer_info_t par = {};
    memcpy(par.peer_addr, BROADCAST_NOW, sizeof(BROADCAST_NOW));
    par.ifidx = WIFI_IF_STA;
    par.channel = 0;  // canal atual da interface STA, inclusive em AP+STA
    erro = esp_now_add_peer(&par);
    if (erro == ESP_OK) erro = esp_now_register_send_cb(enviouNow);
    if (erro == ESP_OK) erro = esp_now_register_recv_cb(recebeuNow);
    if (erro != ESP_OK) pararNow();
  }
  ativoNow = erro == ESP_OK;
  if (ativoNow) {
    if (!iniciouNow || avisouNow) registrar("ESP-NOW iniciado");  // o reinício depois de um envio sem confirmação, não
    iniciouNow = true;
    avisouNow = false;
  } else if (!avisouNow || agora - avisoNow >= AVISO_MS) {
    avisouNow = true;
    avisoNow = agora;
    registrar("ESP-NOW indisponível (%s); tenta de novo a cada 5 s", esp_err_to_name(erro));
  }
}

}  // namespace

bool espNowAtivo() { return ativoNow; }

void atualizarEspNow(unsigned long agora) {
  wifi_mode_t modo;
  if (esp_wifi_get_mode(&modo) != ESP_OK || (modo != WIFI_MODE_STA && modo != WIFI_MODE_APSTA)) {
    if (ativoNow) pararNow();
    return;
  }
  if (!ativoNow) {
    if (!tentouNow || agora - tentativaNow >= TENTATIVA_MS) iniciarNow(agora);
    return;
  }
  // Um quadro velho na fila (laço parado mais de 250 ms) é comum com a página aberta: soma e avisa por hora.
  // Algumas perdas por hora com a página aberta são o normal: só avisa a partir de 100 (o registro guarda
  // uns 1000 eventos).
  if (perdasNow.load() >= 100 && (!avisouPerdas || agora - perdasAvisadasEm >= AVISO_MS)) {
    avisouPerdas = true;
    perdasAvisadasEm = agora;
    registrar("ESP-NOW: %lu quadros perdidos localmente", static_cast<unsigned long>(perdasNow.exchange(0)));
  }
  if (enviando) {
    if (agora - envioNow < PRAZO_CALLBACK_MS) return;
    ++perdasNow;
    pararNow();
    tentouNow = false;  // reinicia já na próxima volta: 5 s sem ESP-NOW passaria do "sem comunicação"
    return;
  }

  if (!wifiCanalDisponivel()) return;
  Quadro q;
  while (xQueueReceive(tx, &q, 0) == pdTRUE) {
    if (q.canal != wifiCanal() || millis() - q.em >= VALIDADE_MS) {
      ++perdasNow;
      continue;
    }
    envioNow = agora;
    enviando = true;
    esp_err_t erro = esp_now_send(BROADCAST_NOW, reinterpret_cast<const uint8_t*>(q.dados), q.n);
    if (erro != ESP_OK) {
      enviando = false;
      ++perdasNow;
      if (erro == ESP_ERR_ESPNOW_NOT_INIT) {
        pararNow();
        tentativaNow = agora;
      }
    }
    return;
  }
}

void enviarEspNow(const char* dados, size_t n) {
  if (!ativoNow || n == 0) return;
  if (n > TAM_ESP_NOW) {  // o estado da porta tem uns 242 bytes no pior caso: um campo a mais pode passar
    static bool avisou = false;
    if (!avisou) registrar("ERRO: mensagem de %u bytes não cabe no ESP-NOW (%u)", unsigned(n), unsigned(TAM_ESP_NOW));
    avisou = true;
    ++perdasNow;
    return;
  }
  Quadro q;
  q.em = millis();
  q.n = n;
  q.canal = wifiCanal();
  memcpy(q.dados, dados, n);
  if (xQueueSend(tx, &q, 0) != pdTRUE) ++perdasNow;
}

int receberEspNow(char* dados) {
  Quadro q;
  if (!ativoNow || xQueueReceive(rx, &q, 0) != pdTRUE) return 0;
  // Negativo: consumiu um quadro vencido; ainda pode haver outros na fila.
  if (q.canal != wifiCanal() || millis() - q.em >= VALIDADE_MS) return -1;
  memcpy(dados, q.dados, q.n);
  return q.n;
}
