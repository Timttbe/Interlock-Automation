#pragma once
// Lógica do papel desta placa. As duas lógicas vão no mesmo firmware (porta.cpp + web_porta.cpp,
// porteiro.cpp + web_porteiro.cpp); logica.cpp chama a do papel salvo na NVS. Sem papel definido,
// nenhum pino de saída é configurado e nada é acionado.

#include "papel.h"

class JsonEscritor;
class WebServer;

void iniciarLogica();  // logo depois de carregar a configuração: saídas desligadas (porta travada)
void atualizarLogica(unsigned long agora);
void tratarMensagem(Papel origem, char tipo, const char* dados, unsigned long agora);
void colocarEmEstadoSeguro();  // antes de reiniciar: porta travada, buzzers desligados
bool saidaAcionada();          // porta liberada ou buzzer tocando
bool portaEmUso();             // porta (papel A ou B) liberada ou aberta: reiniciar agora atrapalharia a passagem
bool condicaoCritica();        // porta liberada, aberta ou em alarme: não é hora de gravar firmware

void logicaJson(JsonEscritor& j, unsigned long agora);  // parte do papel em /api/estado
void registrarRotasLogica(WebServer& servidor);         // rotas do papel (a página fica em web.cpp)
