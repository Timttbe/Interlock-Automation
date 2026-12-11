#include "sistema.h"
#include <Arduino.h>
#include <esp_attr.h>
#include <esp_ota_ops.h>
#include <esp_task_wdt.h>
#include "config.h"
#include "configuracao.h"
#include "contas.h"
#include "entradas.h"
#include "json.h"
#include "logica.h"
#include "papel.h"
#include "protocolo.h"
#include "rede_wifi.h"
#include "registro.h"

// O Arduino confirma sozinho o firmware novo no boot, a não ser que esta função diga que a
// confirmação fica para depois. Fica: só confirma com a placa estável (atualizarSistema).
bool verifyRollbackLater() { return true; }

namespace {

// Sobrevive a reinícios (não a desligar da energia): conta os boots seguidos por falha.
constexpr uint32_t MAGIC_RTC = 0x49544C38;  // "ITL8"
RTC_NOINIT_ATTR uint32_t rtcMagic;
RTC_NOINIT_ATTR uint32_t rtcBoots;
constexpr unsigned long CONFIRMAR_ATE_MS = 300000;
constexpr unsigned long ESPERA_REINICIO_MAX_MS = 120000;

Saida led(PINO_LED, LED_ATIVO_EM);
Entrada botaoBoot(PINO_BOOT, LOW, DEBOUNCE_MS);
bool redeRestaurada = false;
bool reiniciar = false;
bool apagarAoReiniciar = false;  // padrão de fábrica: apaga de novo na hora (algo pode ter gravado na espera)
unsigned long reiniciarPedidoEm = 0;
bool avisouEsperaReinicio = false;
bool jaIniciou = false;
bool seguro = false;
uint32_t bootsSeguidos = 0;
bool estavel = false;
bool firmwarePendente = false;
unsigned long ultimoDiagnostico = 0;
unsigned long ultimaMedidaMemoria = 0;
bool memoriaBaixa = false;
unsigned long memoriaBaixaDesde = 0;

bool resetPorFalha(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_PANIC:
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:
    case ESP_RST_BROWNOUT:
    case ESP_RST_UNKNOWN: return true;
    default: return false;
  }
}

void conferirFirmwareNovo() {
  const esp_partition_t* rodando = esp_ota_get_running_partition();
  esp_ota_img_states_t estado;
  firmwarePendente = rodando && esp_ota_get_state_partition(rodando, &estado) == ESP_OK &&
                     estado == ESP_OTA_IMG_PENDING_VERIFY;
}

// Rede que confirma um firmware novo, ou nullptr. Sempre com um caminho para um OTA de correção: o Wi-Fi, ou a
// rede própria no ar. Com Wi-Fi configurado e fora (roteador caindo), a rede própria só vale junto com outra
// placa conversando (UDP ou ESP-NOW), que prova o intertravamento: sozinha, ela liga depois de AP_SEM_WIFI_MS
// e confirmaria um firmware que não conecta em nada.
const char* redeConfirma() {
  if (wifiConectado()) return "com o Wi-Fi no ar";
  if (!redePropriaLigada()) return nullptr;
  if (!cfgRede.ssid[0]) return "com a rede própria no ar";
  if (papelDefinido()) {
    for (uint8_t i = 0; i < NUM_PAPEIS; i++) {
      Papel p = static_cast<Papel>(i);
      if (p != meuPapel() && parOnline(p)) return "conversando com outra placa, com a rede própria no ar";
    }
  }
  return nullptr;
}

// Reiniciar (ou voltar o firmware) com a porta liberada a travaria no meio da passagem, e com ela aberta
// a placa ficaria muda alguns segundos com a passagem em curso: espera ela fechar e travar, no máximo
// ESPERA_REINICIO_MAX_MS desde 'desde'.
bool podeReiniciar(unsigned long desde, unsigned long agora) {
  return !portaEmUso() || agora - desde >= ESPERA_REINICIO_MAX_MS;
}

// O que os eventos dos últimos instantes ainda não gravaram vai para a flash antes de reiniciar.
void prepararReinicio() {
  colocarEmEstadoSeguro();
  if (apagarAoReiniciar) {
    apagarConfiguracao();
    apagarContas();
  }
  descarregarRegistro();
  Serial.flush();
}

void ficouEstavel(unsigned long agora) {
  estavel = true;
  rtcBoots = 0;  // o próximo reinício começa a contar do zero; bootsSeguidos fica para a página
  const char* rede = firmwarePendente ? redeConfirma() : nullptr;
  if (rede) {
    if (esp_ota_mark_app_valid_cancel_rollback() == ESP_OK) {
      firmwarePendente = false;
      registrar("Firmware %s confirmado: ficou %lu s estável, %s", FW_VERSAO, agora / 1000, rede);
    }
  }
}

void supervisionarMemoria(unsigned long agora) {
  // getMaxAllocHeap percorre o heap inteiro, travado: a cada volta do laço seriam mil vezes por segundo.
  if (agora - ultimaMedidaMemoria < 1000) return;
  ultimaMedidaMemoria = agora;
  uint32_t maior = ESP.getMaxAllocHeap();
  if (agora - ultimoDiagnostico >= DIAGNOSTICO_MS || ultimoDiagnostico == 0) {
    ultimoDiagnostico = agora;
    Serial.printf("[memória] livre %u, mínimo %u, maior bloco %u, ligada há %lu s\n",
                  static_cast<unsigned>(ESP.getFreeHeap()), static_cast<unsigned>(ESP.getMinFreeHeap()),
                  static_cast<unsigned>(maior), agora / 1000);
  }
  if (maior >= MAIOR_BLOCO_MIN) {
    memoriaBaixa = false;
    return;
  }
  if (!memoriaBaixa) {
    memoriaBaixa = true;
    memoriaBaixaDesde = agora;
    registrar("Memória fragmentada: maior bloco livre %u bytes", static_cast<unsigned>(maior));
  }
  // Reinicia de forma controlada, mas nunca no meio de uma liberação ou com buzzer tocando.
  if (agora - memoriaBaixaDesde >= MEMORIA_BAIXA_MS && !saidaAcionada()) {
    agendarReinicio("memória fragmentada por muito tempo");
  }
}

}  // namespace

void iniciarSistema() {
  esp_reset_reason_t motivo = esp_reset_reason();
  if (rtcMagic != MAGIC_RTC || motivo == ESP_RST_POWERON) {
    rtcMagic = MAGIC_RTC;
    rtcBoots = 0;
  }
  if (resetPorFalha(motivo)) rtcBoots++;
  bootsSeguidos = rtcBoots;
  seguro = bootsSeguidos >= BOOTS_PARA_MODO_SEGURO;
  if (seguro) {
    registrar("MODO SEGURO: %u reinícios seguidos por falha. Comunicação entre as placas desligada; "
              "a página e o OTA continuam no ar",
              static_cast<unsigned>(bootsSeguidos));
  }
  conferirFirmwareNovo();
  if (firmwarePendente) registrar("Firmware novo: será confirmado depois de %u s estável", ESTAVEL_MS / 1000);

  led.iniciar();
  botaoBoot.iniciar();
  // Se o programa travar por WATCHDOG_S segundos, a placa reinicia (e, reiniciando, o relé
  // desliga e a porta trava). O loop avisa o watchdog a cada volta.
  esp_task_wdt_config_t cfg = {};
  cfg.timeout_ms = WATCHDOG_S * 1000;
  cfg.idle_core_mask = 0;
  cfg.trigger_panic = true;
  if (esp_task_wdt_reconfigure(&cfg) != ESP_OK) registrar("ERRO: não consegui configurar o watchdog");
  enableLoopWDT();
}

void atualizarSistema(unsigned long agora) {
  if (!jaIniciou && agora >= INICIANDO_MS) jaIniciou = true;
  if (!estavel && agora >= ESTAVEL_MS) ficouEstavel(agora);
  if (estavel && firmwarePendente && redeConfirma()) ficouEstavel(agora);
  if (firmwarePendente && agora >= CONFIRMAR_ATE_MS && !reiniciar && podeReiniciar(CONFIRMAR_ATE_MS, agora)) {
    registrar("Firmware novo não confirmou a rede em %lu s (nem Wi-Fi, nem outra placa): voltando para o anterior",
              CONFIRMAR_ATE_MS / 1000);
    prepararReinicio();
    esp_err_t erro = esp_ota_mark_app_invalid_rollback_and_reboot();  // só volta daqui se falhar
    // Sem isto tentaria de novo a cada volta do laço, travando a porta e calando o buzzer toda vez.
    firmwarePendente = false;
    registrar("ERRO: não consegui voltar para o firmware anterior (%s): este continua", esp_err_to_name(erro));
  }
  supervisionarMemoria(agora);

  // Botão BOOT: segurar 10 s (até o LED piscar bem rápido) e soltar restaura a rede de fábrica,
  // a senha de fábrica do admin e a da rede própria (o primeiro acesso volta a pedir a troca).
  // O papel da placa, a chave do grupo e as outras contas continuam.
  // Só vale ao soltar, e não se ficar mais de 30 s apertado: em algumas placas o monitor serial
  // consegue segurar o GPIO0 em LOW pelo circuito de gravação automática.
  unsigned long apertadoHa = agora - botaoBoot.mudouEm();
  if (botaoBoot.atualizar(agora)) {
    if (botaoBoot.ativa()) {
      registrar("Botão BOOT apertado: segure 10 s, até o LED piscar rápido, e solte para restaurar a rede");
    } else if (!redeRestaurada && apertadoHa >= RESTAURAR_REDE_MS && apertadoHa <= 3 * RESTAURAR_REDE_MS) {
      bool ok = restaurarRedeDeFabrica();
      if (restaurarSenhaAdmin() && ok) {
        redeRestaurada = true;
        registrar("Botão BOOT: rede de fábrica, senha de fábrica do admin e da rede própria restauradas");
        agendarReinicio("rede restaurada pelo botão BOOT");
      } else {
        // Reiniciando, a placa leria de novo o que ficou na flash.
        registrar("Botão BOOT: ERRO, a flash não gravou (ou faltou memória). Sem reiniciar: tente de novo; a senha "
                  "de fábrica do admin, se entrou, vale até a placa reiniciar");
      }
    }
  }
  apertadoHa = agora - botaoBoot.mudouEm();
  bool bootPronto = botaoBoot.ativa() && apertadoHa >= RESTAURAR_REDE_MS && apertadoHa <= 3 * RESTAURAR_REDE_MS;

  // LED: aceso = Wi-Fi conectado; piscando devagar = sem Wi-Fi; rápido = rede própria ligada.
  // Modo seguro: duas piscadas curtas a cada segundo.
  bool aceso;
  if (bootPronto) {
    aceso = (agora / 60) % 2;
  } else if (seguro) {
    unsigned long fase = agora % 1000;
    aceso = fase < 100 || (fase >= 200 && fase < 300);
  } else if (wifiConectado()) {
    aceso = true;
  } else {
    aceso = (agora / (redePropriaLigada() ? 150 : 500)) % 2;
  }
  led.ligar(aceso);

  if (reiniciar && agora - reiniciarPedidoEm >= ESPERA_REINICIO_MS) {
    // Conferido na hora de reiniciar, não só ao agendar: a porta pode ter sido liberada no meio.
    if (!podeReiniciar(reiniciarPedidoEm, agora)) {
      if (!avisouEsperaReinicio) registrar("Reinício esperando a porta fechar e travar");
      avisouEsperaReinicio = true;
    } else {
      prepararReinicio();
      ESP.restart();
    }
  }
}

void agendarReinicio(const char* motivo, bool apagarTudo) {
  if (apagarTudo) apagarAoReiniciar = true;
  if (reiniciar) return;
  registrar("Reiniciando: %s", motivo);
  reiniciar = true;
  reiniciarPedidoEm = millis();
}

const char* motivoDoReinicio() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "ligou na energia";
    case ESP_RST_EXT: return "botão EN/RST";
    case ESP_RST_SW: return "reiniciada pelo programa (página, rede nova ou firmware novo)";
    case ESP_RST_PANIC: return "erro no programa (exceção)";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT: return "travou (watchdog)";
    case ESP_RST_BROWNOUT: return "queda de tensão na alimentação (brownout): confira a fonte";
    case ESP_RST_DEEPSLEEP: return "saiu do modo de economia";
    default: return "desconhecido";
  }
}

// Logo depois de ligar, ou de o Wi-Fi voltar, a placa ainda não ouviu as outras (as notícias de antes
// venceram).
bool iniciando() { return (!jaIniciou && millis() < INICIANDO_MS) || wifiRecemConectado(); }
bool modoSeguro() { return seguro; }

void sairDoModoSeguro() {
  rtcBoots = 0;
  agendarReinicio("saindo do modo seguro pela página");
}

void sistemaJson(JsonEscritor& j) {
  j.abrirObjeto("sistema");
  j.logico("modoSeguro", seguro);
  j.numeroU("bootsSeguidos", bootsSeguidos);
  j.logico("estavel", estavel);
  j.logico("firmwarePendente", firmwarePendente);
  j.numeroU("heapLivre", ESP.getFreeHeap());
  j.numeroU("heapMinimo", ESP.getMinFreeHeap());
  j.numeroU("maiorBloco", ESP.getMaxAllocHeap());
  j.fecharObjeto();
}
