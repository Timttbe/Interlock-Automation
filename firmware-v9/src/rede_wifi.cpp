#include "rede_wifi.h"
#include <ESPmDNS.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_mac.h>
#include <esp_wifi.h>
#include "config.h"
#include "configuracao.h"
#include "papel.h"
#include "registro.h"

namespace {

char host[24];
char ssidRedePropria[24];
bool conectadoAntes = false;
unsigned long semWifiDesde = 0;
unsigned long conectadoDesde = 0;
bool recemConectado = false;  // conectou há menos de INICIANDO_MS (sistema.cpp, iniciando)
unsigned long ultimaTentativa = 0;
unsigned long ultimaConferencia = 0;  // da rede própria
bool apLigado = false;
uint8_t clientesAP = 0;
bool erroAPAvisado = false;
unsigned long ultimoErroAP = 0;
constexpr uint8_t CANAL_INICIAL = 1;
constexpr char PAIS_WIFI[] = "BR";  // canais 1 a 13 (Anatel); outro país, outro código
constexpr unsigned long INTERVALO_BUSCA_MS = 550;
constexpr unsigned long PRAZO_ASSOCIACAO_MS = 3000;
// No canal em que a placa já está, o ESP-NOW segue durante a associação e ela ganha um pouco mais de tempo
// (Wi-Fi fraco). Se o driver, sem achar o roteador, procurar em outros canais, as outras placas não chegam a
// dar esta como sumida: o último estado pode ter saído até INTERVALO_ESTADO_MS antes de a associação
// começar, e um quadro na fila vale até 250 ms (radio_now.cpp).
constexpr unsigned long PRAZO_ASSOCIACAO_MESMO_CANAL_MS = 3500;
static_assert(PRAZO_ASSOCIACAO_MESMO_CANAL_MS + INTERVALO_ESTADO_MS + 250 < SEM_COMUNICACAO_MS,
              "a placa sumiria durante a associação");
static_assert(PRAZO_ASSOCIACAO_MS + INTERVALO_ESTADO_MS + 250 < SEM_COMUNICACAO_MS,
              "a placa sumiria durante a associação num canal novo");
bool associandoOutroCanal = false;
// Última desconexão, anotada pelo evento do Wi-Fi (outra tarefa) numa escrita só: motivo nos 8 bits de baixo,
// sinal (int8_t) nos 8 seguintes. O registro sai em atualizarWifi().
volatile uint32_t ultimaQueda = 0;
volatile uint32_t eventosQueda = 0;
uint32_t eventosVistos = 0;
bool quedaPendente = false;
uint16_t quedas = 0;
uint8_t canal = CANAL_INICIAL;
uint8_t proximoCanal = 0;
bool buscaFatiada = false;
bool buscando = false;
bool associando = false;
unsigned long inicioAssociacao = 0;
unsigned long ultimoAjusteCanal = 0;
bool erroCanalAvisado = false;
bool erroBeginAvisado = false;
IPAddress ipAP(192, 168, 4, 1);
bool horaPedida = false;

bool temWifi() { return cfgRede.ssid[0] != 0; }

// Falso se o WiFi.begin recusou na hora (a associação nem começou).
bool conectar(uint8_t canalAp = 0, const uint8_t* bssid = nullptr) {
  if (!temWifi()) return false;
  if (cfgRede.dhcp) {
    WiFi.config(IPAddress(static_cast<uint32_t>(0)), IPAddress(static_cast<uint32_t>(0)),
                IPAddress(static_cast<uint32_t>(0)));  // tudo zero = IP automático (DHCP)
  } else {
    uint32_t dns = cfgRede.dns ? cfgRede.dns : cfgRede.gateway;
    WiFi.config(IPAddress(cfgRede.ip), IPAddress(cfgRede.gateway), IPAddress(cfgRede.mascara), IPAddress(dns));
  }
  bool ok = WiFi.begin(cfgRede.ssid, cfgRede.senha, canalAp, bssid) != WL_CONNECT_FAILED;
  // Um aviso por sequência de recusas: a busca tenta de novo a cada ~0,6 s.
  if (!ok && !erroBeginAvisado) registrar("Wi-Fi: o ESP32 recusou conectar em \"%s\"", cfgRede.ssid);
  erroBeginAvisado = !ok;
  return ok;
}

void ligarRedePropria(bool conectado) {
  // A rede própria não pode ficar na mesma faixa de IP do roteador.
  IPAddress ip(192, 168, 4, 1);
  IPAddress local = WiFi.localIP();
  if (conectado && local[0] == 192 && local[1] == 168 && local[2] == 4) ip = IPAddress(192, 168, 5, 1);

  WiFi.mode(WIFI_AP_STA);
  // Com o roteador conectado, o ESP32 é obrigado a usar o canal dele também na rede própria.
  // No Arduino 3, softAP() já espera a rede própria subir (até 1 s).
  bool ok = WiFi.softAP(ssidRedePropria, senhaRedePropria(), conectado ? WiFi.channel() : canal, 0, 4);
  // Trocar o IP desliga e religa o servidor de DHCP da rede própria; se algo falhar no meio, a rede
  // aparece mas ninguém consegue entrar. Então só troca quando precisa (o padrão já é 192.168.4.1).
  if (ok && WiFi.softAPIP() != ip) ok = WiFi.softAPConfig(ip, ip, IPAddress(255, 255, 255, 0));
  if (!ok) {
    // Tenta de novo na próxima conferência; avisa no máximo uma vez por minuto.
    if (!erroAPAvisado || millis() - ultimoErroAP >= 60000) {
      registrar("ERRO: não consegui ligar a rede própria \"%s\"", ssidRedePropria);
      erroAPAvisado = true;
      ultimoErroAP = millis();
    }
    WiFi.softAPdisconnect(true);
    return;
  }
  ipAP = ip;
  apLigado = true;
  registrar("Rede própria \"%s\" ligada: página em http://%s", ssidRedePropria, ip.toString().c_str());
}

void desligarRedePropria() {
  WiFi.softAPdisconnect(true);
  apLigado = false;
  registrar("Rede própria desligada");
}

void fixarCanal(unsigned long agora) {
  uint8_t atual = 0;
  wifi_second_chan_t secundario;
  if (esp_wifi_get_channel(&atual, &secundario) == ESP_OK && atual == canal) return;
  if (agora - ultimoAjusteCanal < 500) return;
  ultimoAjusteCanal = agora;
  // O IDF só proíbe trocar o canal com clientes na rede própria (esp_wifi.h); sem eles, ela vai junto.
  if (apLigado && WiFi.softAPgetStationNum() > 0) desligarRedePropria();
  esp_err_t erro = esp_wifi_set_channel(canal, WIFI_SECOND_CHAN_NONE);
  if (erro != ESP_OK && !erroCanalAvisado) registrar("Wi-Fi: falha ao fixar canal %u (%s)", canal, esp_err_to_name(erro));
  erroCanalAvisado = erro != ESP_OK;  // um aviso por sequência de falhas (a cada 500 ms tomaria o registro)
}

void guardarCanal(uint8_t novo) {
  if (novo == canal) return;
  canal = novo;
  Preferences p;
  if (!p.begin("itl8", false) || p.putUChar("canal", canal) != 1) {
    registrar("Wi-Fi: falha ao gravar canal %u na NVS", canal);
  }
}

void buscarRoteador(unsigned long agora) {
  wifi_ap_record_t ap = {};
  if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
    // A associação determina o canal, mesmo se o DHCP ainda não deu um IP.
    if (associando) ultimaTentativa = agora;  // o prazo do DHCP conta daqui, não do começo da busca
    associando = false;
    guardarCanal(ap.primary);
    // Associada e sem IP (DHCP do roteador fora): como na 8.0.3, recomeça a cada INTERVALO_RECONEXAO_MS.
    if (WiFi.status() != WL_CONNECTED && agora - ultimaTentativa >= INTERVALO_RECONEXAO_MS) {
      esp_wifi_disconnect();
      ultimaTentativa = agora;
    }
    return;
  }
  if (associando) {
    if (agora - inicioAssociacao < (associandoOutroCanal ? PRAZO_ASSOCIACAO_MS : PRAZO_ASSOCIACAO_MESMO_CANAL_MS)) return;
    esp_wifi_disconnect();
    associando = false;
    ultimaTentativa = agora;
    return;
  }
  if (buscando) {
    int16_t total = WiFi.scanComplete();
    if (total == WIFI_SCAN_RUNNING) return;
    buscando = false;
    int melhor = -1;
    for (int i = 0; i < total; i++) {
      if (WiFi.SSID(i) != cfgRede.ssid) continue;
      if (melhor < 0 || WiFi.RSSI(i) > WiFi.RSSI(melhor)) melhor = i;
    }
    if (melhor >= 0 && WiFi.BSSID(melhor)) {
      const uint8_t encontrado = WiFi.channel(melhor);
      uint8_t mac[6];
      memcpy(mac, WiFi.BSSID(melhor), sizeof(mac));
      WiFi.scanDelete();
      // Recusada na hora, a busca segue (senão 3 s sem ESP-NOW à toa).
      associando = conectar(encontrado, mac);
      associandoOutroCanal = encontrado != canal;
      inicioAssociacao = agora;
      return;
    }
    WiFi.scanDelete();
  }

  if (WiFi.scanComplete() == WIFI_SCAN_RUNNING) return;
  fixarCanal(agora);
  const unsigned long intervalo = INTERVALO_BUSCA_MS + 30 * indice(meuPapel());
  if (!temWifi() || agora - ultimaTentativa < intervalo) return;
  ultimaTentativa = agora;
  wifi_country_t pais = {};
  if (esp_wifi_get_country(&pais) != ESP_OK || pais.nchan == 0) return;
  if (proximoCanal < pais.schan || proximoCanal >= pais.schan + pais.nchan) proximoCanal = pais.schan;
  // Sem resposta do roteador em 30 ms (o normal com ele fora) volta ao canal: menos tempo surda ao ESP-NOW.
  // O mínimo volta ao padrão do Arduino para a busca de redes da página.
  WiFi.setScanActiveMinTime(30);
  buscando = WiFi.scanNetworks(true, true, false, 120, proximoCanal++, cfgRede.ssid) == WIFI_SCAN_RUNNING;
  WiFi.setScanActiveMinTime(100);
}

}  // namespace

void iniciarWifi() {
  if (papelDefinido()) {
    Papel p = meuPapel();
    snprintf(host, sizeof(host), "interlock-%s", p == Papel::PORTEIRO ? "portaria" : p == Papel::PORTA_A ? "porta-a" : "porta-b");
    snprintf(ssidRedePropria, sizeof(ssidRedePropria), "Interlock-%s",
             p == Papel::PORTEIRO ? "Portaria" : p == Papel::PORTA_A ? "PortaA" : "PortaB");
  } else {
    // Placa nova: o fim do MAC diferencia as placas até cada uma ganhar um papel. Só o nome vem do
    // MAC; a senha da rede própria é a de fábrica até o primeiro acesso trocar.
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    snprintf(host, sizeof(host), "interlock-%02x%02x", mac[4], mac[5]);
    snprintf(ssidRedePropria, sizeof(ssidRedePropria), "Interlock-%02X%02X", mac[4], mac[5]);
  }

  WiFi.persistent(false);        // a configuração fica só nas Preferences deste firmware
  WiFi.setAutoReconnect(false);  // a reconexão é feita em atualizarWifi(), com intervalo
  WiFi.setHostname(host);        // precisa vir antes do WiFi.mode()
  WiFi.onEvent(
      [](arduino_event_id_t, arduino_event_info_t info) {
        ultimaQueda = (info.wifi_sta_disconnected.reason & 0xFFu) |
                      static_cast<uint32_t>(static_cast<uint8_t>(info.wifi_sta_disconnected.rssi)) << 8;
        eventosQueda = eventosQueda + 1;
      },
      ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.mode(WIFI_STA);
  // Brasil, canais 1 a 13. O padrão ("01" com 802.11d) só usa 12 e 13 conectado a um roteador que os anuncia:
  // sem ele, a busca e o ESP-NOW não chegariam a um roteador nesses canais.
  esp_err_t erroPais = esp_wifi_set_country_code(PAIS_WIFI, false);
  if (erroPais != ESP_OK) registrar("Wi-Fi: país %s recusado (%s)", PAIS_WIFI, esp_err_to_name(erroPais));
  WiFi.setSleep(false);  // sem economia de energia: menos atraso e nenhuma mensagem perdida

  semWifiDesde = ultimaTentativa = millis();
  buscaFatiada = papelDefinido() && chaveGrupoDefinida();
  if (buscaFatiada) {
    Preferences p;
    if (p.begin("itl8", true)) {
      uint8_t salvo = p.getUChar("canal", CANAL_INICIAL);
      if (salvo >= 1 && salvo <= 13) canal = salvo;
    }
    proximoCanal = canal;
    ultimoAjusteCanal = semWifiDesde - 500;
    fixarCanal(semWifiDesde);
    registrar("Canal inicial do ESP-NOW: %u", canal);
  }
  if (temWifi()) {
    registrar("Conectando no Wi-Fi \"%s\" (%s)...", cfgRede.ssid, cfgRede.dhcp ? "IP automático" : "IP fixo");
    if (!buscaFatiada) conectar();
  } else {
    registrar("Wi-Fi não configurado");
  }

  if (MDNS.begin(host)) MDNS.addService("http", "tcp", 80);
}

void atualizarWifi(unsigned long agora) {
  // Lido antes do status: um evento que chegue depois daqui fica para a próxima volta, em vez de ser engolido
  // no fim desta como se fosse de antes da queda.
  const uint32_t eventos = eventosQueda;
  bool conectado = WiFi.status() == WL_CONNECTED;
  if (conectado && !conectadoAntes) {
    conectadoDesde = agora;
    recemConectado = true;
    if (!buscaFatiada) canal = WiFi.channel();
    if (quedas > 0) {
      registrar("Wi-Fi conectado em \"%s\": IP %s, sinal %d dBm, canal %u (ficou %lu s sem Wi-Fi)", cfgRede.ssid,
                WiFi.localIP().toString().c_str(), WiFi.RSSI(), canal, (agora - semWifiDesde) / 1000);
    } else {
      registrar("Wi-Fi conectado em \"%s\": IP %s, sinal %d dBm, canal %u", cfgRede.ssid,
                WiFi.localIP().toString().c_str(), WiFi.RSSI(), canal);
    }
    if (!horaPedida) {
      // Hora certa no registro de eventos, se o roteador tiver internet (se não tiver, tudo funciona igual).
      configTime(0, 0, "pool.ntp.org", "a.st1.ntp.br");
      horaPedida = true;
    }
  } else if (!conectado && conectadoAntes) {
    semWifiDesde = agora;
    ultimaTentativa = agora - INTERVALO_RECONEXAO_MS + 1000;  // primeira tentativa já daqui a 1 s
    proximoCanal = canal;  // numa queda curta o roteador segue no mesmo canal: a busca começa por ele
    quedaPendente = true;
  }
  // O evento com o motivo pode chegar um pouco depois do status: espera por ele até 1 s.
  if (quedaPendente && (eventos != eventosVistos || agora - semWifiDesde >= 1000)) {
    quedaPendente = false;
    quedas++;
    if (eventos != eventosVistos) {
      const uint32_t q = ultimaQueda;
      const uint8_t motivo = q & 0xFF;
      const int8_t sinal = static_cast<int8_t>(q >> 8);
      registrar("Wi-Fi caiu: %s (motivo %u), sinal %d dBm; %u queda(s) desde que ligou",
                WiFi.disconnectReasonName(static_cast<wifi_err_reason_t>(motivo)), motivo, sinal, quedas);
    } else {
      registrar("Wi-Fi caiu sem motivo do driver; %u queda(s) desde que ligou", quedas);
    }
  }
  if (conectado) eventosVistos = eventos;
  conectadoAntes = conectado;
  // Apaga de vez: comparar o tempo a cada consulta voltaria a dar "recém" quando o millis() desse a volta.
  if (recemConectado && (!conectado || agora - conectadoDesde >= INICIANDO_MS)) recemConectado = false;

  // Placas com ESP-NOW sondam em fatias. No primeiro acesso vale a procura normal do Arduino.
  unsigned long intervalo = clientesAP > 0 ? INTERVALO_RECONEXAO_COM_AP_MS : INTERVALO_RECONEXAO_MS;
  if (buscaFatiada) {
    buscarRoteador(agora);
  } else if (!conectado && temWifi() && agora - ultimaTentativa >= intervalo) {
    ultimaTentativa = agora;
    WiFi.disconnect();
    conectar();
  }

  // A rede própria não precisa ser conferida a cada volta do loop.
  if (buscando || associando || agora - ultimaConferencia < 500) return;
  ultimaConferencia = agora;

  clientesAP = apLigado ? WiFi.softAPgetStationNum() : 0;
  bool muitoTempoSemWifi = !conectado && agora - semWifiDesde >= AP_SEM_WIFI_MS;
  bool emUso = clientesAP > 0 && (!conectado || agora - conectadoDesde < AP_EM_USO_MAX_MS);
  bool precisa = !temWifi() || muitoTempoSemWifi || emUso;
  if (precisa && !apLigado) {
    ligarRedePropria(conectado);
  } else if (!precisa && apLigado) {
    desligarRedePropria();
    clientesAP = 0;
  }
}

bool wifiBuscaFatiada() { return buscaFatiada; }
bool wifiAssociando() { return associando && associandoOutroCanal; }
uint8_t wifiCanal() { return canal; }
bool wifiCanalDisponivel() {
  // Qualquer busca (a desta placa ou a da página) e a associação num canal novo tiram o rádio do canal.
  if (wifiAssociando() || WiFi.scanComplete() == WIFI_SCAN_RUNNING) return false;
  uint8_t atual;
  wifi_second_chan_t secundario;
  return esp_wifi_get_channel(&atual, &secundario) == ESP_OK && atual == canal;
}

bool wifiConectado() { return WiFi.status() == WL_CONNECTED; }
bool wifiRecemConectado() { return recemConectado; }
bool redePropriaLigada() { return apLigado; }
uint8_t clientesRedePropria() { return apLigado ? WiFi.softAPgetStationNum() : 0; }
IPAddress ipRedePropria() { return ipAP; }
const char* nomeHost() { return host; }
const char* nomeRedePropria() { return ssidRedePropria; }
