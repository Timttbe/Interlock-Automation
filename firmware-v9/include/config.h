#pragma once
// Configuração de compilação do Interlock v9.
//
// O que depende da placa (pinos, níveis dos relés, LED) vem do perfil em config/boards/<perfil>/,
// escolhido pelo ambiente do platformio.ini. O que varia por unidade e muda em campo (papel da
// placa, Wi-Fi, tempos, senhas, chave do grupo) fica na NVS e muda pela página (configuracao.h).
// Aqui ficam só os limites e tempos do contrato do firmware.

#if defined(PERFIL_ESP32_32E_2CH) + defined(PERFIL_ESP32_DEVKIT_4CH) != 1
#error "Compile por um dos ambientes do platformio.ini: esp32-32e-2ch ou esp32-devkit-4ch"
#endif
#if defined(PERFIL_ESP32_32E_2CH)
#include "boards/esp32-32e-2ch/perfil.h"
#else
#include "boards/esp32-devkit-4ch/perfil.h"
#endif

// Versão (vem do platformio.ini) e carimbo do build (scripts/carimbo.py): aparecem na página e
// no registro de cada boot, para saber qual binário está rodando.
#ifndef FW_VERSAO
#define FW_VERSAO "9.0.0-dev"
#endif
#ifndef FW_CARIMBO
#define FW_CARIMBO "sem carimbo"
#endif

// ===================== Fábrica =====================
// Senha de fábrica do admin e da rede própria da placa. Não é segredo: está no README. Ela só
// serve para o primeiro acesso, que obriga a trocar a senha do admin e a da rede própria antes
// de qualquer outra coisa (acesso.cpp). Nenhum segredo de verdade fica no firmware.
#define SENHA_FABRICA "interlock123"
// Wi-Fi de fábrica. Vazio = a placa liga só a rede própria até o Wi-Fi ser configurado pela página.
#define WIFI_SSID_PADRAO ""
#define WIFI_SENHA_PADRAO ""

// ===================== Funcionamento (padrões; mudam pela página) =====================
#define TEMPO_ABERTURA_PADRAO_S 5  // quanto tempo o eletroímã fica solto
#define TEMPO_ALARME_PADRAO_S 60   // porta aberta por mais que isso = buzzer na portaria
// Sem notícia de uma porta (roteador fora, placa desligada, modo seguro...). A regra é uma só, a da
// página da portaria, que vai para as portas no estado dela (cada porta guarda a última que recebeu).
//   true  = libera mesmo assim: ninguém fica preso entre as portas, mas o intertravamento não é garantido;
//   false = bloqueia: intertravamento garantido. Quem está entre as portas sai pela botoeira de
//           emergência, que corta a alimentação do eletroímã por fora da placa (README).
#define LIBERAR_SEM_COMUNICACAO_PADRAO false
// Trava de novo assim que a porta abre e fecha, sem esperar o fim do tempo de abertura.
#define TRAVAR_AO_FECHAR true
// Buzzer intermitente (meio segundo ligado, meio desligado). Com buzzer em relé, prefira contínuo.
#define BUZZER_INTERMITENTE false

// ===================== Tempos internos =====================
#define DEBOUNCE_MS 50
#define DEBOUNCE_SENSOR_MS 80
#define DEBOUNCE_CHAVE_MS 100
#define ENTRADA_TRAVADA_MS 10000  // facial/botão acionado por mais que isso = fio em curto?
// Porta aberta sem ter sido liberada (forçada, botoeira de emergência, eletroímã sem força, relé colado, ou já
// aberta quando a placa ligou): alarme na portaria depois disso, em vez do tempo de alarme. Muda pela página
// da porta; 0 = desligado (vale o tempo de alarme, como até a 8.0.3). Abrir até TOLERANCIA_FIM_LIBERACAO_MS
// depois de travar ainda é a mesma passagem.
#define ALARME_FORCADA_PADRAO_S 0
#define TOLERANCIA_FIM_LIBERACAO_MS 2000UL
// Porta que sumiu (placa sem energia, rádio cortado) aberta ou liberada: por esse tempo a regra "liberar"
// não solta a outra porta, porque alguém pode estar no meio da passagem.
#define SEGURAR_OCUPADA_MS 30000UL

#define PORTA_UDP 4211
#define INTERVALO_ESTADO_MS 1000  // cada placa avisa o próprio estado nesse intervalo e quando ele muda
#define REPETICAO_ESTADO_MS 150   // estado que mudou vai na hora e mais 2 vezes nesse intervalo
#define SEM_COMUNICACAO_MS 5000   // sem notícia de uma placa por esse tempo = sem comunicação
#define INICIANDO_MS 5000         // logo depois de ligar a placa ainda não sabe o estado das outras
#define REENVIO_COMANDO_MS 150    // repete pedido/comando sem resposta nesse intervalo
#define PRAZO_PEDIDO_MS 1000      // a porta espera a portaria responder (sem resposta: nega)
#define PRAZO_COMANDO_MS 1000     // a portaria espera a porta confirmar um "abrir"
#define PRAZO_LIBERACAO_MS 2000   // a porta só aceita o "abrir" da portaria até esse tempo depois da
                                  // mensagem dela em que a portaria se baseou (ref, porta.cpp)
// A portaria segura a outra porta até a porta mostrar que esse prazo passou (vel, porteiro.cpp). Para
// isso valer também nos pedidos da própria porta, ela não pode esperar resposta por mais tempo.
static_assert(PRAZO_PEDIDO_MS <= PRAZO_LIBERACAO_MS, "a porta esperaria a resposta além do prazo da liberação");
static_assert(INTERVALO_ESTADO_MS < PRAZO_LIBERACAO_MS, "com o estado mais espaçado que o prazo, o comando chegaria vencido");

#define AP_SEM_WIFI_MS 30000                  // sem Wi-Fi por esse tempo: liga a rede própria
#define AP_EM_USO_MAX_MS 120000               // Wi-Fi voltou com alguém na rede própria: ela fica até 2 min
#define INTERVALO_RECONEXAO_MS 15000          // sem Wi-Fi: tenta reconectar nesse intervalo (para sempre)
#define INTERVALO_RECONEXAO_COM_AP_MS 60000   // idem, com alguém conectado na rede própria
#define RESTAURAR_REDE_MS 10000               // botão BOOT apertado por esse tempo (e no máximo 3x isso)
#define WATCHDOG_S 15                         // programa travado por esse tempo: a placa reinicia
#define ESPERA_PEDIDO_WEB_MS 500              // conexão da página parada, sem pedido, com outra na fila
                                              // esperando: o servidor larga a parada (web.cpp)

// ===================== Estabilidade e recuperação (sistema.cpp) =====================
#define ESTAVEL_MS 60000          // ligada e rodando por esse tempo: firmware novo confirmado e boot estável
#define ESPERA_REINICIO_MS 5000   // reinício pedido: tempo para a resposta chegar (no Wi-Fi ruim, o TCP da
                                  // placa só reenvia um pacote perdido depois de 1 a 3 s)
#define BOOTS_PARA_MODO_SEGURO 4  // reinícios seguidos sem estabilizar que levam ao modo seguro
#define DIAGNOSTICO_MS 600000     // memória no monitor serial a cada 10 min
#define MAIOR_BLOCO_MIN 8192      // maior bloco livre abaixo disso (bytes)...
#define MEMORIA_BAIXA_MS 60000    // ...por esse tempo: reinicia de forma controlada

// ===================== Conferência do perfil =====================
// Cargas (relés e buzzers) longe dos pinos de strapping (0, 2, 4, 5, 12, 15), da flash (6 a 11),
// da serial (1 e 3) e dos que só servem de entrada (34 a 39).
#define ITL_PINO_PROIBIDO_PARA_CARGA(p)                                                                    \
  ((p) == 0 || (p) == 1 || (p) == 2 || (p) == 3 || (p) == 4 || (p) == 5 || ((p) >= 6 && (p) <= 12) || \
   (p) == 15 || (p) >= 34)
static_assert(!ITL_PINO_PROIBIDO_PARA_CARGA(PINO_IMA), "PINO_IMA num pino que não pode acionar carga");
static_assert(!ITL_PINO_PROIBIDO_PARA_CARGA(PINO_SINALEIRA), "PINO_SINALEIRA num pino que não pode acionar carga");
static_assert(!ITL_PINO_PROIBIDO_PARA_CARGA(PINO_BUZZER_A), "PINO_BUZZER_A num pino que não pode acionar carga");
static_assert(!ITL_PINO_PROIBIDO_PARA_CARGA(PINO_BUZZER_B), "PINO_BUZZER_B num pino que não pode acionar carga");
// Entradas com pull-up interno (os GPIO 34 a 39 não têm), fora da flash e da serial.
#define ITL_PINO_PROIBIDO_PARA_ENTRADA(p) ((p) >= 34 || ((p) >= 6 && (p) <= 11) || (p) == 1 || (p) == 3)
static_assert(!ITL_PINO_PROIBIDO_PARA_ENTRADA(PINO_SENSOR) && !ITL_PINO_PROIBIDO_PARA_ENTRADA(PINO_FACIAL) &&
                  !ITL_PINO_PROIBIDO_PARA_ENTRADA(PINO_BOTAO),
              "entrada da porta sem pull-up, na flash ou na serial");
static_assert(!ITL_PINO_PROIBIDO_PARA_ENTRADA(PINO_BOTAO_A) && !ITL_PINO_PROIBIDO_PARA_ENTRADA(PINO_BOTAO_B) &&
                  !ITL_PINO_PROIBIDO_PARA_ENTRADA(PINO_CHAVE_BYPASS),
              "entrada da portaria sem pull-up, na flash ou na serial");
// Pinos de um mesmo papel não podem se repetir.
static_assert(PINO_SENSOR != PINO_FACIAL && PINO_SENSOR != PINO_BOTAO && PINO_FACIAL != PINO_BOTAO &&
                  PINO_IMA != PINO_SINALEIRA && PINO_IMA != PINO_SENSOR && PINO_IMA != PINO_FACIAL &&
                  PINO_IMA != PINO_BOTAO && PINO_SINALEIRA != PINO_SENSOR && PINO_SINALEIRA != PINO_FACIAL &&
                  PINO_SINALEIRA != PINO_BOTAO,
              "pinos da porta repetidos no perfil");
static_assert(PINO_BOTAO_A != PINO_BOTAO_B && PINO_BOTAO_A != PINO_CHAVE_BYPASS && PINO_BOTAO_B != PINO_CHAVE_BYPASS &&
                  PINO_BUZZER_A != PINO_BUZZER_B && PINO_BUZZER_A != PINO_BOTAO_A && PINO_BUZZER_A != PINO_BOTAO_B &&
                  PINO_BUZZER_A != PINO_CHAVE_BYPASS && PINO_BUZZER_B != PINO_BOTAO_A && PINO_BUZZER_B != PINO_BOTAO_B &&
                  PINO_BUZZER_B != PINO_CHAVE_BYPASS,
              "pinos da portaria repetidos no perfil");
static_assert(sizeof(SENHA_FABRICA) - 1 >= 8 && sizeof(SENHA_FABRICA) - 1 <= 63,
              "SENHA_FABRICA precisa ter de 8 a 63 caracteres (é também a senha da rede própria)");
