// Mensagens entre as placas, por UDP (porta PORTA_UDP) e ESP-NOW.
//
// Formato (texto, para dar para ler num analisador de rede):
//   ITL1|grupo|origem|sessão|seq|eco P,eco A,eco B|tipo|dados|assinatura
//     grupo       1 a 99; mensagens de outro grupo (outro conjunto de portas na mesma rede) são ignoradas
//     origem      P (portaria), A ou B
//     sessão      número sorteado quando a placa liga (8 dígitos hexa)
//     seq         contador de mensagens da sessão
//     eco         desafio de cada placa (ver sessao.h): no próprio lugar, a placa põe o dela; nos
//                 outros, devolve o último que viu de cada uma
//     tipo        E, Q, L, R, G ou C (ver protocolo.h)
//     dados       "chave=valor;chave=valor". A mensagem para uma placa só (todas menos o ESTADO)
//                 começa com o destino, "para=P", "para=A" ou "para=B"
//     assinatura  HMAC-SHA256 de tudo antes dela (até a última '|'), com a chave do grupo (32 hexa)
//
// Sem a chave do grupo ninguém consegue criar uma mensagem válida, e sessão + seq + desafio impedem
// que uma mensagem gravada da rede seja reenviada depois. O destino vai dentro da parte assinada:
// um "abrir" para a porta A nunca é aceito pela porta B, nem quando vai por broadcast. A chave é
// definida na página de cada placa (configuracao.h); sem ela, a placa não manda nem aceita
// mensagens e funciona sozinha.
//
// O estado vai por broadcast (255.255.255.255) a cada segundo, que também serve para as placas
// se acharem na rede. Pedidos, comandos e respostas vão direto para o IP da placa e são
// repetidos até a resposta chegar (ver porta.cpp e porteiro.cpp).
// Estado, abertura e resposta também vão por ESP-NOW com os mesmos bytes assinados.

#include "protocolo.h"
#include <WiFi.h>
#include <WiFiUdp.h>
#include <mbedtls/md.h>
#include "config.h"
#include "configuracao.h"
#include "radio_now.h"
#include "rede_wifi.h"
#include "registro.h"
#include "sessao.h"

namespace {

constexpr char PREFIXO[] = "ITL1|";
constexpr size_t TAM_MAX = 1400;  // cabe num pacote Wi-Fi sem fragmentar; a maior é a lista de contas
constexpr size_t BYTES_ASSINATURA = 16;  // primeiros 128 bits do HMAC-SHA256
constexpr size_t TAM_ASSINATURA = BYTES_ASSINATURA * 2;
constexpr unsigned long AVISO_REPETIDO_MS = 60000;
const IPAddress BROADCAST(255, 255, 255, 255);
// O estado da porta tem, no pior caso, 226 bytes mais a versão: com até 15 caracteres ele cabe no ESP-NOW
// (TAM_ESP_NOW = 250) e a versão cabe inteira no InfoPar::fw das outras placas.
static_assert(sizeof(FW_VERSAO) <= sizeof(InfoPar::fw), "FW_VERSAO longa demais: o estado da porta não caberia no ESP-NOW");

constexpr char TIPOS_ORDENADOS[] = "EQLC";

struct Par {
  InfoPar info;
  SessaoPar sessao;
  uint32_t ultimoPorTipo[sizeof(TIPOS_ORDENADOS) - 1] = {};
  uint32_t seqIp = 0;
  unsigned long ultimoUdp = 0;
  bool online = false;
  bool anunciaIp = false;  // mandou o IP assinado nesta sessão (9.x): daí em diante só ele ensina o IP
};

WiFiUDP udp;
bool udpAberto = false;
bool protocoloAtivo = false;
TratadorMensagem tratador = nullptr;
uint32_t minhaSessao = 0;
uint32_t meuDesafio = 0;  // vai no eco das outras placas; muda a cada sessão nova aceita (sessao.h)
uint32_t meuSeq = 0;
Par pares[NUM_PAPEIS];
uint32_t recusadas = 0;
unsigned long ultimoAvisoRecusa = 0;
bool avisouRecusa = false;
char conflito[16] = "";
unsigned long ultimoAvisoConflito = 0;
// Fora da pilha, porque são grandes. O programa roda numa linha só e um envio nunca acontece no
// meio de outro, então um de cada basta (um pacote recebido pode responder com um envio).
char entrada[TAM_MAX + 1];
char saida[TAM_MAX + 1];
// Quando saiu cada uma das últimas mensagens desta placa, pelo seq (seqVencido).
constexpr uint32_t REGISTRO_ENVIOS = 128;
unsigned long enviadaEm[REGISTRO_ENVIOS];

uint32_t sortearNaoZero() {
  uint32_t n;
  do {
    n = esp_random();
  } while (n == 0);
  return n;
}

// O que vai no eco para a placa i: o desafio dela, ou o desta placa no próprio lugar.
uint32_t eco(uint8_t i) { return i == indice(meuPapel()) ? meuDesafio : pares[i].sessao.desafioVisto; }

// Sem memória para o HMAC devolve false: nada sai assinado e nada é aceito.
bool assinar(const char* texto, size_t tamanho, char* saidaHex) {
  static const char HEXA[] = "0123456789abcdef";
  uint8_t mac[32];
  if (mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), reinterpret_cast<const uint8_t*>(chaveGrupo()),
                      strlen(chaveGrupo()), reinterpret_cast<const uint8_t*>(texto), tamanho, mac) != 0) {
    return false;
  }
  for (size_t i = 0; i < BYTES_ASSINATURA; i++) {
    saidaHex[2 * i] = HEXA[mac[i] >> 4];
    saidaHex[2 * i + 1] = HEXA[mac[i] & 0x0F];
  }
  saidaHex[TAM_ASSINATURA] = 0;
  return true;
}

// Compara sem parar na primeira diferença (não revela pelo tempo quantos caracteres batem).
bool iguais(const char* a, const char* b, size_t n) {
  uint8_t diferenca = 0;
  for (size_t i = 0; i < n; i++) diferenca |= a[i] ^ b[i];
  return diferenca == 0;
}

size_t montar(char* buf, size_t capacidade, char tipo, const char* dados) {
  meuSeq++;
  enviadaEm[meuSeq % REGISTRO_ENVIOS] = millis();
  int n = snprintf(buf, capacidade, "ITL1|%u|%c|%08x|%u|%08x,%08x,%08x|%c|%s|", static_cast<unsigned>(cfgRede.grupo),
                   codigoPapel(meuPapel()), static_cast<unsigned>(minhaSessao), static_cast<unsigned>(meuSeq),
                   static_cast<unsigned>(eco(0)), static_cast<unsigned>(eco(1)), static_cast<unsigned>(eco(2)), tipo,
                   dados);
  if (n <= 0 || static_cast<size_t>(n) + TAM_ASSINATURA + 1 > capacidade || !assinar(buf, n, buf + n)) return 0;
  return n + TAM_ASSINATURA;
}

bool usaEspNow(char tipo) {
  return tipo == MSG_ESTADO || tipo == MSG_PEDIDO || tipo == MSG_LIBERAR || tipo == MSG_RESPOSTA;
}

void transmitirUdp(const IPAddress& destino, const char* buf, size_t n) {
  if (!udpAberto || !wifiConectado()) return;
  if (!udp.beginPacket(destino, PORTA_UDP)) return;
  udp.write(reinterpret_cast<const uint8_t*>(buf), n);
  udp.endPacket();
}

bool lerNumero(const char* texto, int base, uint32_t& valor) {
  if (!*texto) return false;
  char* fim;
  unsigned long v = strtoul(texto, &fim, base);
  if (*fim) return false;
  valor = v;
  return true;
}

// Uma por hora: pelo ESP-NOW, outro Interlock no alcance com o mesmo grupo (e outra chave) manda o tempo todo,
// e um aviso por minuto tomaria o registro (o contador da página mostra todas).
constexpr unsigned long AVISO_RECUSA_MS = 3600000UL;

void aprenderIp(Par& par, const IPAddress& ip, uint32_t seq, unsigned long agora) {
  if (seq <= par.seqIp) return;
  par.info.ip = ip;
  par.seqIp = seq;
  par.ultimoUdp = agora;
}

void recusar(const char* de) {
  recusadas++;
  unsigned long agora = millis();
  if (!avisouRecusa || agora - ultimoAvisoRecusa >= AVISO_RECUSA_MS) {
    avisouRecusa = true;
    ultimoAvisoRecusa = agora;
    registrar("Mensagem com assinatura inválida vinda de %s: a chave do grupo é a mesma nas 3 placas?",
              de);
  }
}

void avisarConflito(const char* de) {
  unsigned long agora = millis();
  if (!conflito[0] || agora - ultimoAvisoConflito >= AVISO_REPETIDO_MS) {
    strlcpy(conflito, de, sizeof(conflito));
    ultimoAvisoConflito = agora;
    registrar("ATENÇÃO: a placa %s também está configurada como %s", conflito, nomeExibicao(meuPapel()));
  }
}

void processar(char* msg, const IPAddress* ip, unsigned long agora) {
  if (strncmp(msg, PREFIXO, sizeof(PREFIXO) - 1) != 0) return;  // não é do Interlock

  // Grupo primeiro: outro conjunto de portas na mesma rede é ignorado sem contar como recusa.
  char* fim;
  unsigned long grupo = strtoul(msg + sizeof(PREFIXO) - 1, &fim, 10);
  if (*fim != '|' || grupo != cfgRede.grupo) return;

  String endereco = ip ? ip->toString() : String("ESP-NOW");
  const char* de = endereco.c_str();
  char* barra = strrchr(msg, '|');
  if (!barra || strlen(barra + 1) != TAM_ASSINATURA) return;
  char esperada[TAM_ASSINATURA + 1];
  if (!assinar(msg, barra + 1 - msg, esperada)) return;
  if (!iguais(esperada, barra + 1, TAM_ASSINATURA)) {
    recusar(de);
    return;
  }
  *barra = 0;

  // Depois do grupo: origem|sessão|seq|ecos|tipo|dados (os dados nunca têm '|')
  char* campos[6];
  char* atual = fim + 1;
  for (int i = 0; i < 5; i++) {
    campos[i] = atual;
    char* b = strchr(atual, '|');
    if (!b) return;
    *b = 0;
    atual = b + 1;
  }
  campos[5] = atual;

  Papel origem;
  uint32_t sessao, seq;
  unsigned ecos[NUM_PAPEIS];
  if (strlen(campos[0]) != 1 || !papelDoCodigo(campos[0][0], origem)) return;
  if (!lerNumero(campos[1], 16, sessao) || !lerNumero(campos[2], 10, seq)) return;
  if (sscanf(campos[3], "%8x,%8x,%8x", &ecos[0], &ecos[1], &ecos[2]) != 3) return;
  if (strlen(campos[4]) != 1) return;
  char tipo = campos[4][0];
  if (!ip && !usaEspNow(tipo)) return;
  const char* dados = campos[5];

  if (origem == meuPapel()) {
    if (sessao != minhaSessao) avisarConflito(de);  // outra placa configurada com o mesmo papel
    return;
  }
  // Mensagem para outra placa (enviarPara pode ter mandado por broadcast): não é para esta.
  if (tipo != MSG_ESTADO) {
    char para[4];
    if (!campoTexto(dados, "para", para, sizeof(para)) || strlen(para) != 1 || para[0] != codigoPapel(meuPapel())) {
      return;
    }
  }

  Par& par = pares[indice(origem)];
  if (tipo != MSG_ESTADO && sessao != par.sessao.sessao) return;  // só ESTADO estabelece uma sessão
  Aceite aceite = avaliarMensagem(par.sessao, meuDesafio, sessao, seq, ecos[indice(meuPapel())], ecos[indice(origem)]);
  // O estado traz, assinado, o IP de quem mandou: uma cópia que chega por UDP de outro IP (alguém na rede
  // reenviando o que viu no ar) não ensina o IP. De quem já mandou o campo nesta sessão, só ele ensina;
  // de uma 8.0.x (sem o campo), vale a origem do pacote.
  const uint32_t ipAnunciado = ip && tipo == MSG_ESTADO ? campoSemSinal(dados, "ip") : 0;
  auto ipConfere = [&] {
    return ip && (ipAnunciado ? ipAnunciado == static_cast<uint32_t>(*ip) : !par.anunciaIp);
  };
  if (!aceitou(aceite)) {
    if (ipAnunciado && sessao == par.sessao.sessao) par.anunciaIp = true;
    // A cópia UDP de uma mensagem que o ESP-NOW já trouxe (ele costuma chegar antes) não vale de novo, mas
    // ensina o IP: senão o IP some e tudo vai por broadcast. Só da janela de 32: uma gravação velha não serve.
    // Sem o IP assinado, só preenche um IP vazio ou confirma o mesmo; com ele, troca (DHCP mudou o IP).
    if (ipConfere() && aceite == Aceite::REPETIDA && sessao == par.sessao.sessao && par.sessao.ultimoSeq - seq < 32 &&
        (ipAnunciado || !static_cast<uint32_t>(par.info.ip) || par.info.ip == *ip)) {
      aprenderIp(par, *ip, seq, agora);
    }
    return;
  }

  if (aceite == Aceite::NOVA_SESSAO) {
    // Desafio novo: uma mensagem gravada antes desta não consegue mais abrir uma sessão (sessao.h).
    meuDesafio = sortearNaoZero();
    memset(par.ultimoPorTipo, 0, sizeof(par.ultimoPorTipo));
    par.seqIp = 0;
    par.info.ip = IPAddress();
    par.anunciaIp = false;
    registrar(par.info.conhecida ? "%s reiniciou e voltou a comunicar (%s)" : "%s encontrada na rede (%s)",
              nomeExibicao(origem), de);
    par.info.conhecida = true;
  }
  if (ipConfere()) aprenderIp(par, *ip, seq, agora);
  if (ipAnunciado) par.anunciaIp = true;
  const char* pos = strchr(TIPOS_ORDENADOS, tipo);
  if (pos) {
    uint32_t& ultimo = par.ultimoPorTipo[pos - TIPOS_ORDENADOS];
    if (seq <= ultimo) return;
    ultimo = seq;
  }
  if (!par.online && aceite != Aceite::NOVA_SESSAO) registrar("%s voltou a comunicar (%s)", nomeExibicao(origem), de);
  par.online = true;
  par.info.ultimoContato = agora;

  if (tipo == MSG_ESTADO) {
    par.info.rssi = campoNumero(dados, "rssi", 0);
    campoTexto(dados, "fw", par.info.fw, sizeof(par.info.fw));
    par.info.ligadaS = campoNumero(dados, "up", 0);
  }
  if (tratador) tratador(origem, tipo, dados, agora);
}

}  // namespace

void iniciarProtocolo(TratadorMensagem t) {
  tratador = t;
  // Sorteados com o rádio já ligado (o gerador do ESP32 é aleatório de verdade com o Wi-Fi ativo).
  minhaSessao = sortearNaoZero();
  meuDesafio = sortearNaoZero();
  if (!papelDefinido()) return;
  if (!chaveGrupoDefinida()) {
    registrar("Sem a chave do grupo: esta placa funciona sozinha até a chave ser definida na página");
    return;
  }
  protocoloAtivo = true;
  udpAberto = udp.begin(PORTA_UDP);
  if (!udpAberto) registrar("ERRO: não consegui abrir a porta UDP %u", PORTA_UDP);
}

void atualizarProtocolo(unsigned long agora) {
  if (!protocoloAtivo) return;
  // A porta UDP não abriu ao ligar (falta de memória para o socket?): tenta de novo, sem parar o resto.
  static unsigned long udpTentadoEm = 0;
  if (!udpAberto && agora - udpTentadoEm >= 5000) {
    udpTentadoEm = agora;
    udpAberto = udp.begin(PORTA_UDP);
    if (udpAberto) registrar("Porta UDP %u aberta", PORTA_UDP);
  }
  atualizarEspNow(agora);
  for (int i = 0; i < 8 && udpAberto; i++) {
    int tamanho = udp.parsePacket();
    if (tamanho <= 0) break;
    int lidos = udp.read(entrada, TAM_MAX);
    IPAddress de = udp.remoteIP();
    udp.clear();  // descarta o resto do pacote, se houver
    if (!wifiConectado() || lidos <= 0 || lidos != tamanho || memchr(entrada, 0, lidos)) continue;
    entrada[lidos] = 0;
    processar(entrada, &de, agora);
  }
  for (int i = 0; i < 8; i++) {
    int n = receberEspNow(entrada);
    if (!n) break;
    if (n < 0 || n > static_cast<int>(TAM_ESP_NOW) || memchr(entrada, 0, n)) continue;
    entrada[n] = 0;
    processar(entrada, nullptr, agora);
  }

  for (uint8_t i = 0; i < NUM_PAPEIS; i++) {
    Par& par = pares[i];
    if (agora - par.ultimoUdp >= SEM_COMUNICACAO_MS) par.info.ip = IPAddress();
    if (par.online && agora - par.info.ultimoContato >= SEM_COMUNICACAO_MS) {
      par.online = false;
      registrar("%s sem comunicação", nomeExibicao(static_cast<Papel>(i)));
    }
  }
}

// 'online' sai em atualizarProtocolo depois de SEM_COMUNICACAO_MS e não volta quando o millis() dá a volta.
bool parOnline(Papel p) { return p != meuPapel() && pares[indice(p)].online; }

const InfoPar& infoPar(Papel p) { return pares[indice(p)].info; }
uint32_t mensagensRecusadas() { return recusadas; }
const char* conflitoDePapel() { return conflito; }

uint32_t seqVencido(unsigned long prazoMs, unsigned long agora) {
  uint32_t s = meuSeq;
  // As mensagens saem em ordem: se uma saiu há prazoMs ou mais, as anteriores também. A diferença
  // com sinal não conta como velha uma mensagem enviada nesta volta do laço, depois de 'agora'.
  for (uint32_t k = 0; k < REGISTRO_ENVIOS && s; k++, s--) {
    if (static_cast<long>(agora - enviadaEm[s % REGISTRO_ENVIOS]) >= static_cast<long>(prazoMs)) return s;
  }
  return s;  // as que já saíram do registro contam como vencidas
}

bool seqRecente(uint32_t seq, unsigned long prazoMs, unsigned long agora) {
  return seq <= meuSeq && seq > seqVencido(prazoMs, agora);
}

uint32_t ultimoSeqDe(Papel p) { return pares[indice(p)].sessao.ultimoSeq; }
uint32_t meuUltimoSeq() { return meuSeq; }

void enviarPara(Papel destino, char tipo, const String& dados) {
  String completo = String("para=") + codigoPapel(destino) + ";" + dados;
  size_t n = montar(saida, sizeof(saida), tipo, completo.c_str());
  if (!n) return;
  const IPAddress& ip = pares[indice(destino)].info.ip;
  transmitirUdp(static_cast<uint32_t>(ip) ? ip : BROADCAST, saida, n);
  if (usaEspNow(tipo)) enviarEspNow(saida, n);
}

void enviarEstado(const String& dados, bool direto) {
  String completo = dados;
  completo += ";rssi=";
  completo += wifiConectado() ? WiFi.RSSI() : 0;
  completo += ";fw=" FW_VERSAO ";up=";
  completo += millis() / 1000;
  if (wifiConectado()) {
    completo += ";ip=";
    completo += static_cast<unsigned long>(static_cast<uint32_t>(WiFi.localIP()));
  }

  size_t n = montar(saida, sizeof(saida), MSG_ESTADO, completo.c_str());
  if (!n) return;
  transmitirUdp(BROADCAST, saida, n);
  enviarEspNow(saida, n);
  // A mesma mensagem direto: quem receber as duas descarta a segunda (mesmo seq).
  if (direto) {
    for (uint8_t i = 0; i < NUM_PAPEIS; i++) {
      Papel p = static_cast<Papel>(i);
      if (parOnline(p) && static_cast<uint32_t>(pares[i].info.ip)) transmitirUdp(pares[i].info.ip, saida, n);
    }
  }
}

bool AgendaEstado::hora(unsigned long agora, bool& direto) {
  unsigned long passou = agora - ultimo_;
  if (mudou_ && passou >= 50) {  // no máximo 20 por segundo, se o estado ficar mudando
    mudou_ = false;
    repeticoes_ = 2;
    direto = true;
  } else if (repeticoes_ && passou >= REPETICAO_ESTADO_MS) {
    repeticoes_--;
    direto = true;
  } else if (passou >= INTERVALO_ESTADO_MS) {
    direto = false;
  } else {
    return false;
  }
  ultimo_ = agora;
  return true;
}

bool campoTexto(const char* dados, const char* chave, char* valor, size_t tamanho) {
  size_t tamChave = strlen(chave);
  for (const char* p = dados; p && *p;) {
    if (strncmp(p, chave, tamChave) == 0 && p[tamChave] == '=') {
      const char* v = p + tamChave + 1;
      size_t n = strcspn(v, ";");
      if (n >= tamanho) n = tamanho - 1;
      memcpy(valor, v, n);
      valor[n] = 0;
      return true;
    }
    p = strchr(p, ';');
    if (p) p++;
  }
  if (tamanho) valor[0] = 0;
  return false;
}

long campoNumero(const char* dados, const char* chave, long padrao) {
  char v[16];
  if (!campoTexto(dados, chave, v, sizeof(v)) || !v[0]) return padrao;
  char* fim;
  long n = strtol(v, &fim, 10);
  return *fim ? padrao : n;
}

bool campoLogico(const char* dados, const char* chave) { return campoNumero(dados, chave, 0) == 1; }

Origem campoOrigem(const char* dados) {
  char codigo[4];
  campoTexto(dados, "ori", codigo, sizeof(codigo));
  return origemDoCodigo(codigo[0]);
}

Motivo campoMotivo(const char* dados) { return motivoDoNumero(campoNumero(dados, "mot", -1)); }

bool RespostaGuardada::repetida(Papel destino, uint32_t id) {
  if (id == 0 || id != id_) return false;
  enviarPara(destino, MSG_RESPOSTA, texto_);
  return true;
}

void RespostaGuardada::responder(Papel destino, uint32_t id, Motivo motivo) {
  char texto[48];
  snprintf(texto, sizeof(texto), "id=%u;ok=%d;mot=%d;byp=%d", static_cast<unsigned>(id), motivoLibera(motivo),
           static_cast<int>(motivo), motivo == Motivo::LIBERADO_BYPASS);
  id_ = id;
  texto_ = texto;
  enviarPara(destino, MSG_RESPOSTA, texto_);
}

uint32_t campoSemSinal(const char* dados, const char* chave) {
  char v[16];
  uint32_t n;
  if (!campoTexto(dados, chave, v, sizeof(v)) || !lerNumero(v, 10, n)) return 0;
  return n;
}

uint32_t campoId(const char* dados) { return campoSemSinal(dados, "id"); }

uint32_t novoId() { return sortearNaoZero(); }
