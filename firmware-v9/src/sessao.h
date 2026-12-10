#pragma once
// Proteção contra mensagens repetidas: alguém que grave da rede uma mensagem "abrir" (que é
// assinada, ver protocolo.cpp) não consegue mandá-la de novo depois.
//
// Cada placa sorteia um número de sessão ao ligar e numera as mensagens que envia (seq). Cada placa
// tem também um "desafio": um número sorteado ao ligar e sorteado de novo toda vez que ela aceita
// uma sessão nova de outra placa. As outras placas devolvem esse desafio no campo de eco das
// mensagens. Quem recebe:
//  - na sessão já aceita, aceita cada seq uma vez só (janela de 32 para tolerar pacotes fora
//    de ordem), e nunca um seq anterior ao da mensagem que estabeleceu a sessão;
//  - numa sessão nova (a outra placa reiniciou), só aceita se a mensagem trouxer de volta ("eco")
//    o desafio atual de quem recebe: prova de que foi criada depois da última sessão nova aceita.
//    Uma mensagem gravada antes disso traz um desafio velho, por mais antiga que seja a sessão dela;
//  - nunca volta para uma sessão que já foi substituída (as últimas SESSOES_ANTIGAS ficam
//    guardadas: duas placas com o mesmo papel não ficam se revezando).
//
// Só lógica pura (sem rede): o sorteio do desafio fica em protocolo.cpp. Testada em
// test/test_intertravamento.

#include <stdint.h>

constexpr uint8_t SESSOES_ANTIGAS = 8;

struct SessaoPar {
  uint32_t sessao = 0;        // sessão aceita (0 = nenhuma ainda)
  uint32_t desafioVisto = 0;  // último desafio visto dessa placa: vai no eco para ela
  uint32_t ultimoSeq = 0;
  uint32_t janela = 0;        // bit n ligado = (ultimoSeq - n) já recebido
  uint32_t antigas[SESSOES_ANTIGAS] = {};
  uint8_t proximaAntiga = 0;
};

enum class Aceite : uint8_t {
  ACEITA,         // mensagem nova da sessão atual
  NOVA_SESSAO,    // a outra placa reiniciou (ou é o primeiro contato) e provou que a mensagem é recente
  REPETIDA,       // seq já recebido, ou velho demais
  SESSAO_ANTIGA,  // sessão que já foi substituída
  SEM_ECO,        // sessão nova sem o eco do nosso desafio atual: ainda não dá para saber se é recente
};

inline bool aceitou(Aceite a) { return a == Aceite::ACEITA || a == Aceite::NOVA_SESSAO; }

// meuDesafio: o desafio atual desta placa (nunca 0). ecoParaMim: o desafio desta placa que a
// mensagem devolve. desafioDela: o desafio da placa que mandou (vai no eco das próximas mensagens
// para ela). Com NOVA_SESSAO, quem chamou sorteia um desafio novo.
Aceite avaliarMensagem(SessaoPar& par, uint32_t meuDesafio, uint32_t sessao, uint32_t seq, uint32_t ecoParaMim,
                       uint32_t desafioDela);
