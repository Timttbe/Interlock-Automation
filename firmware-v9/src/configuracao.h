#pragma once
// Configuração que fica na NVS e muda pela página.
//
// Cada grupo é um registro com magic, versão e CRC (registro_nvs.h). Registro ausente ou que não
// confere vale o padrão de fábrica daquele grupo. Só grava quando o conteúdo mudou.
//
// Segredos (senha da rede própria e chave do grupo) também ficam aqui, e nunca saem: nem na
// página, nem no registro de eventos. A página só sabe se estão definidos e a "impressão" da
// chave (4 caracteres) para conferir se as 3 placas têm a mesma.

#include <Arduino.h>

struct ConfigRede {
  char ssid[33];
  char senha[65];
  bool dhcp;
  uint32_t ip, mascara, gateway, dns;  // do jeito que o IPAddress guarda (ordem da rede); dns 0 = o gateway
  uint8_t grupo;  // 1 a 99: separa conjuntos de portas diferentes na mesma rede
};

struct ConfigOperacao {
  uint16_t tempoAberturaS;
  uint16_t tempoAlarmeS;
  bool liberarSemComunicacao;
  uint16_t alarmeForcadaS;  // porta aberta sem liberação: alarme neste tempo (0 = só no tempo de alarme); NVS "forcada"
};

struct ConfigPlaca {
  uint8_t papel;  // Papel (papel.h), ou PAPEL_NAO_DEFINIDO
};

struct ConfigSegredos {
  char senhaRedePropria[64];  // senha WPA2 da rede própria (8 a 63 caracteres)
  char chaveGrupo[65];        // assina as mensagens entre as placas; "" = ainda não definida
};

constexpr uint16_t TEMPO_ABERTURA_MIN_S = 1, TEMPO_ABERTURA_MAX_S = 60;
constexpr uint16_t TEMPO_ALARME_MIN_S = 5, TEMPO_ALARME_MAX_S = 3600;
constexpr uint8_t GRUPO_MAX = 99;
constexpr size_t CHAVE_MIN = 16, CHAVE_MAX = 64;

extern ConfigRede cfgRede;
extern ConfigOperacao cfgOperacao;
extern ConfigPlaca cfgPlaca;

void carregarConfiguracao();  // primeira coisa do setup: o papel decide quais pinos ligar
bool salvarRede();
bool salvarOperacao();
bool salvarPapel(uint8_t papel);  // vale a partir do reinício
// Botão BOOT: Wi-Fi de fábrica, IP automático, grupo 1 e a senha de fábrica na rede própria.
bool restaurarRedeDeFabrica();  // false = a flash não gravou
// Página (admin): apaga toda a configuração (as contas ficam em contas.cpp). O diário de eventos
// continua. Falso se a flash falhou.
bool apagarConfiguracao();

// Senha da rede própria: 8 a 63 caracteres. Devolve vazio se deu certo, ou o motivo.
String definirSenhaRedePropria(const String& senha);
const char* senhaRedePropria();
bool senhaRedePropriaDeFabrica();

// Chave do grupo: de 16 a 64 caracteres visíveis, a mesma nas 3 placas.
String definirChaveGrupo(const String& chave);
bool chaveGrupoDefinida();
const char* chaveGrupo();
void impressaoDaChave(char* saida);  // 4 caracteres hexa (+ zero) do SHA-256 da chave; "----" sem chave

// Máscara válida: todos os bits 1 seguidos e depois só 0 (ex.: 255.255.255.0).
bool mascaraValida(uint32_t mascara);
// IP fixo utilizável: na mesma faixa do gateway, diferente dele, nem endereço de rede nem broadcast.
bool redeValida(uint32_t ip, uint32_t gateway, uint32_t mascara);
