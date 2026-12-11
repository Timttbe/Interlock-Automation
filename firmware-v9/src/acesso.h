#pragma once
// Login na página.
//
// A página tem a própria tela de login: POST /api/entrar cria uma sessão (cookie "sessao") e
// POST /api/sair encerra. A sessão some depois de 12 h sem uso (uma página aberta consulta a placa a
// cada segundo e conta como uso), quando a placa reinicia ou quando a senha da conta muda (aqui ou,
// nas portas, pela cópia da portaria). Cada conta tem no máximo 3 sessões: entrar de novo derruba a
// mais velha da mesma conta. Com as 8 sessões da placa em uso, sai a parada há mais tempo, de qualquer conta.
// Para o curl dos ambientes *_ota também vale usuário e senha no pedido (HTTP Basic), só na
// rota de firmware.
//
// Depois de 5 senhas erradas em 1 minuto vindas do mesmo IP, o login fica bloqueado por 30 s
// para esse IP; 20 em 1 minuto, de qualquer IP, bloqueiam para todos. Acertar a senha não zera a
// contagem: só o tempo.
//
// Primeiro acesso: enquanto o admin tiver a senha de fábrica, exigirLogin só deixa passar
// /api/estado, /api/minha-senha e /api/sair. A página mostra a tela de troca de senha.

#include <Arduino.h>
#include "contas.h"

void iniciarAcesso();  // antes do servidor começar: cabeçalhos e rotas de login

// Para as rotas: confere a sessão (e o nível). Se não puder, já responde 401/403 e devolve false.
bool exigirLogin(String* nome = nullptr, Nivel* nivel = nullptr);
bool exigirAdmin(String* nome = nullptr);
// Como exigirLogin, e a conta precisa ter a permissão (Permissao, contas.h; o admin tem todas).
bool exigirPermissao(uint8_t permissao, String* nome = nullptr);
// Sem responder nada: a sessão é de admin, ou o pedido traz usuário e senha de admin (curl).
bool adminNoPedido();

// Encerra as sessões de uma conta (apagada, ou senha trocada) e esquece o usuário e senha do curl.
// 'menosAtual': mantém a de quem pediu (que passa a valer com a senha nova).
void encerrarSessoesDe(const char* nome, bool menosAtual);
