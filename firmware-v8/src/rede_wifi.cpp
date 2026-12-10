#include "rede_wifi.h"
#include <ESPmDNS.h>
#include <WiFi.h>
#include <esp_mac.h>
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
uint8_t canal = 1;  // canal do roteador na última conexão: a rede própria usa o mesmo
IPAddress ipAP(192, 168, 4, 1);
bool horaPedida = false;

bool temWifi() { return cfgRede.ssid[0] != 0; }

void conectar() {
  if (!temWifi()) return;
  if (cfgRede.dhcp) {
    WiFi.config(IPAddress(static_cast<uint32_t>(0)), IPAddress(static_cast<uint32_t>(0)),
                IPAddress(static_cast<uint32_t>(0)));  // tudo zero = IP automático (DHCP)
  } else {
    uint32_t dns = cfgRede.dns ? cfgRede.dns : cfgRede.gateway;
    WiFi.config(IPAddress(cfgRede.ip), IPAddress(cfgRede.gateway), IPAddress(cfgRede.mascara), IPAddress(dns));
  }
  WiFi.begin(cfgRede.ssid, cfgRede.senha);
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
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);  // sem economia de energia: menos atraso e nenhuma mensagem perdida

  semWifiDesde = ultimaTentativa = millis();
  if (temWifi()) {
    registrar("Conectando no Wi-Fi \"%s\" (%s)...", cfgRede.ssid, cfgRede.dhcp ? "IP automático" : "IP fixo");
    conectar();
  } else {
    registrar("Wi-Fi não configurado");
  }

  if (MDNS.begin(host)) MDNS.addService("http", "tcp", 80);
}

void atualizarWifi(unsigned long agora) {
  bool conectado = WiFi.status() == WL_CONNECTED;
  if (conectado && !conectadoAntes) {
    conectadoDesde = agora;
    recemConectado = true;
    canal = WiFi.channel();
    registrar("Wi-Fi conectado em \"%s\": IP %s, sinal %d dBm, canal %u", cfgRede.ssid,
              WiFi.localIP().toString().c_str(), WiFi.RSSI(), canal);
    if (!horaPedida) {
      // Hora certa no registro de eventos, se o roteador tiver internet (se não tiver, tudo funciona igual).
      configTime(0, 0, "pool.ntp.org", "a.st1.ntp.br");
      horaPedida = true;
    }
  } else if (!conectado && conectadoAntes) {
    semWifiDesde = agora;
    ultimaTentativa = agora - INTERVALO_RECONEXAO_MS + 1000;  // primeira tentativa já daqui a 1 s
    registrar("Wi-Fi caiu");
  }
  conectadoAntes = conectado;
  // Apaga de vez: comparar o tempo a cada consulta voltaria a dar "recém" quando o millis() desse a volta.
  if (recemConectado && (!conectado || agora - conectadoDesde >= INICIANDO_MS)) recemConectado = false;

  // Sem conexão: tenta de novo, para sempre. Cada tentativa procura o roteador em todos os canais,
  // e nesses ~2 s a rede própria fica instável: com alguém usando ela, tenta com menos frequência.
  unsigned long intervalo = clientesAP > 0 ? INTERVALO_RECONEXAO_COM_AP_MS : INTERVALO_RECONEXAO_MS;
  if (!conectado && temWifi() && agora - ultimaTentativa >= intervalo) {
    ultimaTentativa = agora;
    WiFi.disconnect();
    conectar();
  }

  // A rede própria não precisa ser conferida a cada volta do loop.
  if (agora - ultimaConferencia < 500) return;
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

bool wifiConectado() { return WiFi.status() == WL_CONNECTED; }
bool wifiRecemConectado() { return recemConectado; }
bool redePropriaLigada() { return apLigado; }
uint8_t clientesRedePropria() { return apLigado ? WiFi.softAPgetStationNum() : 0; }
IPAddress ipRedePropria() { return ipAP; }
const char* nomeHost() { return host; }
const char* nomeRedePropria() { return ssidRedePropria; }
