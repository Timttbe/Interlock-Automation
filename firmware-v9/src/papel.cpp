#include "papel.h"
#include "configuracao.h"

bool papelDefinido() { return cfgPlaca.papel < NUM_PAPEIS; }
Papel meuPapel() { return static_cast<Papel>(papelDefinido() ? cfgPlaca.papel : 0); }
bool souPorta() { return papelDefinido() && meuPapel() != Papel::PORTEIRO; }
bool souPortaria() { return papelDefinido() && meuPapel() == Papel::PORTEIRO; }

const char* nomeExibicao(Papel p) {
  switch (p) {
    case Papel::PORTEIRO: return "Portaria";
    case Papel::PORTA_A: return "Porta A";
    case Papel::PORTA_B: return "Porta B";
  }
  return "?";
}

const char* nomeInterno(Papel p) {
  switch (p) {
    case Papel::PORTEIRO: return "PORTEIRO";
    case Papel::PORTA_A: return "PORTA_A";
    case Papel::PORTA_B: return "PORTA_B";
  }
  return "?";
}

char codigoPapel(Papel p) {
  switch (p) {
    case Papel::PORTEIRO: return 'P';
    case Papel::PORTA_A: return 'A';
    case Papel::PORTA_B: return 'B';
  }
  return '?';
}

bool papelDoCodigo(char codigo, Papel& papel) {
  switch (codigo) {
    case 'P': papel = Papel::PORTEIRO; return true;
    case 'A': papel = Papel::PORTA_A; return true;
    case 'B': papel = Papel::PORTA_B; return true;
    default: return false;
  }
}

Papel outraPorta(Papel porta) { return porta == Papel::PORTA_A ? Papel::PORTA_B : Papel::PORTA_A; }

const char* nomeDestaPlaca() { return papelDefinido() ? nomeExibicao(meuPapel()) : "Placa nova"; }
