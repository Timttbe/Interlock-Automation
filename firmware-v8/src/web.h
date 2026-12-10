#pragma once
// Página da placa e as rotas comuns às 3 placas (login e permissões: acesso.h).
//
//   GET  /                 página, comprimida (portaria, porta, ou configuração inicial sem papel);
//                          sem login, ela mostra a tela de login
//   GET  /logo-*.png       logo (sem login, para a tela de login)
//   POST /api/entrar       login; POST /api/sair: sair
//   GET  /api/estado       tudo o que a página mostra, em JSON (a página consulta a cada segundo)
//   POST /api/reiniciar
//   POST /api/rede         admin: salva Wi-Fi, IP e grupo, e reinicia
//   GET  /api/redes        admin: procura as redes Wi-Fi ao alcance (?novo=1 começa uma procura nova)
//   POST /api/minha-senha  a própria senha (no primeiro acesso, também a da rede própria)
//   POST /api/rede-propria admin: só a senha da rede própria (confirma com a senha da conta)
//   POST /api/papel        admin: papel da placa (P, A ou B), reinicia
//   POST /api/chave        admin: chave do grupo (só entra; a página vê a impressão), reinicia
//   GET  /api/registro     diário da flash: ?antes=<número> para os mais antigos
//   POST /api/registro/limpar   admin: apaga o diário
//   POST /api/fabrica      admin: apaga configuração e contas, reinicia como nova
//   POST /api/modo-seguro/sair  admin: reinicia normal
//   POST /api/atualizar    admin: firmware novo (atualizacao.cpp)

#include <Arduino.h>
#include <WebServer.h>
#include "entradas.h"
#include "json.h"

extern WebServer& servidor;

void iniciarWeb();
void atualizarWeb();

void responderOk(const String& mensagem);
void responderErro(const String& erro, int codigo = 400);

// Registro de mudança de configuração, com quem mudou, o valor de antes e o novo (nunca segredos):
// "<assunto> (<usuário>): <o quê> <antes> → <depois>". Uma linha por campo, para caber no diário.
// Não registra nada se o valor não mudou.
void registrarMudanca(const char* assunto, const String& usuario, const char* oque, const String& antes,
                      const String& depois);

// Uma entrada ou saída na lista "Entradas e saídas" da página. 'podeTravar': avisar se ficar
// acionada por mais de ENTRADA_TRAVADA_MS (fio em curto ou contato preso).
void entradaJson(JsonEscritor& j, const char* nome, const Entrada& e, const char* textoAtiva, const char* textoInativa,
                 bool podeTravar, unsigned long agora);
void saidaJson(JsonEscritor& j, const char* nome, const Saida& s, const char* textoLigada, const char* textoDesligada);
