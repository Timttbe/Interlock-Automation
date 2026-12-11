#pragma once
// LED de situação, botão BOOT, watchdog, reinício, modo seguro, confirmação do firmware novo e
// supervisão da memória.
//
// Modo seguro: se a placa reiniciar BOOTS_PARA_MODO_SEGURO vezes seguidas por falha (exceção,
// watchdog, queda de tensão) sem ficar ESTAVEL_MS ligada, o próximo boot não liga a comunicação
// entre as placas. A porta funciona sozinha, pela regra "sem comunicação", e a página e o OTA
// continuam no ar para corrigir. Sai do modo seguro pela página (reinicia normal) ou ao desligar
// da energia.
//
// Firmware novo (OTA): ele só é confirmado depois de ESTAVEL_MS rodando e conversando com outra placa
// (UDP ou ESP-NOW) ou com a rede no ar (Wi-Fi; sem Wi-Fi configurado, a rede própria). Se reiniciar
// antes, o bootloader volta para a versão anterior. Se em 5 min nada disso acontecer, ele mesmo pede
// a volta.

class JsonEscritor;

void iniciarSistema();  // logo depois de carregar a configuração: contador de boots e watchdog
void atualizarSistema(unsigned long agora);
// Reinicia daqui a ESPERA_REINICIO_MS (5 s), para dar tempo da resposta da página chegar. Com a porta
// liberada ou aberta, espera ela fechar e travar (no máximo 2 min): o reinício nunca trava a porta no
// meio de uma passagem. apagarTudo: padrão de fábrica, apagado de novo na hora de reiniciar.
void agendarReinicio(const char* motivo, bool apagarTudo = false);
const char* motivoDoReinicio();
// Primeiros segundos depois de ligar: ainda não deu tempo de saber o estado das outras placas.
bool iniciando();

bool modoSeguro();
void sairDoModoSeguro();  // zera o contador e reinicia normal
void sistemaJson(JsonEscritor& j);  // memória, boots, modo seguro e firmware, para /api/estado
