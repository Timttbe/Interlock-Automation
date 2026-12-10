#pragma once
// Lógica de uma porta (PORTA_A ou PORTA_B). Ver porta.cpp.

#include <Arduino.h>
#include "entradas.h"
#include "intertravamento.h"
#include "papel.h"

class JsonEscritor;
class WebServer;

namespace porta {

// Último pedido de abertura decidido (para a página).
struct ResultadoAbertura {
  bool existe = false;
  bool liberou = false;
  Motivo motivo = Motivo::LIBERADO;
  Origem origem = Origem::DESCONHECIDA;
  bool pelaPortaria = false;  // quem decidiu: a portaria, ou a própria porta (portaria sem comunicação)
  unsigned long quando = 0;
};

struct EstadoPorta {
  bool liberada = false;  // eletroímã solto
  unsigned long liberadaEm = 0;
  unsigned long duracaoMs = 0;
  bool comBypass = false;  // liberada com o bypass ligado
  Origem origem = Origem::DESCONHECIDA;
  bool alarme = false;  // aberta há mais que o tempo de alarme
  char modo = 'I';      // C = com a portaria, P = sem a portaria (decide com a outra porta), I = isolada
  bool pedidoPendente = false;
  ResultadoAbertura resultado;
  // O que esta porta sabe das outras placas
  bool portariaComunicando = false;
  bool bypassPortaria = false;
  VisaoPorta outra;
};

void iniciar();
void atualizar(unsigned long agora);
void tratarMensagem(Papel origem, char tipo, const char* dados, unsigned long agora);
void colocarEmEstadoSeguro();
bool saidaAcionada();
bool condicaoCritica();
void json(JsonEscritor& j, unsigned long agora);  // web_porta.cpp
void registrarRotas(WebServer& s);                // web_porta.cpp

// Pede para abrir, igual ao facial e ao botão (usado pelo botão da página).
void pedirAbertura(Origem origem, unsigned long agora);

const EstadoPorta& estadoPorta(unsigned long agora);
unsigned long restanteLiberacaoMs(unsigned long agora);
const Entrada& sensorDaPorta();
const Entrada& facialDaPorta();
const Entrada& botaoDaPorta();
const Saida& imaDaPorta();
const Saida& sinaleiraDaPorta();

}  // namespace porta
