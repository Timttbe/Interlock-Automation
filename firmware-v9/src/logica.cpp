#include "logica.h"
#include "porta.h"
#include "porteiro.h"

void iniciarLogica() {
  if (souPortaria()) {
    portaria::iniciar();
  } else if (souPorta()) {
    porta::iniciar();
  }
}

void atualizarLogica(unsigned long agora) {
  if (souPortaria()) {
    portaria::atualizar(agora);
  } else if (souPorta()) {
    porta::atualizar(agora);
  }
}

void tratarMensagem(Papel origem, char tipo, const char* dados, unsigned long agora) {
  if (souPortaria()) {
    portaria::tratarMensagem(origem, tipo, dados, agora);
  } else if (souPorta()) {
    porta::tratarMensagem(origem, tipo, dados, agora);
  }
}

void colocarEmEstadoSeguro() {
  if (souPortaria()) {
    portaria::colocarEmEstadoSeguro();
  } else if (souPorta()) {
    porta::colocarEmEstadoSeguro();
  }
}

bool saidaAcionada() {
  if (souPortaria()) return portaria::saidaAcionada();
  if (souPorta()) return porta::saidaAcionada();
  return false;
}

bool portaEmUso() { return souPorta() && (porta::saidaAcionada() || porta::sensorDaPorta().ativa()); }

bool condicaoCritica() {
  if (souPortaria()) return portaria::condicaoCritica(millis());
  if (souPorta()) return porta::condicaoCritica();
  return false;
}

void logicaJson(JsonEscritor& j, unsigned long agora) {
  if (souPortaria()) {
    portaria::json(j, agora);
  } else if (souPorta()) {
    porta::json(j, agora);
  }
}

void registrarRotasLogica(WebServer& servidor) {
  if (souPortaria()) {
    portaria::registrarRotas(servidor);
  } else if (souPorta()) {
    porta::registrarRotas(servidor);
  }
}
