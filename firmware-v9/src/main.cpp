// Interlock Automation v8: intertravamento de duas portas com ESP32.
//
// O mesmo firmware vai nas 3 placas do mesmo modelo; o papel (PORTEIRO, PORTA_A ou PORTA_B) é
// escolhido na página no primeiro acesso e fica na NVS. Onde está cada coisa:
//   porta.cpp / porteiro.cpp       lógica de cada papel (entradas, relés, pedidos de abertura)
//   logica.cpp                     escolhe a lógica pelo papel salvo
//   intertravamento.cpp            regras: quem pode abrir e quando
//   protocolo.cpp + sessao.cpp     mensagens UDP e ESP-NOW assinadas com a chave do grupo
//   rede_wifi.cpp                  Wi-Fi do roteador, IP fixo e rede própria de socorro
//   web*.cpp + pagina_*.h          página de cada placa; atualizacao.cpp: firmware pela rede
//   contas.cpp + acesso.cpp        contas da página (copiadas da portaria) e login
//   configuracao.cpp               registros da NVS (rede, funcionamento, papel, segredos)
//   registro.cpp + diario.cpp      eventos: RAM, monitor serial e diário na flash
//   sistema.cpp                    LED, botão BOOT, watchdog, modo seguro, confirmação do OTA
//   config/boards/<perfil>/        pinos e níveis de cada modelo de placa

#include <Arduino.h>
#include <WiFi.h>
#include "config.h"
#include "configuracao.h"
#include "contas.h"
#include "logica.h"
#include "papel.h"
#include "protocolo.h"
#include "rede_wifi.h"
#include "registro.h"
#include "sistema.h"
#include "web.h"

void setup() {
  // Primeiro o papel, que decide quais pinos são saídas; logo em seguida, as saídas desligadas
  // (porta travada). Sem papel, nenhum pino vira saída.
  carregarConfiguracao();
  iniciarLogica();
  Serial.begin(115200);
  iniciarRegistro();
  // O motivo vem antes: a linha é cortada em 111 bytes, e ele é o que mais importa (brownout...).
  registrar("%s ligou: %s. Firmware %s (%s), placa %s, boot %u", nomeDestaPlaca(), motivoDoReinicio(), FW_VERSAO,
            FW_CARIMBO, PERFIL_NOME, numeroDoBoot());
  iniciarSistema();
  iniciarWifi();
  registrar("MAC %s, %s", WiFi.macAddress().c_str(),
            papelDefinido() ? (chaveGrupoDefinida() ? "chave do grupo definida" : "sem chave do grupo")
                            : "sem papel: esperando o primeiro acesso");
  iniciarContas();  // depois do Wi-Fi: com o rádio ligado, os números sorteados são aleatórios de verdade
  if (!modoSeguro()) iniciarProtocolo(tratarMensagem);
  iniciarWeb();
}

void loop() {
  unsigned long agora = millis();
  atualizarWifi(agora);
  atualizarProtocolo(agora);
  atualizarLogica(agora);
  atualizarWeb();
  atualizarSistema(millis());
  atualizarRegistro(millis());  // por último: a gravação na flash nunca atrasa as saídas
}
