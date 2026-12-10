#pragma once
// Papel desta placa no intertravamento: portaria (PORTEIRO), porta A ou porta B.
//
// O mesmo firmware vai nas 3 placas do mesmo modelo. O papel é escolhido na página no primeiro
// acesso (POST /api/papel), fica salvo na NVS (configuracao.h) e vale a partir do reinício.
// Sem papel definido, a placa não aciona nada e a página mostra só a configuração inicial.

#include <stdint.h>

enum class Papel : uint8_t { PORTEIRO = 0, PORTA_A = 1, PORTA_B = 2 };
constexpr uint8_t NUM_PAPEIS = 3;
constexpr uint8_t PAPEL_NAO_DEFINIDO = 0xFF;

bool papelDefinido();
Papel meuPapel();  // só tem sentido com papelDefinido()
bool souPorta();   // PORTA_A ou PORTA_B
bool souPortaria();

inline uint8_t indice(Papel p) { return static_cast<uint8_t>(p); }
const char* nomeExibicao(Papel p);  // "Portaria", "Porta A", "Porta B"
const char* nomeInterno(Papel p);   // "PORTEIRO", "PORTA_A", "PORTA_B"
char codigoPapel(Papel p);          // 'P', 'A', 'B' (usado nas mensagens entre as placas)
bool papelDoCodigo(char codigo, Papel& papel);
Papel outraPorta(Papel porta);      // PORTA_A <-> PORTA_B
const char* nomeDestaPlaca();       // nomeExibicao(meuPapel()), ou "Placa nova" sem papel
