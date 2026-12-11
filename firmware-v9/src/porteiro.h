#pragma once
// Lógica da portaria (PORTEIRO). Ver porteiro.cpp.

#include <Arduino.h>
#include "entradas.h"
#include "intertravamento.h"
#include "papel.h"
#include "protocolo.h"

class JsonEscritor;
class WebServer;

namespace portaria {

// Último pedido ou comando de abertura de uma porta (para a página).
struct ResultadoComando {
  bool existe = false;
  bool liberou = false;
  bool aguardando = false;  // a portaria liberou e espera a porta confirmar
  uint32_t pedido = 0;      // pedido da porta liberado aqui: o estado que o resolve diz se ela liberou mesmo
  Motivo motivo = Motivo::LIBERADO;
  Origem origem = Origem::DESCONHECIDA;
  unsigned long quando = 0;
};

// Uma liberação que a portaria autorizou e a porta ainda pode aceitar (porteiro.cpp, tratarEstadoPorta).
struct Reserva {
  bool ativa = false;
  bool incerta = false;  // o prazo venceu sem estado novo: o "abrir" pode ter aberto a porta
  uint32_t id = 0;       // pedido ou comando dessa liberação
  uint32_t ref = 0;      // seq da porta em que ela se baseou
  unsigned long em = 0;
};

// O que a portaria sabe de uma porta (último ESTADO recebido dela).
struct PortaNaPortaria {
  Papel papel = Papel::PORTA_A;
  Noticia noticia;
  bool liberada = false, aberta = false, alarme = false, comBypass = false;
  uint32_t restanteMs = 0, abertaHaS = 0;
  char modo = 'I';
  Origem origem = Origem::DESCONHECIDA;
  // A do pedido da própria porta e a do comando da portaria: as duas podem estar em aberto juntas (o porteiro
  // aperta junto com o facial), e a porta resolver uma não diz nada da outra.
  Reserva reservas[2];
  bool buzzer = false;
  bool sumiu = false;  // sem comunicação com a porta aberta ou em alarme: o buzzer avisa (porteiro.cpp)
  ResultadoComando resultado;
};

void iniciar();
void atualizar(unsigned long agora);
void tratarMensagem(Papel origem, char tipo, const char* dados, unsigned long agora);
void colocarEmEstadoSeguro();
bool saidaAcionada();
bool condicaoCritica(unsigned long agora);
void json(JsonEscritor& j, unsigned long agora);  // web_porteiro.cpp
void registrarRotas(WebServer& s);                // web_porteiro.cpp

const PortaNaPortaria& portaNaPortaria(Papel porta);
VisaoPorta visaoDaPorta(Papel porta, unsigned long agora);
// Se a porta pode abrir agora, pelo intertravamento (sem abrir nada).
Motivo avaliarAbertura(Papel porta, unsigned long agora);
// Botões e página da portaria: confere o intertravamento e manda a porta abrir.
Motivo abrirPelaPortaria(Papel porta, Origem origem, unsigned long agora);

// A chave (quando muda de posição) e a página mandam no mesmo bypass: vale o último comando.
bool bypassAtivo();
bool bypassPelaChave();  // o último a mexer no bypass foi a chave (senão, a página)
void definirBypassDaPagina(bool ligado, const char* quem);

const Entrada& botaoPortaA();
const Entrada& botaoPortaB();
const Entrada& chaveBypass();
const Saida& buzzerDaPorta(Papel porta);

}  // namespace portaria
