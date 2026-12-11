// Simulador do Interlock: roda o firmware real das 3 placas (cada uma num namespace próprio, com
// a própria memória: ver dispositivo.inc) numa rede simulada, com relógio, pinos e perda de
// pacotes controlados. Cada cenário roda num processo novo (placas recém-ligadas):
//   simulador <número do cenário> [-v]     (-v mostra o registro de eventos das 3 placas)
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>
#include <random>
#include <string>
#include <vector>
#include "stubs/pre.h"
#include "config.h"  // pinos e níveis dos relés e buzzers do perfil de placa

enum { PORTARIA = 0, PA = 1, PB = 2 };
const char* NOMES[] = {"PORTARIA", "PORTA_A ", "PORTA_B "};

// Pinos do perfil de placa escolhido em rodar.sh (config/boards/<perfil>/perfil.h)
const int SENSOR = PINO_SENSOR, FACIAL = PINO_FACIAL, BOTAO = PINO_BOTAO, IMA = PINO_IMA;
const int BOTAO_A = PINO_BOTAO_A, BOTAO_B = PINO_BOTAO_B, CHAVE = PINO_CHAVE_BYPASS;
const int BUZZER_A = PINO_BUZZER_A, BUZZER_B = PINO_BUZZER_B;

typedef void (*FnVoid)();
typedef void (*FnRegra)(int);
typedef bool (*FnCriarConta)(const char*, const char*);
typedef bool (*FnApagarConta)(const char*);
typedef bool (*FnDefinirSenha)(const char*, const char*);
typedef bool (*FnConferirSenha)(const char*, const char*);
typedef uint32_t (*FnVersaoContas)();
typedef bool (*FnDefinirPermissoes)(const char*, int);
typedef int (*FnPermissoes)(const char*);
typedef void (*FnMensagemContas)(char*, int);
typedef bool (*FnReceberContas)(const char*);
typedef int (*FnInt)();

// Instâncias do firmware (dev_*.cpp). As "_r" são cópias novas para simular um reinício.
#define INSTANCIA_EXTERNA(n)                       \
  void n##_setup();                                \
  void n##_loop();                                 \
  void n##_regra(int);                             \
  bool n##_criarConta(const char*, const char*);   \
  bool n##_apagarConta(const char*);               \
  bool n##_definirSenha(const char*, const char*);  \
  bool n##_conferirSenha(const char*, const char*); \
  uint32_t n##_versaoContas();                     \
  void n##_restaurarAdmin();                       \
  void n##_bypassPagina(int);                      \
  void n##_tempoAbertura(int);                     \
  void n##_alarmeForcada(int);                     \
  void n##_gravarOperacaoV1(int);                  \
  bool n##_definirPermissoes(const char*, int);    \
  int n##_permissoes(const char*);                 \
  void n##_mensagemContas(char*, int);             \
  bool n##_receberContas(const char*);             \
  int n##_aberturaComoNa803();                     \
  int n##_contasComoNa803();                       \
  void n##_apagarNegadas();                        \
  void n##_listaMudadaPela803(const char*);
INSTANCIA_EXTERNA(porteiro)
INSTANCIA_EXTERNA(porteiro_r)
INSTANCIA_EXTERNA(porta_a)
INSTANCIA_EXTERNA(porta_a_r)
INSTANCIA_EXTERNA(porta_b)
struct Instancia {
  FnVoid setup, loop;
  FnRegra regra;
  FnCriarConta criarConta;
  FnApagarConta apagarConta;
  FnDefinirSenha definirSenha;
  FnConferirSenha conferirSenha;
  FnVersaoContas versaoContas;
  FnVoid restaurarAdmin;
  FnRegra bypassPagina;
  FnRegra tempoAbertura;
  FnRegra alarmeForcada;
  FnRegra gravarOperacaoV1;
  FnDefinirPermissoes definirPermissoes;
  FnPermissoes permissoes;
  FnMensagemContas mensagemContas;
  FnReceberContas receberContas;
  FnInt aberturaComoNa803, contasComoNa803;
  FnVoid apagarNegadas;
  FnApagarConta listaMudadaPela803;  // void, mas a mesma assinatura serve
  bool usada;
};
#define INSTANCIA(n)                                                                                         \
  {n##_setup, n##_loop, n##_regra, n##_criarConta, n##_apagarConta, n##_definirSenha, n##_conferirSenha, \
   n##_versaoContas, n##_restaurarAdmin, n##_bypassPagina, n##_tempoAbertura, n##_alarmeForcada,         \
   n##_gravarOperacaoV1, n##_definirPermissoes, n##_permissoes, n##_mensagemContas, n##_receberContas,                 \
   n##_aberturaComoNa803, n##_contasComoNa803, n##_apagarNegadas, (FnApagarConta)n##_listaMudadaPela803, false}
Instancia I_PORTEIRO = INSTANCIA(porteiro);
Instancia I_PORTEIRO_R = INSTANCIA(porteiro_r);
Instancia I_PORTA_A = INSTANCIA(porta_a);
Instancia I_PORTA_A_R = INSTANCIA(porta_a_r);
Instancia I_PORTA_B = INSTANCIA(porta_b);

SerialSim Serial;
EspSim ESP;
WiFiSim WiFi;

struct Pacote {
  unsigned long entrega;
  int destino;
  uint32_t origemIp;
  uint32_t destinoIp;
  std::string dados;
  uint8_t canalNow = 0;  // zero identifica UDP
};

struct Placa {
  Instancia* inst = nullptr;
  int entrada[40];
  int saida[40];
  bool wifi = true;
  uint8_t canal = 6;
  bool ligada = true;
  unsigned long bootEm = 0;
  unsigned long relogioInicial = 0;  // millis() da placa no boot (para testar o estouro do millis)
  std::deque<Pacote> caixa, caixaNow;
  std::vector<std::string> log;
};

Placa placas[3];
unsigned long agora = 0;
std::mt19937 rng(20261013);
double perda = 0.0;
double perdaNow = 0.0;
bool roteador = true, radioNow = true;  // como no firmware: ESP-NOW ligado com papel e chave
uint8_t canalRoteador = 6;
unsigned recebidosUdp = 0, recebidosNow = 0;
int latMin = 1, latMax = 6;
std::vector<Pacote> emTransito;
bool reterLiberar = false;  // segura os LIBERAR para a porta A (cenário do comando atrasado)
bool calarEstadoA = false;  // some com os ESTADO da porta A (os outros pacotes dela passam)
bool reterRespostaA = false;  // segura as RESPOSTA da portaria para a porta A (some com elas)
bool reterEstadoA = false;    // segura os ESTADO da porta A para a portaria (soltarEstadoAntigoA entrega o primeiro)
std::vector<Pacote> estadosRetidos;
int calarEstadoDe = -1, calarEstadoPara = -1;  // some com os ESTADO de uma placa para outra
const int TODAS = 9;                            // calarEstadoPara: para todas as outras
int calarRespostaDe = -1, calarRespostaPara = -1;  // some com as RESPOSTA de uma placa para outra
int replayNowDe = -1;  // o que esta placa manda à portaria por ESP-NOW volta por UDP de outro IP
const uint32_t IP_ESTRANHO = 10u | (99u << 24);  // 10.0.0.99: alguém na rede do prédio
bool flashQuebrada[3] = {};  // a gravação na NVS desta placa falha
int tentativasFlash[3] = {};
std::vector<Pacote> retidos;
// Segura os pacotes de um tipo ('E' estado, 'R' resposta...) de uma placa para outra, até soltarRetidos().
struct Retencao {
  int de = -1, para = -1;
  char tipo = 0;
  std::vector<Pacote> pacotes;
};
Retencao retencao[2];
bool verboso = false;
bool gravar = false;
std::vector<Pacote> gravados;
bool bypassEsperado = false;
unsigned long sobreposicaoAtual = 0, maiorSobreposicao = 0;
int falhas = 0, acertos = 0;

uint32_t ipDe(int d) { return 10u | (uint32_t(d + 1) << 24); }  // 10.0.0.1, .2, .3
double sorteio() { return std::uniform_real_distribution<double>(0, 1)(rng); }

unsigned long h_millis(int d) { return placas[d].relogioInicial + (agora - placas[d].bootEm); }
int h_digitalRead(int d, int p) { return placas[d].entrada[p]; }
void h_digitalWrite(int d, int p, int v) { placas[d].saida[p] = v; }
int h_wifi(int d) { return roteador && placas[d].wifi && placas[d].canal == canalRoteador; }

void h_udpEnviar(int d, uint32_t ip, const uint8_t* dados, size_t n) {
  if (!h_wifi(d)) return;
  std::string s(reinterpret_cast<const char*>(dados), n);
  if (gravar) gravados.push_back({0, -1, ipDe(d), ip, s});
  for (int k = 0; k < 3; k++) {
    if (k == d) continue;
    if (ip != 0xFFFFFFFFu && ip != ipDe(k)) continue;
    if (sorteio() < perda) continue;
    int lat = std::uniform_int_distribution<int>(latMin, latMax)(rng);
    emTransito.push_back({agora + lat, k, ipDe(d), ip, s});
  }
}
int h_udpReceber(int d, uint8_t* buf, size_t cap, uint32_t* de) {
  auto& c = placas[d].caixa;
  if (c.empty()) return 0;
  Pacote p = c.front();
  c.pop_front();
  size_t n = std::min(cap, p.dados.size());
  memcpy(buf, p.dados.data(), n);
  *de = p.origemIp;
  return static_cast<int>(p.dados.size());
}
void h_nowEnviar(int d, const char* dados, size_t n) {
  if (n > 250) {  // o firmware descarta: este tipo de mensagem nunca chegaria pelo ESP-NOW
    printf("  FALHOU quadro ESP-NOW de %zu bytes (máximo 250)\n", n);
    falhas++;
  }
  if (!radioNow || n > 250) return;
  for (int k = 0; k < 3; k++) {
    if (k == d || placas[d].canal != placas[k].canal || sorteio() < perdaNow) continue;
    int lat = std::uniform_int_distribution<int>(2, 10)(rng);
    emTransito.push_back({agora + lat, k, ipDe(d), 0xFFFFFFFFu, std::string(dados, n), placas[d].canal});
  }
}

int h_nowReceber(int d, char* dados, size_t cap) {
  auto& c = placas[d].caixaNow;
  if (c.empty()) return 0;
  const std::string& s = c.front().dados;
  int n = s.size() <= cap ? static_cast<int>(s.size()) : -1;
  if (n > 0) memcpy(dados, s.data(), n);
  c.pop_front();
  return n;
}

uint32_t h_aleatorio() { return rng(); }
void h_log(int d, const char* t) {
  placas[d].log.push_back(t);
  if (verboso) printf("        %7.3f %s %s", agora / 1000.0, NOMES[d], t);
}
void h_reiniciar(int d) { printf("        !! %s pediu reinício\n", NOMES[d]); }
bool otaPendente[3] = {};  // a placa liga com um firmware novo, ainda em teste
int h_otaPendente(int d) { return otaPendente[d]; }
int h_flashFalha(int d) {
  if (!flashQuebrada[d]) return 0;
  tentativasFlash[d]++;
  return 1;
}

HostApi API = {h_millis, h_digitalRead, h_digitalWrite, h_udpEnviar, h_udpReceber,
               h_nowEnviar, h_nowReceber, h_aleatorio, h_wifi, h_log, h_reiniciar, h_flashFalha, ipDe, h_otaPendente};
int atual = 0;  // placa que está rodando agora
namespace sim {
const HostApi* host() { return &API; }
int dispositivo() { return atual; }
}  // namespace sim

// Liga (ou "reinicia") a placa d com uma instância nova do firmware.
void carregar(int d, Instancia* inst, unsigned long relogioInicial = 0) {
  if (inst->usada) {
    printf("instância já usada: cada cenário só pode reiniciar uma vez cada placa\n");
    exit(2);
  }
  inst->usada = true;
  Placa& p = placas[d];
  p.inst = inst;
  p.caixa.clear();
  p.caixaNow.clear();
  p.log.clear();
  p.bootEm = agora;
  p.relogioInicial = relogioInicial;
  p.ligada = true;
  atual = d;
  inst->setup();
}

bool liberada(int d) { return placas[d].saida[IMA] == RELE_ATIVO_EM; }
bool buzzer(int porta) { return placas[PORTARIA].saida[porta == PA ? BUZZER_A : BUZZER_B] == BUZZER_ATIVO_EM; }

void passo() {
  agora++;
  std::vector<Pacote> reenvios;
  for (size_t i = 0; i < emTransito.size();) {
    if (emTransito[i].entrega <= agora) {
      const Pacote& p = emTransito[i];
      Placa& dst = placas[p.destino];
      Retencao* r = nullptr;
      for (Retencao& x : retencao)
        if (x.de >= 0 && p.origemIp == ipDe(x.de) && p.destino == x.para &&
            p.dados.find(std::string("|") + x.tipo + "|") != std::string::npos)
          r = &x;
      if (r) {
        r->pacotes.push_back(p);
      } else if (reterLiberar && p.destino == PA && p.dados.find("|L|") != std::string::npos) {
        retidos.push_back(p);
      } else if (calarEstadoA && p.origemIp == ipDe(PA) && p.dados.find("|E|") != std::string::npos) {
        // perdido
      } else if (reterEstadoA && p.origemIp == ipDe(PA) && p.destino == PORTARIA && p.dados.find("|E|") != std::string::npos) {
        estadosRetidos.push_back(p);
      } else if (reterRespostaA && p.destino == PA && p.dados.find("|R|") != std::string::npos) {
        // perdido
      } else if (calarEstadoDe >= 0 && p.origemIp == ipDe(calarEstadoDe) &&
                 (p.destino == calarEstadoPara || calarEstadoPara == TODAS) &&
                 p.dados.find("|E|") != std::string::npos) {
        // perdido
      } else if (calarRespostaDe >= 0 && p.origemIp == ipDe(calarRespostaDe) && p.destino == calarRespostaPara &&
                 p.dados.find("|R|") != std::string::npos) {
        // perdido
      } else if (dst.ligada) {
        if (p.canalNow && radioNow && p.canalNow == dst.canal) {
          dst.caixaNow.push_back(p);
          recebidosNow++;
          if (p.origemIp == ipDe(replayNowDe) && p.destino == PORTARIA)
            reenvios.push_back({agora + 1, PORTARIA, IP_ESTRANHO, ipDe(PORTARIA), p.dados});
        } else if (!p.canalNow && h_wifi(p.destino)) {
          dst.caixa.push_back(p);
          recebidosUdp++;
        }
      }
      emTransito.erase(emTransito.begin() + i);
    } else {
      i++;
    }
  }
  emTransito.insert(emTransito.end(), reenvios.begin(), reenvios.end());
  for (int d = 0; d < 3; d++) {
    if (!placas[d].ligada) continue;
    atual = d;
    placas[d].inst->loop();
  }
  // Monitor: as duas portas destravadas ao mesmo tempo sem bypass
  if (liberada(PA) && liberada(PB) && !bypassEsperado) {
    sobreposicaoAtual++;
    maiorSobreposicao = std::max(maiorSobreposicao, sobreposicaoAtual);
  } else {
    sobreposicaoAtual = 0;
  }
}
void rodar(unsigned long ms) {
  for (unsigned long i = 0; i < ms; i++) passo();
}
// Entrega na hora o que a retenção 'i' segurou (todos, ou só o mais novo) e esvazia; ela continua segurando.
void soltarRetidos(int i, bool soOMaisNovo) {
  std::vector<Pacote>& v = retencao[i].pacotes;
  for (size_t k = soOMaisNovo && !v.empty() ? v.size() - 1 : 0; k < v.size(); k++) {
    Placa& dst = placas[v[k].destino];
    (v[k].canalNow ? dst.caixaNow : dst.caixa).push_back(v[k]);
  }
  v.clear();
}

void reiniciarTudo(unsigned long relogioInicial = 0) {
  emTransito.clear();
  reterLiberar = false;
  calarEstadoA = false;
  reterRespostaA = false;
  reterEstadoA = false;
  estadosRetidos.clear();
  calarEstadoDe = calarEstadoPara = -1;
  calarRespostaDe = calarRespostaPara = -1;
  retidos.clear();
  replayNowDe = -1;
  for (int d = 0; d < 3; d++) flashQuebrada[d] = tentativasFlash[d] = otaPendente[d] = 0;
  perda = 0;
  bypassEsperado = false;
  maiorSobreposicao = sobreposicaoAtual = 0;
  for (int d = 0; d < 3; d++) {
    Placa& p = placas[d];
    for (int i = 0; i < 40; i++) {
      p.entrada[i] = 1;  // pull-up: nada acionado
      p.saida[i] = -1;
    }
    p.wifi = true;
  }
  placas[PA].entrada[SENSOR] = placas[PB].entrada[SENSOR] = 0;  // portas fechadas
  carregar(PORTARIA, &I_PORTEIRO, relogioInicial);
  carregar(PA, &I_PORTA_A, relogioInicial);
  carregar(PB, &I_PORTA_B, relogioInicial);
  rodar(8000);  // tempo de as placas se acharem
}

void regra(int d, bool liberar) {
  atual = d;
  placas[d].inst->regra(liberar);
}
void tempoAbertura(int d, int s) {  // como na página, só na memória (reiniciar volta ao gravado)
  atual = d;
  placas[d].inst->tempoAbertura(s);
}
void alarmeForcada(int d, int s) {  // como na página, e gravado (vale depois de reiniciar)
  atual = d;
  placas[d].inst->alarmeForcada(s);
}

void bypassPagina(bool ligar) {
  atual = PORTARIA;
  placas[PORTARIA].inst->bypassPagina(ligar);
}

// Contas: cada chamada roda "dentro" da placa d (as contas ficam na memória de cada uma).
bool criarConta(int d, const char* nome, const char* senha) {
  atual = d;
  return placas[d].inst->criarConta(nome, senha);
}
bool apagarConta(int d, const char* nome) {
  atual = d;
  return placas[d].inst->apagarConta(nome);
}
bool definirSenha(int d, const char* nome, const char* senha) {
  atual = d;
  return placas[d].inst->definirSenha(nome, senha);
}
bool senhaConfere(int d, const char* nome, const char* senha) {
  atual = d;
  return placas[d].inst->conferirSenha(nome, senha);
}
uint32_t versaoContas(int d) {
  atual = d;
  return placas[d].inst->versaoContas();
}
bool definirPermissoes(int d, const char* nome, int permissoes) {
  atual = d;
  return placas[d].inst->definirPermissoes(nome, permissoes);
}
int permissoes(int d, const char* nome) {
  atual = d;
  return placas[d].inst->permissoes(nome);
}
void restaurarAdmin(int d) {
  atual = d;
  placas[d].inst->restaurarAdmin();
}

void acionar(int d, int pino, unsigned long ms = 150) {
  placas[d].entrada[pino] = 0;
  rodar(ms);
  placas[d].entrada[pino] = 1;
}
void porta(int d, bool aberta) { placas[d].entrada[SENSOR] = aberta ? 1 : 0; }
void desligar(int d) {  // sem energia: a placa para e os relés e buzzers soltam
  placas[d].ligada = false;
  for (int& s : placas[d].saida) s = -1;
}

size_t marca(int d) { return placas[d].log.size(); }
bool logTem(int d, const char* trecho, size_t desde = 0) {
  for (size_t i = desde; i < placas[d].log.size(); i++)
    if (placas[d].log[i].find(trecho) != std::string::npos) return true;
  return false;
}

void confere(bool ok, const char* descricao) {
  if (ok) {
    acertos++;
    printf("  ok     %s\n", descricao);
  } else {
    falhas++;
    printf("  FALHOU %s\n", descricao);
  }
}

void titulo(const char* t) { printf("\n== %s\n", t); }

// ---------------------------------------------------------------------------------------------

void cenarioInicio() {
  titulo("Inicialização: as placas se acham na rede");
  reiniciarTudo();
  confere(logTem(PORTARIA, "Porta A encontrada") && logTem(PORTARIA, "Porta B encontrada"), "portaria achou as duas portas");
  confere(logTem(PA, "Portaria encontrada") && logTem(PA, "Porta B encontrada"), "porta A achou a portaria e a porta B");
  confere(logTem(PA, "Funcionando com a portaria"), "porta A em modo 'com a portaria'");
  confere(!liberada(PA) && !liberada(PB), "nenhuma porta liberada ao ligar");
  const int releDesligado = RELE_ATIVO_EM == HIGH ? LOW : HIGH;
  confere(placas[PA].saida[IMA] == releDesligado && placas[PB].saida[IMA] == releDesligado,
          RELE_ATIVO_EM == HIGH ? "pinos dos relés dos ímãs em LOW desde que a placa ligou"
                                : "pinos dos relés dos ímãs em HIGH desde que a placa ligou");
  confere(!buzzer(PA) && !buzzer(PB), "buzzers desligados");
  const int desligado = BUZZER_ATIVO_EM == HIGH ? LOW : HIGH;
  confere(placas[PORTARIA].saida[BUZZER_A] == desligado && placas[PORTARIA].saida[BUZZER_B] == desligado,
          BUZZER_ATIVO_EM == HIGH ? "pinos dos buzzers em LOW desde que a placa ligou"
                                  : "pinos dos buzzers em HIGH desde que a placa ligou");
}

void cenarioIntertravamento() {
  titulo("Facial na A libera; B fica bloqueada enquanto A está liberada ou aberta");
  reiniciarTudo();
  acionar(PA, FACIAL);
  confere(liberada(PA), "facial A: porta A liberada");
  confere(logTem(PORTARIA, "Porta A liberada (facial)"), "portaria registrou a liberação da A");
  size_t m = marca(PB);
  acionar(PB, FACIAL);
  confere(!liberada(PB), "facial B com A liberada: B continua travada");
  confere(logTem(PB, "destravada", m), "B registrou o motivo (outra porta destravada)");

  porta(PA, true);  // alguém abre a A
  rodar(6000);      // tempo de abertura acaba com a porta ainda aberta
  confere(!liberada(PA), "tempo acabou: eletroímã da A volta a travar");
  m = marca(PB);
  acionar(PB, BOTAO);
  confere(!liberada(PB), "A ainda aberta depois do tempo: B continua bloqueada");
  confere(logTem(PB, "aberta", m), "motivo: a outra porta está aberta");

  porta(PA, false);
  rodar(300);
  acionar(PB, BOTAO);
  confere(liberada(PB), "A fechou: botão da B libera a B");
}

void cenarioTravarAoFechar() {
  titulo("Trava assim que a porta abre e fecha (sem esperar o tempo de abertura)");
  reiniciarTudo();
  acionar(PA, FACIAL);
  porta(PA, true);
  rodar(1000);
  porta(PA, false);
  rodar(200);
  confere(!liberada(PA), "A travou ao fechar, antes dos 5 s");
  acionar(PB, FACIAL);
  confere(liberada(PB), "B já pode abrir");
}

void cenarioAlarme() {
  titulo("Porta aberta por mais de 60 s: buzzer na portaria até fechar");
  reiniciarTudo();
  acionar(PA, FACIAL);
  porta(PA, true);
  rodar(59000);
  confere(!buzzer(PA), "59 s: buzzer ainda desligado");
  rodar(2000);
  confere(buzzer(PA), "61 s: buzzer da porta A tocando");
  confere(!buzzer(PB), "buzzer da porta B desligado");
  porta(PA, false);
  rodar(300);
  confere(!buzzer(PA), "porta fechou: buzzer desligou");

  porta(PA, true);
  rodar(61000);
  confere(buzzer(PA), "de novo em alarme");
  size_t m = marca(PORTARIA);
  desligar(PA);  // a placa da A some no meio do alarme (energia, rádio)
  rodar(8000);
  confere(buzzer(PA), "a A sumiu tocando: o buzzer segue");
  confere(logTem(PORTARIA, "sem comunicação durante o alarme", m), "a portaria registra");
  porta(PA, false);
  carregar(PA, &I_PORTA_A_R);  // a A volta (religou) com a porta fechada
  rodar(3000);
  confere(!buzzer(PA), "a A voltou fechada: o buzzer desliga");
}

void cenarioBotoesPortaria() {
  titulo("Botões da portaria seguem o intertravamento");
  reiniciarTudo();
  acionar(PORTARIA, BOTAO_A);
  confere(liberada(PA), "botão A da portaria libera a A");
  acionar(PORTARIA, BOTAO_B);
  confere(!liberada(PB), "botão B com A liberada: B continua travada");
  rodar(5500);
  acionar(PORTARIA, BOTAO_B);
  confere(liberada(PB), "A travou: botão B libera a B");
}

void cenarioBypass() {
  titulo("Chave de bypass: as duas portas abrem juntas");
  reiniciarTudo();
  placas[PORTARIA].entrada[CHAVE] = 0;
  bypassEsperado = true;
  rodar(300);
  acionar(PA, FACIAL);
  porta(PA, true);
  acionar(PB, FACIAL);
  confere(liberada(PA) && liberada(PB), "com bypass, A e B liberadas ao mesmo tempo");
  porta(PA, false);
  rodar(6000);
  placas[PORTARIA].entrada[CHAVE] = 1;
  bypassEsperado = false;
  rodar(300);
  porta(PA, true);
  rodar(100);
  acionar(PB, FACIAL);
  confere(!liberada(PB), "bypass desligado e A aberta: B bloqueada de novo");

  // Chave e página mandam no mesmo bypass: vale o último comando.
  porta(PA, false);
  rodar(6000);
  placas[PORTARIA].entrada[CHAVE] = 0;  // chave ligada...
  rodar(300);
  bypassPagina(false);                  // ...e a página desliga
  rodar(300);
  porta(PA, true);
  rodar(100);
  acionar(PB, FACIAL);
  confere(!liberada(PB), "chave ligada e bypass desligado pela página: B bloqueada");
  porta(PA, false);
  rodar(6000);
  placas[PORTARIA].entrada[CHAVE] = 1;  // desligar e ligar a chave liga de novo
  rodar(300);
  placas[PORTARIA].entrada[CHAVE] = 0;
  bypassEsperado = true;
  rodar(300);
  acionar(PA, FACIAL);
  porta(PA, true);
  acionar(PB, FACIAL);
  confere(liberada(PA) && liberada(PB), "chave mexida depois da página: bypass ligado de novo");
}

void cenarioSimultaneos(int repeticoes, double perdaPacotes) {
  char t[160];
  snprintf(t, sizeof(t), "Facial na A e na B quase ao mesmo tempo (%d vezes, perda de %.0f%% dos pacotes)", repeticoes,
           perdaPacotes * 100);
  titulo(t);
  reiniciarTudo();
  perda = perdaPacotes;
  int duas = 0, nenhuma = 0, uma = 0;
  for (int i = 0; i < repeticoes; i++) {
    int atraso = std::uniform_int_distribution<int>(0, 15)(rng);
    int primeiro = sorteio() < 0.5 ? PA : PB, segundo = primeiro == PA ? PB : PA;
    placas[primeiro].entrada[FACIAL] = 0;
    rodar(atraso);
    placas[segundo].entrada[FACIAL] = 0;
    rodar(150);
    placas[PA].entrada[FACIAL] = placas[PB].entrada[FACIAL] = 1;
    rodar(700);  // dá tempo de um pedido sem resposta cair na decisão local
    bool a = liberada(PA), b = liberada(PB);
    if (a && b) duas++;
    else if (a || b) uma++;
    else nenhuma++;
    rodar(6000);  // tempo acabar
  }
  printf("         resultado: %d com uma porta liberada, %d com nenhuma, %d com as duas\n", uma, nenhuma, duas);
  confere(duas == 0, "nunca as duas liberadas");
  confere(maiorSobreposicao == 0, "nem por 1 ms as duas ficaram destravadas juntas");
  confere(perdaPacotes > 0 || nenhuma == 0, "sem perda de pacotes, sempre uma das duas abre");
}

void cenarioPortariaFora() {
  titulo("Portaria desligada: as portas se respeitam sozinhas");
  reiniciarTudo();
  placas[PORTARIA].ligada = false;
  rodar(6000);
  confere(logTem(PA, "sem a portaria, decidindo com a outra porta"), "porta A passou a decidir com a B");
  size_t m = marca(PA);
  acionar(PA, FACIAL);
  confere(liberada(PA), "facial A libera mesmo sem a portaria");
  confere(logTem(PA, "Porta liberada (facial)", m), "A registrou a liberação");
  acionar(PB, FACIAL);
  confere(!liberada(PB), "B não abre com a A liberada (sem a portaria)");
  rodar(6000);
  acionar(PB, FACIAL);
  confere(liberada(PB), "A travou: B abre");
}

void cenarioPortariaAcabouDeCair() {
  titulo("Portaria caiu agora há pouco: nega até ela ser dada como fora; depois as portas decidem");
  reiniciarTudo();
  placas[PORTARIA].ligada = false;
  rodar(500);
  size_t m = marca(PA);
  placas[PA].entrada[FACIAL] = 0;
  rodar(1200);
  placas[PA].entrada[FACIAL] = 1;
  confere(!liberada(PA), "portaria ainda parece no ar e não respondeu: A nega");
  confere(logTem(PA, "a portaria não respondeu", m), "A registrou o motivo");
  rodar(4000);
  acionar(PA, FACIAL);
  confere(liberada(PA), "5 s sem notícia da portaria: A decide com a B e libera");
}

void cenarioSimultaneosSemPortaria() {
  titulo("Sem a portaria: facial na A e na B no mesmo instante (40 vezes)");
  reiniciarTudo();
  placas[PORTARIA].ligada = false;
  rodar(6000);
  int duasFinal = 0, conflitos = 0;
  unsigned long pior = 0;
  for (int i = 0; i < 40; i++) {
    maiorSobreposicao = 0;
    size_t m = marca(PB), mA = marca(PA);
    int atraso = std::uniform_int_distribution<int>(0, 4)(rng);
    placas[PA].entrada[FACIAL] = 0;
    rodar(atraso);
    placas[PB].entrada[FACIAL] = 0;
    rodar(150);
    placas[PA].entrada[FACIAL] = placas[PB].entrada[FACIAL] = 1;
    rodar(300);
    if (liberada(PA) && liberada(PB)) duasFinal++;
    if (logTem(PB, "conflito", m) || logTem(PA, "conflito", mA)) conflitos++;
    pior = std::max(pior, maiorSobreposicao);
    rodar(6000);
  }
  printf("         resolvidos pela regra de conflito: %d; maior tempo com as duas destravadas: %lu ms\n", conflitos, pior);
  confere(duasFinal == 0, "depois de 300 ms nunca ficam as duas liberadas");
  confere(pior <= 20, "se as duas soltarem juntas, uma trava de novo em até 20 ms");
}

void cenarioSemPortariaComPerda() {
  titulo("Sem a portaria e com 25% de perda: facial na A e na B quase juntos (60 vezes)");
  reiniciarTudo();
  placas[PORTARIA].ligada = false;
  rodar(6000);
  perda = 0.25;
  int duasFinal = 0;
  unsigned long pior = 0;
  for (int i = 0; i < 60; i++) {
    maiorSobreposicao = 0;
    int atraso = std::uniform_int_distribution<int>(0, 10)(rng);
    placas[PA].entrada[FACIAL] = 0;
    rodar(atraso);
    placas[PB].entrada[FACIAL] = 0;
    rodar(150);
    placas[PA].entrada[FACIAL] = placas[PB].entrada[FACIAL] = 1;
    rodar(1500);
    if (liberada(PA) && liberada(PB)) duasFinal++;
    pior = std::max(pior, maiorSobreposicao);
    rodar(6000);
  }
  printf("         maior tempo com as duas destravadas: %lu ms\n", pior);
  confere(duasFinal == 0, "depois de 1,5 s nunca ficam as duas liberadas");
  confere(pior <= 400, "uma delas trava de novo em até 400 ms mesmo perdendo pacotes");
}

void cenarioBotaoPortariaContraFacial() {
  titulo("Botão A da portaria e facial da B quase juntos, 10% de perda (60 vezes)");
  reiniciarTudo();
  perda = 0.10;
  int duas = 0;
  for (int i = 0; i < 60; i++) {
    int atraso = std::uniform_int_distribution<int>(0, 20)(rng);
    bool portariaPrimeiro = sorteio() < 0.5;
    placas[portariaPrimeiro ? PORTARIA : PB].entrada[portariaPrimeiro ? BOTAO_A : FACIAL] = 0;
    rodar(atraso);
    placas[portariaPrimeiro ? PB : PORTARIA].entrada[portariaPrimeiro ? FACIAL : BOTAO_A] = 0;
    rodar(150);
    placas[PORTARIA].entrada[BOTAO_A] = placas[PB].entrada[FACIAL] = 1;
    rodar(1200);
    if (liberada(PA) && liberada(PB)) duas++;
    rodar(6000);
  }
  confere(duas == 0, "nunca as duas liberadas");
  confere(maiorSobreposicao == 0, "nem por 1 ms");
}

void cenarioIsoladas(bool liberarSemComunicacao) {
  titulo(liberarSemComunicacao ? "Rádio sem comunicação em todas (sem Wi-Fi e sem ESP-NOW), regra 'liberar'"
                                : "Rádio sem comunicação em todas (sem Wi-Fi e sem ESP-NOW), regra 'bloquear'");
  reiniciarTudo();
  regra(PORTARIA, liberarSemComunicacao);  // só na portaria: as portas copiam do estado dela
  rodar(2000);
  if (liberarSemComunicacao) {
    confere(logTem(PA, "Regra sem comunicação recebida da portaria: liberar") &&
                logTem(PB, "Regra sem comunicação recebida da portaria: liberar"),
            "as portas copiaram a regra da portaria");
  }
  for (int d = 0; d < 3; d++) placas[d].wifi = false;
  radioNow = false;
  bypassEsperado = liberarSemComunicacao;  // com 'liberar', as duas podem abrir: é o combinado
  rodar(6000);
  confere(logTem(PA, "isolada"), "porta A em modo isolada");
  acionar(PA, FACIAL);
  confere(liberada(PA) == liberarSemComunicacao, liberarSemComunicacao ? "A libera (ninguém fica preso)" : "A bloqueia");
  acionar(PORTARIA, BOTAO_B);
  confere(!liberada(PB), "botão da portaria não alcança a B (sem rede)");
  for (int d = 0; d < 3; d++) placas[d].wifi = true;
  radioNow = true;
  bypassEsperado = false;
  rodar(8000);
  confere(logTem(PA, "Funcionando com a portaria"), "Wi-Fi voltou: A volta a funcionar com a portaria");
  acionar(PORTARIA, BOTAO_B);
  confere(liberada(PB), "botão B da portaria volta a funcionar");
}

void cenarioReinicioPortaria() {
  titulo("Portaria reinicia: com ela no ar as portas nunca decidem sozinhas, e depois voltam para ela");
  reiniciarTudo();
  carregar(PORTARIA, &I_PORTEIRO_R);
  rodar(1000);
  acionar(PA, FACIAL);
  rodar(300);
  // Logo depois de ligar, a portaria só decide se já ouviu a outra porta; senão responde
  // "acabou de ligar" e a porta nega (antes, a porta decidia sozinha com a portaria no ar).
  bool negouIniciando = logTem(PORTARIA, "acabou de ligar");
  confere(liberada(PA) != negouIniciando, negouIniciando ? "portaria ainda sem notícia da B: A nega e pede para esperar"
                                                         : "portaria já ouviu a B: A abre pela portaria");
  rodar(8000);
  confere(logTem(PA, "Portaria reiniciou"), "A percebeu o reinício da portaria");
  acionar(PB, FACIAL);
  confere(liberada(PB), "depois do reinício, B abre normalmente");
  confere(logTem(PORTARIA, "Porta B liberada (facial)"), "pela portaria");
}

void cenarioRepeticao() {
  titulo("Ataque: mensagem 'abrir' gravada da rede e reenviada depois");
  reiniciarTudo();
  gravados.clear();
  gravar = true;
  acionar(PORTARIA, BOTAO_A);
  gravar = false;
  confere(liberada(PA), "botão A da portaria abriu a A (mensagens gravadas)");
  rodar(6000);
  confere(!liberada(PA), "A travou");
  int liberar = 0;
  for (auto& p : gravados) {
    if (p.dados.find("|L|") == std::string::npos) continue;
    liberar++;
    emTransito.push_back({agora + 1, PA, p.origemIp, p.destinoIp, p.dados});
  }
  rodar(200);
  printf("         %d mensagens LIBERAR reenviadas\n", liberar);
  confere(liberar > 0 && !liberada(PA), "reenvio da mensagem gravada não abre a porta");

  // Mensagem alterada: troca o grupo/conteúdo e mantém a assinatura antiga
  size_t m = marca(PA);
  for (auto& p : gravados) {
    if (p.dados.find("|L|") == std::string::npos) continue;
    std::string alterada = p.dados;
    size_t pos = alterada.find(";ori=");
    if (pos != std::string::npos) alterada[pos + 5] = 'F';
    emTransito.push_back({agora + 1, PA, p.origemIp, p.destinoIp, alterada});
    break;
  }
  rodar(200);
  confere(!liberada(PA) && logTem(PA, "assinatura inválida", m), "mensagem alterada é recusada (assinatura)");

  // Depois que a porta reinicia, a mensagem antiga também não vale
  carregar(PA, &I_PORTA_A_R);
  rodar(5000);
  for (auto& p : gravados)
    if (p.dados.find("|L|") != std::string::npos) emTransito.push_back({agora + 1, PA, p.origemIp, p.destinoIp, p.dados});
  rodar(200);
  confere(!liberada(PA), "nem depois de a porta reiniciar");
}

void cenarioComandoAtrasado() {
  titulo("'Abrir' da portaria preso na rede: a B espera a reserva acabar, e o atrasado é recusado");
  reiniciarTudo();
  reterLiberar = true;
  acionar(PORTARIA, BOTAO_A);
  confere(!liberada(PA), "o 'abrir' não chegou na A");
  rodar(350);
  acionar(PB, FACIAL);
  confere(!liberada(PB), "0,5 s depois: B negada, a portaria ainda segura a A");
  rodar(850);
  acionar(PB, FACIAL);
  confere(!liberada(PB), "1,5 s depois: B ainda negada (a A ainda poderia aceitar)");
  rodar(2350);
  acionar(PB, FACIAL);
  confere(liberada(PB), "4 s depois: a A mostrou que não aceita mais, e a B abre");
  rodar(6000);
  confere(!liberada(PB), "B travou");
  size_t m = marca(PA);
  reterLiberar = false;
  for (auto& p : retidos) emTransito.push_back({agora + 1, PA, p.origemIp, p.destinoIp, p.dados});
  printf("         %zu mensagens LIBERAR soltas uns 10 s depois\n", retidos.size());
  rodar(300);
  confere(!retidos.empty() && !liberada(PA) && logTem(PA, "atrasado", m), "o 'abrir' atrasado chega e a A recusa");
  confere(maiorSobreposicao == 0, "nunca as duas destravadas juntas");
}

void cenarioEstadoPerdido() {
  titulo("Regra 'liberar' e só os estados da A se perdendo: a portaria segura a B enquanto a A pode aceitar");
  reiniciarTudo();
  regra(PORTARIA, true);
  rodar(2000);
  calarEstadoA = true;
  rodar(6000);  // a A fica sem comunicação para as outras, mas o pedido dela ainda chega
  acionar(PA, FACIAL);
  confere(liberada(PA), "o pedido da A chega e a A abre");
  acionar(PB, FACIAL);
  confere(!liberada(PB), "logo depois: B negada, mesmo com a regra 'liberar'");
  confere(maiorSobreposicao == 0, "nunca as duas destravadas juntas enquanto a A ainda podia aceitar");
}

void cenarioPortaForcada() {
  titulo("Porta forçada (ou fio do sensor rompido): alarme na portaria em 3 s; empurrar no fim da liberação não conta");
  reiniciarTudo();
  alarmeForcada(PA, 3);  // alarme de porta forçada ligado na página
  size_t m = marca(PA);
  porta(PA, true);
  rodar(300);
  confere(logTem(PA, "abriu sem estar liberada", m), "A registrou abertura sem liberação");
  acionar(PB, FACIAL);
  confere(!liberada(PB), "B bloqueada enquanto A está aberta");
  rodar(2000);
  confere(!buzzer(PA), "2,5 s: ainda sem alarme");
  rodar(1000);
  confere(buzzer(PA) && logTem(PA, "ALARME: porta aberta sem liberação", m), "3,5 s: alarme de porta forçada na portaria");
  porta(PA, false);
  rodar(300);
  confere(!buzzer(PA), "fechou: alarme encerrado");

  acionar(PA, FACIAL);  // liberada por 5 s, e ninguém abre
  rodar(5000);
  confere(!liberada(PA), "o tempo acabou e a A travou");
  m = marca(PA);
  porta(PA, true);  // empurrou no instante do fim: o eletroímã ainda não segurou
  rodar(5000);
  confere(logTem(PA, "logo depois de travar", m) && !buzzer(PA), "abrir no fim da liberação não dá o alarme rápido");
  rodar(56000);
  confere(buzzer(PA), "mas aberta por mais de 60 s dá o alarme normal");
}

void cenarioPerdaPesada() {
  titulo("Wi-Fi ruim: 30% dos pacotes perdidos, uso normal");
  reiniciarTudo();
  perda = 0.30;
  int ok = 0;
  for (int i = 0; i < 20; i++) {
    int d = i % 2 ? PA : PB;
    acionar(d, FACIAL, 900);
    if (liberada(d)) ok++;
    rodar(6000);
  }
  printf("         %d de 20 aberturas liberadas\n", ok);
  confere(ok >= 18, "quase todas as aberturas funcionam mesmo perdendo 30% dos pacotes");
  confere(maiorSobreposicao == 0, "e nunca as duas ao mesmo tempo");
}

void cenarioContas() {
  titulo("Contas criadas na portaria são copiadas para as portas");
  reiniciarTudo();
  confere(senhaConfere(PA, "admin", "interlock123"), "de fábrica, a porta A aceita o admin com a senha de fábrica");
  confere(criarConta(PORTARIA, "joao", "123456"), "portaria cria a conta joao");
  rodar(3000);
  confere(!senhaConfere(PA, "joao", "123456"), "com o admin da portaria na senha de fábrica, a lista não vai para as portas");
  confere(definirSenha(PORTARIA, "admin", "Nova#123"), "primeiro acesso na portaria: senha nova do admin");
  rodar(3000);
  confere(senhaConfere(PA, "joao", "123456") && senhaConfere(PB, "joao", "123456"), "em 3 s, as duas portas aceitam joao");
  confere(senhaConfere(PA, "admin", "Nova#123") && !senhaConfere(PA, "admin", "interlock123"),
          "e o admin com a senha nova, não mais a de fábrica");
  confere(!senhaConfere(PA, "joao", "errada"), "senha errada continua recusada na porta");
  confere(versaoContas(PA) == versaoContas(PORTARIA) && versaoContas(PB) == versaoContas(PORTARIA),
          "as três placas ficam com a mesma versão das contas");
  confere(logTem(PA, "Contas atualizadas pela portaria"), "a porta registrou a cópia");

  placas[PB].wifi = false;  // a porta B fica fora da rede durante a mudança
  rodar(500);
  apagarConta(PORTARIA, "joao");
  criarConta(PORTARIA, "maria", "abcdef");
  rodar(3000);
  confere(!senhaConfere(PA, "joao", "123456") && senhaConfere(PA, "maria", "abcdef"), "porta A: joao saiu, maria entrou");
  confere(senhaConfere(PB, "joao", "123456"), "porta B, sem rede, continua com a cópia antiga");
  placas[PB].wifi = true;
  rodar(8000);
  confere(!senhaConfere(PB, "joao", "123456") && senhaConfere(PB, "maria", "abcdef"),
          "a rede voltou: a porta B recebe a lista nova sozinha");
  acionar(PA, FACIAL);
  confere(liberada(PA), "e o intertravamento segue normal (facial A libera)");

  // Troca de senha (Minha senha ou pelo admin): a conta mantém o nome e a senha nova vale nas 3,
  // também depois de a portaria reiniciar.
  rodar(10000);
  confere(definirSenha(PORTARIA, "admin", "Outra#456"), "portaria troca a senha do admin");
  confere(senhaConfere(PORTARIA, "admin", "Outra#456"), "portaria aceita o admin com a senha nova");
  confere(!senhaConfere(PORTARIA, "admin", "Nova#123"), "e recusa a antiga");
  rodar(3000);
  confere(senhaConfere(PA, "admin", "Outra#456") && senhaConfere(PB, "admin", "Outra#456"), "as portas recebem a senha nova");

  // Botão BOOT na portaria: lá o admin volta para a senha de fábrica, mas essa lista não vai para
  // as portas (qualquer um na rede faria o primeiro acesso delas).
  restaurarAdmin(PORTARIA);
  rodar(5000);
  confere(senhaConfere(PORTARIA, "admin", "interlock123"), "BOOT na portaria: admin com a senha de fábrica lá");
  confere(senhaConfere(PA, "admin", "Outra#456") && !senhaConfere(PA, "admin", "interlock123") &&
              senhaConfere(PB, "admin", "Outra#456"),
          "as portas continuam com a senha de antes");
  confere(definirSenha(PORTARIA, "admin", "Mais#789"), "primeiro acesso de novo na portaria");
  rodar(3000);
  confere(senhaConfere(PA, "admin", "Mais#789") && senhaConfere(PA, "maria", "abcdef"),
          "a senha nova chega nas portas, com as outras contas");

  carregar(PORTARIA, &I_PORTEIRO_R);
  rodar(8000);
  confere(senhaConfere(PORTARIA, "admin", "Mais#789") && senhaConfere(PORTARIA, "maria", "abcdef"),
          "depois de reiniciar, a portaria continua com a senha nova e as outras contas");
  confere(senhaConfere(PA, "admin", "Mais#789"), "e as portas também");
}

void cenarioEstouroMillis() {
  titulo("millis() estourando (placas ligadas há 49,7 dias)");
  reiniciarTudo(0xFFFFFFFFul - 12000);  // o contador estoura uns 4 s depois de as placas se acharem
  acionar(PA, FACIAL);
  confere(liberada(PA), "facial A libera durante o estouro");
  rodar(6000);
  confere(!liberada(PA), "A travou depois do tempo (com o contador já estourado)");
  acionar(PB, FACIAL);
  confere(liberada(PB), "B libera normalmente");
  acionar(PA, FACIAL);
  confere(!liberada(PA), "intertravamento continua valendo");
}

void cenarioDestino() {
  titulo("Ataque: 'abrir' gravado da porta A e entregue na porta B");
  reiniciarTudo();
  gravados.clear();
  gravar = true;
  acionar(PORTARIA, BOTAO_A);
  gravar = false;
  confere(liberada(PA), "botão A da portaria abriu a A (mensagens gravadas)");
  rodar(6000);
  confere(!liberada(PA), "A travou de novo");
  // A B nunca recebeu essas mensagens (foram direto para a A): o seq delas ainda cabe na janela da B.
  size_t m = marca(PB);
  int entregues = 0;
  for (auto& p : gravados) {
    if (p.dados.find("|L|") == std::string::npos) continue;
    entregues++;
    emTransito.push_back({agora + 1, PB, p.origemIp, 0xFFFFFFFFu, p.dados});
  }
  rodar(200);
  printf("         %d mensagens LIBERAR da A entregues na B\n", entregues);
  confere(entregues > 0 && !liberada(PB), "a B descarta: a mensagem assinada diz que é para a A");
  confere(!logTem(PB, "Porta liberada", m), "e nem registra liberação");
}

void cenarioBypassDesliga() {
  titulo("Bypass desliga com as duas liberadas: o intertravamento volta na hora");
  reiniciarTudo();
  placas[PORTARIA].entrada[CHAVE] = 0;
  bypassEsperado = true;
  rodar(300);
  acionar(PA, FACIAL);
  acionar(PB, FACIAL);
  confere(liberada(PA) && liberada(PB), "com bypass, as duas liberadas (fechadas)");
  size_t m = marca(PB);
  placas[PORTARIA].entrada[CHAVE] = 1;
  rodar(400);  // chave (100 ms) + estado da portaria chegando nas portas
  bypassEsperado = false;
  confere(liberada(PA) && !liberada(PB), "bypass desligado: a B (fechada) cede e trava, a A segue");
  confere(logTem(PB, "o bypass desligou", m), "a B registra o motivo");
  rodar(6000);

  placas[PORTARIA].entrada[CHAVE] = 0;
  bypassEsperado = true;
  rodar(300);
  acionar(PA, FACIAL);
  porta(PA, true);
  acionar(PB, FACIAL);
  confere(liberada(PA) && liberada(PB), "de novo com bypass: A aberta e B liberada");
  placas[PORTARIA].entrada[CHAVE] = 1;
  rodar(400);
  bypassEsperado = false;
  confere(liberada(PA) && !liberada(PB), "bypass desligado com a A aberta: a B trava, a A termina a passagem");
  porta(PA, false);
  rodar(300);
  confere(!liberada(PA), "a A fechou e travou");
  confere(maiorSobreposicao == 0, "depois de desligar o bypass, nunca as duas destravadas juntas");
}

void cenarioComandoAntesDaResolucao() {
  titulo("'Abrir' da portaria preso enquanto a A abre por pedido próprio: chega depois e é recusado");
  reiniciarTudo();
  reterLiberar = true;
  acionar(PORTARIA, BOTAO_A);  // fica preso na rede
  rodar(10);
  acionar(PA, FACIAL);  // a A pede e a portaria libera de novo a mesma porta
  confere(liberada(PA), "o facial da A libera");
  porta(PA, true);
  rodar(100);
  porta(PA, false);
  rodar(150);
  confere(!liberada(PA), "a A abriu, fechou e travou");
  calarEstadoDe = PB;  // a A não fica sabendo da B
  calarEstadoPara = PA;
  acionar(PORTARIA, BOTAO_B);
  confere(!liberada(PB), "a portaria segura a B: o \"cmd\" do pedido não prova nada do 'abrir' preso");
  size_t m = marca(PA);
  reterLiberar = false;
  for (auto& p : retidos) emTransito.push_back({agora + 1, PA, p.origemIp, p.destinoIp, p.dados});
  printf("         %zu mensagens LIBERAR soltas %lu ms depois do botão A\n", retidos.size(), 10UL + 150 + 250 + 150);
  rodar(100);
  confere(!retidos.empty() && !liberada(PA) && logTem(PA, "atrasado", m), "o 'abrir' preso chega e a A recusa");
  rodar(3000);  // o estado da A já mostra (vel) que o 'abrir' venceu
  acionar(PORTARIA, BOTAO_B);
  confere(liberada(PB), "depois disso a portaria solta a B");
  confere(maiorSobreposicao == 0, "nunca as duas destravadas juntas");
}

void cenarioPedidoSemResposta() {
  titulo("Resposta da portaria perdida: a A desiste e a portaria mostra que ela não abriu");
  reiniciarTudo();
  reterRespostaA = true;
  size_t m = marca(PORTARIA);
  acionar(PA, FACIAL);
  rodar(1300);
  confere(!liberada(PA) && logTem(PA, "não respondeu"), "a A não abriu (portaria sem resposta)");
  confere(logTem(PORTARIA, "não abriu o pedido liberado", m), "a portaria registra que a A não abriu");
  reterRespostaA = false;
  rodar(3000);  // a reserva da A acabou: a B abre
  acionar(PB, FACIAL);
  confere(liberada(PB), "a B abre depois");
}

void cenarioRoteadorCai() {
  titulo("ESP-NOW: Wi-Fi de uma placa cai, depois o roteador sai do ar");
  radioNow = true;
  reiniciarTudo();
  placas[PA].wifi = false;
  rodar(6000);
  acionar(PA, FACIAL, 900);
  confere(liberada(PA) && logTem(PORTARIA, "Porta A liberada (facial)"), "A sem IP ainda pede e avisa a portaria");
  rodar(6000);

  roteador = false;
  perdaNow = 0.10;
  const unsigned udpAntes = recebidosUdp, nowAntes = recebidosNow;
  const size_t m = marca(PORTARIA);
  rodar(32000);
  acionar(PORTARIA, BOTAO_B, 900);
  confere(liberada(PB), "botão B da portaria libera pelo ESP-NOW");
  confere(!logTem(PORTARIA, "sem comunicação", m), "portaria recebe estados durante todo o corte");
  confere(recebidosUdp == udpAntes && recebidosNow > nowAntes && maiorSobreposicao == 0,
          "só ESP-NOW entregou pacotes durante o corte, sem liberar as duas");
}

void cenarioRoteadorCaiLiberada() {
  titulo("ESP-NOW: roteador cai durante uma passagem");
  radioNow = true;
  reiniciarTudo();
  acionar(PA, FACIAL);
  confere(liberada(PA), "A começou a passagem com o roteador ligado");
  roteador = false;
  porta(PA, true);
  rodar(300);
  confere(liberada(PA), "a queda não cortou a liberação");
  acionar(PORTARIA, BOTAO_B, 900);
  confere(!liberada(PB), "B fica travada durante a passagem");
  rodar(61000);
  confere(!liberada(PA) && buzzer(PA), "A segue aberta após travar e o alarme chega à portaria");
  acionar(PB, FACIAL, 900);
  confere(!liberada(PB), "B segue bloqueada com A aberta");
  porta(PA, false);
  rodar(300);
  acionar(PB, BOTAO, 900);
  confere(liberada(PB) && !buzzer(PA) && maiorSobreposicao == 0, "A fechou; B abre e o buzzer apaga");
}

void cenarioRoteadorMudaCanal() {
  titulo("ESP-NOW: roteador volta em outro canal");
  radioNow = true;
  reiniciarTudo();
  confere(definirSenha(PORTARIA, "admin", "Nova#123"), "senha da portaria fora do padrão");
  rodar(3000);
  roteador = false;
  confere(criarConta(PORTARIA, "maria", "abcdef"), "nova conta durante o corte");
  rodar(6000);
  confere(!senhaConfere(PA, "maria", "abcdef"), "a lista aguarda o UDP");

  roteador = true;
  canalRoteador = 11;
  placas[PORTARIA].canal = 11;
  rodar(6000);
  acionar(PORTARIA, BOTAO_A, 900);
  confere(!liberada(PA) && !liberada(PB), "durante a divisão, a portaria não alcança as portas");
  placas[PA].canal = 11;
  rodar(2000);
  acionar(PA, FACIAL, 900);
  confere(!liberada(PA), "A já alcança a portaria, mas B está sem comunicação");
  placas[PB].canal = 11;
  const unsigned udpAntes = recebidosUdp, nowAntes = recebidosNow;
  rodar(8000);
  acionar(PORTARIA, BOTAO_B, 900);
  confere(liberada(PB) && maiorSobreposicao == 0, "novo canal: a portaria voltou a liberar com intertravamento");
  confere(recebidosUdp > udpAntes && recebidosNow > nowAntes, "os dois caminhos entregam no novo canal");
  confere(senhaConfere(PA, "maria", "abcdef") && senhaConfere(PB, "maria", "abcdef"), "contas sincronizaram por UDP");
}

void cenarioOrdemDosCaminhos() {
  titulo("ESP-NOW: estado novo chega antes do comando, UDP traz a cópia");
  radioNow = true;
  reiniciarTudo();
  reterLiberar = true;
  acionar(PORTARIA, BOTAO_A);
  bypassPagina(true);
  rodar(100);
  bypassPagina(false);
  rodar(100);
  confere(!liberada(PA), "comando retido; estados mais novos já passaram");

  const Pacote* now = nullptr;
  const Pacote* udp = nullptr;
  for (const auto& p : retidos) {
    if (p.canalNow && !now) now = &p;
  }
  for (const auto& p : retidos) {
    if (now && !p.canalNow && p.dados == now->dados) udp = &p;
  }
  confere(now && udp, "as duas vias carregam exatamente o mesmo comando assinado");
  if (!now || !udp) return;
  const Pacote copiaUdp = *udp;
  auto respostas = [] {
    return std::count_if(gravados.begin(), gravados.end(), [](const Pacote& p) {
      return p.origemIp == ipDe(PA) && p.dados.find("|R|") != std::string::npos;
    });
  };
  gravar = true;
  placas[PA].caixaNow.push_back(*now);
  rodar(20);
  const auto n = respostas();
  confere(liberada(PA) && n == 1, "comando dentro da janela é aceito depois do estado novo");
  placas[PA].caixa.push_back(copiaUdp);
  rodar(20);
  gravar = false;
  confere(respostas() == n && !logTem(PA, "Liberação renovada") && maiorSobreposicao == 0,
          "a cópia não gera nova resposta nem nova liberação");
}

void cenarioSumiuNaPassagem() {
  titulo("Regra 'liberar' e a placa da A cai no meio da passagem: a B espera 30 s e a portaria avisa");
  reiniciarTudo();
  regra(PORTARIA, true);
  rodar(2000);
  acionar(PA, FACIAL);
  porta(PA, true);
  rodar(200);
  size_t m = marca(PORTARIA);
  desligar(PA);  // sem energia com a porta aberta
  rodar(6000);   // passa o prazo de notícia
  acionar(PB, FACIAL);
  confere(!liberada(PB), "a A sumiu aberta: mesmo com 'liberar', a B ainda espera");
  bool tocou = false;
  for (int k = 0; k < 50; k++) {
    rodar(50);
    tocou = tocou || buzzer(PA);
  }
  confere(tocou && logTem(PORTARIA, "com a porta aberta", m), "a portaria avisa com toques curtos no buzzer da A");
  rodar(30000);
  acionar(PB, FACIAL);
  confere(liberada(PB), "35 s depois vale a regra 'liberar': a B abre");
}

void cenarioEntradaPresa() {
  titulo("Facial e botão da portaria presos: a placa avisa no registro");
  reiniciarTudo();
  size_t m = marca(PA), mp = marca(PORTARIA);
  placas[PA].entrada[FACIAL] = 0;
  placas[PORTARIA].entrada[BOTAO_B] = 0;
  rodar(11000);
  confere(logTem(PA, "\"facial\" acionado há mais de 10 s", m), "a A registra o facial preso");
  confere(logTem(PORTARIA, "\"botão B da portaria\" acionado há mais de 10 s", mp), "a portaria registra o botão B preso");
  placas[PA].entrada[FACIAL] = 1;
  placas[PORTARIA].entrada[BOTAO_B] = 1;
  rodar(300);
  confere(logTem(PA, "\"facial\" voltou ao normal", m), "e quando ele solta");
}

void cenarioPortariaSomeNoPedido() {
  titulo("A portaria some da A no meio de um pedido: a A decide sozinha, e a portaria não diz que ela não abriu");
  reiniciarTudo();
  rodar(1500);
  int sozinha = 0, errado = 0;
  for (int k = 0; k < 8; k++) {  // a janela (portaria no ar ao pedir, fora no prazo) é de 1 s: varre o atraso
    size_t m = marca(PORTARIA), ma = marca(PA);
    calarEstadoDe = PORTARIA;
    calarEstadoPara = PA;
    reterRespostaA = true;
    rodar(3800 + 125 * k);
    acionar(PA, FACIAL);
    rodar(1500);
    bool abriu = liberada(PA);
    if (abriu && logTem(PA, "decidindo sem ela", ma)) sozinha++;
    if (abriu && logTem(PORTARIA, "não abriu o pedido liberado", m)) errado++;
    calarEstadoDe = calarEstadoPara = -1;
    reterRespostaA = false;
    rodar(10000);
  }
  printf("         %d de 8 vezes a A decidiu sozinha depois de pedir\n", sozinha);
  confere(sozinha > 0, "a A pediu, a portaria sumiu antes do prazo, e a A decidiu sozinha");
  confere(errado == 0, "a portaria nunca registra 'não abriu' para a A que abriu");
}

void cenarioBotaoDuasVezes() {
  titulo("Botão A da portaria duas vezes com as respostas da A se perdendo: a portaria não manda o segundo");
  reiniciarTudo();
  calarEstadoDe = calarRespostaDe = PA;  // a portaria não fica sabendo que a A liberou
  calarEstadoPara = calarRespostaPara = PORTARIA;
  size_t m = marca(PORTARIA);
  acionar(PORTARIA, BOTAO_A);
  confere(liberada(PA), "o primeiro 'abrir' libera a A");
  rodar(100);
  acionar(PORTARIA, BOTAO_A);  // o primeiro ainda espera a resposta
  rodar(100);
  calarRespostaDe = calarRespostaPara = -1;  // as respostas voltam a chegar
  rodar(400);
  acionar(PORTARIA, BOTAO_B);
  confere(!liberada(PB), "a B continua travada");
  confere(!logTem(PORTARIA, "recusou abrir", m), "a portaria segura a B sozinha (a reserva da A ficou)");
  confere(maiorSobreposicao == 0, "nunca as duas destravadas juntas");
}

void cenarioIpComEspNowNaFrente() {
  titulo("ESP-NOW chegando sempre antes do UDP: as placas seguem sabendo o IP uma da outra (UDP direto)");
  latMin = 20;  // o roteador segura o broadcast (celular em economia de energia); o ESP-NOW chega antes
  latMax = 30;
  reiniciarTudo();
  rodar(12000);  // bem mais que os 5 s sem UDP novo que apagam o IP
  gravar = true;
  acionar(PORTARIA, BOTAO_A);
  rodar(300);
  gravar = false;
  auto direto = [](int de, int para, const char* tipo) {
    return std::any_of(gravados.begin(), gravados.end(), [&](const Pacote& p) {
      return p.origemIp == ipDe(de) && p.destinoIp == ipDe(para) && p.dados.find(tipo) != std::string::npos;
    });
  };
  confere(liberada(PA), "a portaria libera a A");
  confere(direto(PORTARIA, PA, "|L|"), "o 'abrir' vai por UDP direto para a A, não por broadcast");
  confere(direto(PA, PORTARIA, "|R|"), "a resposta da A vai por UDP direto para a portaria");
}

void cenarioForcadaDepoisLiberada() {
  titulo("Porta forçada e logo liberada pela portaria: o alarme rápido continua");
  reiniciarTudo();
  alarmeForcada(PA, 3);  // alarme de porta forçada ligado na página
  rodar(1500);
  size_t m = marca(PA);
  porta(PA, true);  // abre sem estar liberada
  rodar(500);
  acionar(PORTARIA, BOTAO_A);
  confere(liberada(PA), "a portaria libera a A já aberta");
  rodar(3000);
  confere(buzzer(PA) && logTem(PA, "ALARME: porta aberta sem liberação", m), "a liberação não apaga a forçada: alarme em 3 s");
  porta(PA, false);
  rodar(1500);
  confere(!buzzer(PA), "fechou: alarme encerrado");
}

void cenarioCedeuEEmpurrou() {
  titulo("Bypass desliga, a B cede e alguém empurra logo depois: é forçada, não fim de passagem");
  reiniciarTudo();
  alarmeForcada(PB, 3);  // alarme de porta forçada ligado na página
  placas[PORTARIA].entrada[CHAVE] = 0;
  bypassEsperado = true;
  rodar(300);
  acionar(PA, FACIAL);
  acionar(PB, FACIAL);
  confere(liberada(PA) && liberada(PB), "com bypass, as duas liberadas");
  placas[PORTARIA].entrada[CHAVE] = 1;
  rodar(400);
  bypassEsperado = false;
  confere(liberada(PA) && !liberada(PB), "bypass desligado: a B cede");
  size_t m = marca(PB);
  porta(PB, true);  // alguém já empurrava a B
  rodar(3500);
  confere(buzzer(PB) && logTem(PB, "abriu sem estar liberada", m), "abrir logo depois de ceder dá o alarme rápido");
}

void cenarioComandoIncerto() {
  titulo("Regra 'liberar': a A recebe o 'abrir' e cai sem avisar ninguém; a portaria segura a B por 65 s");
  reiniciarTudo();
  regra(PORTARIA, true);
  rodar(2000);
  calarEstadoDe = calarRespostaDe = PA;  // a resposta e os estados da A se perdem
  calarEstadoPara = TODAS;
  calarRespostaPara = PORTARIA;
  acionar(PORTARIA, BOTAO_A);
  confere(liberada(PA), "a A liberou, sem ninguém ficar sabendo");
  desligar(PA);
  rodar(7000);  // A sem comunicação e o prazo do "abrir" vencido
  acionar(PB, FACIAL);
  confere(!liberada(PB), "a B espera: o 'abrir' pode ter aberto a A");
  rodar(29000);
  acionar(PB, FACIAL);
  confere(!liberada(PB), "36 s: a A pode ter mudado para 60 s de abertura sem a portaria saber");
  rodar(30000);
  acionar(PB, FACIAL);
  confere(liberada(PB), "65 s depois do 'abrir', vale a regra 'liberar'");
}

void cenarioSoABSabia() {
  titulo("Regra 'liberar': a A abre e cai, e só a B sabia; a B recusa o 'abrir' da portaria por 35 s");
  reiniciarTudo();
  regra(PORTARIA, true);
  rodar(2000);
  calarEstadoDe = PA;  // os estados da A não chegam à portaria
  calarEstadoPara = PORTARIA;
  porta(PA, true);
  rodar(300);
  desligar(PA);
  rodar(6000);
  size_t m = marca(PORTARIA);
  acionar(PORTARIA, BOTAO_B);
  rodar(200);
  confere(!liberada(PB) && logTem(PORTARIA, "recusou abrir", m), "a B recusa pela memória dela");
  rodar(30000);
  acionar(PORTARIA, BOTAO_B);
  confere(liberada(PB), "35 s depois, a B aceita");
}

void cenarioPortariaReiniciaSemAPorta() {
  titulo("Regra 'liberar': a portaria reinicia com a A fora do ar e só solta a B depois de 65 s");
  reiniciarTudo();
  regra(PORTARIA, true);
  rodar(2000);
  desligar(PA);
  carregar(PORTARIA, &I_PORTEIRO_R);
  regra(PORTARIA, true);  // o regra() do simulador não grava na flash
  rodar(7000);  // passou o "acabou de ligar" (5 s)
  acionar(PORTARIA, BOTAO_B);
  confere(!liberada(PB) && logTem(PORTARIA, "sem notícia recente da outra porta"), "sem nunca ter ouvido a A, a portaria segura a B");
  rodar(29000);
  acionar(PORTARIA, BOTAO_B);
  confere(!liberada(PB), "36 s: a A pode ter sido liberada logo antes, com o maior tempo de abertura (60 s)");
  rodar(30000);
  acionar(PORTARIA, BOTAO_B);
  confere(liberada(PB), "65 s depois de ligar, vale a regra 'liberar'");
}

void cenarioRecusaNaoSolta() {
  titulo("'Abrir' da A sem resposta, a portaria manda outro e a A recusa: a B espera o estado da A");
  reiniciarTudo();
  rodar(500);
  calarEstadoDe = calarRespostaDe = PA;  // a resposta e os estados da A se perdem
  calarEstadoPara = TODAS;
  calarRespostaPara = PORTARIA;
  acionar(PORTARIA, BOTAO_A);
  confere(liberada(PA), "a A liberou, sem ninguém ficar sabendo");
  rodar(1100);  // o primeiro comando vence (1 s) sem resposta
  calarRespostaDe = calarRespostaPara = -1;  // a recusa do segundo chega
  size_t m = marca(PORTARIA);
  acionar(PORTARIA, BOTAO_A);
  rodar(100);
  confere(logTem(PORTARIA, "recusou abrir", m), "a A recusa o segundo (atrasado)");
  acionar(PORTARIA, BOTAO_B);
  confere(!liberada(PB) && maiorSobreposicao == 0, "a B continua travada: nunca as duas destravadas");
}

void cenarioAlarmeReinicia() {
  titulo("A em alarme reinicia com a porta ainda aberta: o buzzer da portaria não para");
  reiniciarTudo();
  acionar(PA, FACIAL);
  porta(PA, true);
  rodar(61000);
  confere(buzzer(PA), "61 s aberta: buzzer tocando");
  size_t m = marca(PORTARIA);
  desligar(PA);  // queda rápida de energia na placa da A, com a porta aberta
  rodar(300);
  carregar(PA, &I_PORTA_A_R);
  bool parou = false;
  for (int k = 0; k < 100; k++) {
    rodar(50);
    parou = parou || !buzzer(PA);
  }
  confere(!parou && !logTem(PORTARIA, "alarme encerrado", m), "o buzzer segue tocando o tempo todo");
  porta(PA, false);
  rodar(1500);
  confere(!buzzer(PA), "a porta fechou: o buzzer desliga");
}

void cenarioAlarmeFechouSemAviso() {
  titulo("A em alarme fecha, mas o 'fechada' some; logo é liberada e aberta: o buzzer não toca na passagem");
  reiniciarTudo();
  alarmeForcada(PA, 3);  // alarme de porta forçada ligado na página
  porta(PA, true);  // aberta sem liberação
  rodar(4000);
  confere(buzzer(PA), "alarme de porta forçada na portaria");
  calarEstadoDe = PA;  // os estados da A somem: a portaria não fica sabendo que ela fechou
  calarEstadoPara = PORTARIA;
  porta(PA, false);
  rodar(300);
  acionar(PA, FACIAL);
  rodar(100);
  confere(liberada(PA), "a A pediu à portaria e foi liberada");
  porta(PA, true);
  rodar(300);
  calarEstadoDe = calarEstadoPara = -1;
  rodar(1500);
  confere(!buzzer(PA), "o estado que chega diz 'liberada e aberta': o buzzer desliga");
  porta(PA, false);
  rodar(1000);
  confere(!buzzer(PA), "a A fechou: buzzer desligado");
}

void cenarioCopiaDeOutroIp() {
  titulo("Alguém na rede reenvia por UDP, de outro IP, o que a A manda por ESP-NOW: a portaria segue com o IP da A");
  latMin = 20;  // ESP-NOW sempre antes do UDP, como no cenário 35
  latMax = 30;
  reiniciarTudo();
  rodar(4000);
  replayNowDe = PA;
  rodar(6000);
  gravar = true;
  acionar(PORTARIA, BOTAO_A);
  rodar(300);
  gravar = false;
  auto para = [](uint32_t ip) {
    return std::any_of(gravados.begin(), gravados.end(), [&](const Pacote& p) {
      return p.origemIp == ipDe(PORTARIA) && p.destinoIp == ip && p.dados.find("|L|") != std::string::npos;
    });
  };
  confere(liberada(PA), "a portaria libera a A");
  confere(para(ipDe(PA)) && !para(IP_ESTRANHO), "o 'abrir' vai por UDP para o IP da A, não para o de quem reenviou");
  perda = 1.0;  // 6 s sem UDP: a portaria esquece o IP da A, e a próxima cópia preencheria o vazio
  rodar(6000);
  perda = 0;
  rodar(3000);
  gravados.clear();
  gravar = true;
  rodar(5000);  // a A já travou
  acionar(PORTARIA, BOTAO_A);
  rodar(300);
  gravar = false;
  confere(para(ipDe(PA)) && !para(IP_ESTRANHO), "também com o IP vazio: o estado assinado diz o IP certo");
  // O IP vazio de novo, e desta vez a cópia reenviada é de um pedido, que não traz o IP assinado.
  perda = 1.0;
  rodar(6000);
  calarEstadoDe = PA;  // nenhum estado da A corrige o IP no meio
  calarEstadoPara = PORTARIA;
  latMin = latMax = 30;  // a cópia reenviada chega antes do UDP da própria A
  perda = 0;
  acionar(PA, FACIAL);
  rodar(300);
  gravados.clear();
  gravar = true;
  acionar(PORTARIA, BOTAO_A);
  rodar(300);
  gravar = false;
  confere(!para(IP_ESTRANHO), "um pedido reenviado de outro IP não ensina o IP: depois do estado assinado, só ele ensina");
}

void cenarioFlashFalha() {
  titulo("A flash da A falha ao gravar a regra: ela vale na memória e a gravação tenta de novo 1 vez por minuto");
  reiniciarTudo();
  rodar(2000);
  flashQuebrada[PA] = true;
  size_t m = marca(PA);
  regra(PORTARIA, true);
  rodar(2000);
  confere(logTem(PA, "recebida da portaria: liberar (ERRO", m), "a A adota a regra e avisa que a flash falhou");
  rodar(50000);
  confere(tentativasFlash[PA] == 1, "52 s depois: nenhuma tentativa a mais (o estado da portaria chega a cada 1 s)");
  rodar(10000);
  confere(tentativasFlash[PA] == 2, "62 s: tentou de novo uma vez");
  flashQuebrada[PA] = false;
  m = marca(PA);
  rodar(61000);
  confere(logTem(PA, "Regra sem comunicação gravada na flash", m), "a flash voltou: a regra é gravada");
  placas[PA].wifi = false;  // reinicia isolada: só a flash sabe da regra
  radioNow = false;
  desligar(PA);
  rodar(100);
  carregar(PA, &I_PORTA_A_R);
  rodar(66000);  // passa a espera de 65 s de quem nunca ouviu a outra porta
  acionar(PA, FACIAL);
  confere(liberada(PA), "reiniciada e isolada, a A abre pela regra \"liberar\" gravada");
}

void cenarioPortaReiniciaNaPassagem() {
  titulo("A reinicia liberada e aberta: volta travada, a B segue bloqueada e o alarme rápido toca");
  reiniciarTudo();
  alarmeForcada(PA, 3);  // alarme de porta forçada ligado na página
  acionar(PA, FACIAL);
  porta(PA, true);
  rodar(300);
  confere(liberada(PA), "A liberada e aberta");
  desligar(PA);
  rodar(100);
  carregar(PA, &I_PORTA_A_R);
  rodar(300);
  confere(!liberada(PA), "a A volta com o relé travado");
  acionar(PB, FACIAL);
  confere(!liberada(PB), "a B segue bloqueada pela A aberta");
  rodar(3500);
  confere(buzzer(PA), "A aberta sem liberação depois do reinício: alarme rápido");
  porta(PA, false);
  rodar(1500);
  acionar(PB, FACIAL);
  confere(liberada(PB) && !buzzer(PA) && maiorSobreposicao == 0, "a A fechou: a B abre e o alarme acaba");
}

void cenarioPortariaReiniciaDurantePedido() {
  titulo("A portaria reinicia no meio de um pedido da A (resposta perdida): a A não abre, e a B abre depois");
  reiniciarTudo();
  reterRespostaA = true;
  size_t m = marca(PA);
  acionar(PA, FACIAL);
  carregar(PORTARIA, &I_PORTEIRO_R);
  rodar(1500);
  confere(!liberada(PA), "a A não abre sem a resposta");
  confere(logTem(PA, "não respondeu", m), "a A registra que a portaria não respondeu");
  reterRespostaA = false;
  rodar(6000);
  acionar(PB, FACIAL);
  confere(liberada(PB) && maiorSobreposicao == 0, "a portaria nova libera a B; nunca as duas");
}

void cenarioCanalMudaDurantePassagem() {
  titulo("O roteador volta em outro canal com a A aberta, e as placas mudam uma de cada vez: a B não abre antes");
  reiniciarTudo();
  acionar(PA, FACIAL);
  porta(PA, true);
  rodar(300);
  roteador = false;
  rodar(1000);
  roteador = true;
  canalRoteador = 11;
  placas[PORTARIA].canal = 11;
  rodar(6000);
  acionar(PB, FACIAL, 900);
  confere(!liberada(PB), "só a portaria no canal novo: a B ouve a A aberta pelo canal velho");
  placas[PA].canal = 11;
  rodar(6000);
  acionar(PB, FACIAL, 900);
  confere(!liberada(PB), "a B sozinha no canal velho: lembra que a A estava aberta");
  placas[PB].canal = 11;
  porta(PA, false);
  rodar(2000);
  acionar(PB, FACIAL, 900);
  confere(liberada(PB) && maiorSobreposicao == 0, "todas no canal novo e a A fechada: a B abre");
}

void cenarioCadaCaminhoSozinho() {
  titulo("Só o ESP-NOW e depois só o UDP: cada caminho sozinho dá conta do uso normal");
  reiniciarTudo();
  perda = 1.0;  // todo UDP perdido
  unsigned nowAntes = recebidosNow;
  acionar(PA, FACIAL, 900);
  confere(liberada(PA), "sem UDP, a A abre pelo ESP-NOW");
  porta(PA, true);
  rodar(500);
  porta(PA, false);
  rodar(6000);
  confere(!buzzer(PA) && recebidosNow > nowAntes, "passagem normal, sem alarme");
  perda = 0.0;
  perdaNow = 1.0;  // todo ESP-NOW perdido
  unsigned udpAntes = recebidosUdp;
  acionar(PB, FACIAL, 900);
  confere(liberada(PB) && recebidosUdp > udpAntes && maiorSobreposicao == 0, "sem ESP-NOW, a B abre pelo UDP");
}

void cenarioFacialAtivoNoBoot() {
  titulo("A liga com o facial acionado: não abre sozinha, registra a entrada presa e volta a funcionar");
  reiniciarTudo();
  placas[PA].entrada[FACIAL] = 0;
  desligar(PA);
  rodar(100);
  carregar(PA, &I_PORTA_A_R);
  size_t m = marca(PA);
  bool abriu = false;
  for (int k = 0; k < 220; k++) {
    rodar(50);
    abriu = abriu || liberada(PA);
  }
  confere(!abriu, "a entrada já acionada ao ligar não libera a porta");
  confere(logTem(PA, "\"facial\" acionado há mais de", m), "a entrada presa vai para o registro");
  placas[PA].entrada[FACIAL] = 1;
  rodar(300);
  acionar(PA, FACIAL);
  confere(liberada(PA) && maiorSobreposicao == 0, "soltou e acionou de novo: a A abre");
}

void cenarioLiberadaPorMaisTempo() {
  titulo("Regra 'liberar', A liberada por 60 s e sem rádio (ligada): a portaria segura a B até o fim do tempo da A");
  reiniciarTudo();
  tempoAbertura(PA, 60);
  regra(PORTARIA, true);
  rodar(2000);
  calarEstadoDe = PA;  // a B não ouve a A: só a portaria sabe que ela foi liberada
  calarEstadoPara = PB;
  acionar(PA, FACIAL);
  rodar(300);
  confere(liberada(PA), "A liberada por 60 s");
  placas[PA].wifi = false;  // a A fica sem rádio nenhum, mas ligada e liberada
  placas[PA].canal = 1;
  rodar(40000);
  size_t m = marca(PORTARIA);
  acionar(PB, FACIAL);
  confere(!liberada(PB) && liberada(PA), "40 s: a A ainda está liberada, e a B espera");
  confere(logTem(PORTARIA, "sem notícia recente da outra porta", m), "quem segura é a portaria");
  rodar(26000);
  acionar(PB, FACIAL);
  confere(liberada(PB) && maiorSobreposicao == 0, "66 s: o tempo da A acabou; a B abre");
}

void cenarioLiberadaPorMaisTempoSemPortaria() {
  titulo("Regra 'liberar', sem a portaria, A liberada por 60 s e sem rádio: a B sozinha espera o tempo da A");
  reiniciarTudo();
  tempoAbertura(PA, 60);
  regra(PORTARIA, true);
  rodar(2000);
  acionar(PA, FACIAL);
  rodar(300);
  placas[PA].wifi = false;
  placas[PA].canal = 1;
  desligar(PORTARIA);
  rodar(40000);
  acionar(PB, FACIAL);
  confere(!liberada(PB) && liberada(PA), "40 s: a B espera o tempo da A");
  rodar(26000);
  acionar(PB, FACIAL);
  confere(liberada(PB) && maiorSobreposicao == 0, "66 s: a B abre");
}

void cenarioComandoIncertoTempoLongo() {
  titulo("Regra 'liberar': a A, com 60 s de abertura, recebe o 'abrir' e fica sem rádio; a portaria segura a B 65 s");
  reiniciarTudo();
  tempoAbertura(PA, 60);
  regra(PORTARIA, true);
  rodar(2000);
  calarEstadoDe = calarRespostaDe = PA;  // a resposta e os estados da A se perdem
  calarEstadoPara = TODAS;
  calarRespostaPara = PORTARIA;
  acionar(PORTARIA, BOTAO_A);
  confere(liberada(PA), "a A liberou, sem ninguém ficar sabendo");
  placas[PA].wifi = false;
  placas[PA].canal = 1;
  rodar(40000);
  acionar(PB, FACIAL);
  confere(!liberada(PB) && liberada(PA), "40 s: a A pode estar liberada; a B espera");
  rodar(26000);
  acionar(PB, FACIAL);
  confere(liberada(PB) && maiorSobreposicao == 0, "66 s: passou o tempo de abertura da A; a B abre");
}

void cenarioBotaoNaLiberacaoPropria() {
  titulo("A abre pelo facial e o porteiro aperta A antes de saber: o \"abrir\" renova, não volta como atrasado");
  reiniciarTudo();
  calarEstadoDe = PA;  // o estado "liberada" da A ainda não chegou à portaria
  calarEstadoPara = PORTARIA;
  acionar(PA, FACIAL);
  confere(liberada(PA), "a A abriu pelo facial");
  size_t m = marca(PORTARIA);
  acionar(PORTARIA, BOTAO_A);
  rodar(300);
  calarEstadoDe = calarEstadoPara = -1;
  confere(liberada(PA) && !logTem(PORTARIA, "atrasado", m), "a A aceita o \"abrir\" como renovação");
  rodar(1500);
  confere(!liberada(PB) && maiorSobreposicao == 0, "a B segue travada");
}

void cenarioPortariaReiniciaNaLiberacaoLonga() {
  titulo("Regra 'liberar': a portaria reinicia com a A liberada por 60 s e sem rádio; a B espera o maior tempo");
  reiniciarTudo();
  tempoAbertura(PA, 60);
  regra(PORTARIA, true);
  rodar(2000);
  calarEstadoDe = PA;  // a B não ouve a A: só a portaria segura a B
  calarEstadoPara = PB;
  acionar(PA, FACIAL);
  rodar(300);
  confere(liberada(PA), "A liberada por 60 s");
  placas[PA].wifi = false;  // sem rádio nenhum, mas ligada e liberada
  placas[PA].canal = 1;
  rodar(1000);
  desligar(PORTARIA);
  rodar(100);
  carregar(PORTARIA, &I_PORTEIRO_R);
  regra(PORTARIA, true);  // o regra() do simulador não grava na flash
  rodar(38000);
  size_t m = marca(PORTARIA);
  acionar(PB, FACIAL);
  confere(!liberada(PB) && liberada(PA), "38 s depois de ligar, sem nunca ter ouvido a A: a B espera");
  confere(logTem(PORTARIA, "sem notícia recente da outra porta", m), "quem segura é a portaria");
  rodar(28000);
  acionar(PB, FACIAL);
  confere(liberada(PB) && maiorSobreposicao == 0, "66 s depois de ligar (o maior tempo de abertura passou): a B abre");
}

void cenarioPortaReiniciaNaLiberacaoLonga() {
  titulo("Regra 'liberar', sem a portaria: a A reinicia com a B liberada por 60 s e sem rádio; a A espera o maior tempo");
  reiniciarTudo();
  tempoAbertura(PB, 60);
  regra(PORTARIA, true);
  rodar(2000);
  acionar(PB, FACIAL);
  rodar(300);
  placas[PB].wifi = false;
  placas[PB].canal = 1;
  desligar(PORTARIA);
  rodar(1000);
  desligar(PA);
  rodar(100);
  carregar(PA, &I_PORTA_A_R);  // a regra "liberar" que a A adotou está na flash dela
  rodar(38000);
  acionar(PA, FACIAL);
  confere(!liberada(PA) && liberada(PB), "38 s depois de ligar, sem nunca ter ouvido a B: a A espera");
  rodar(28000);
  acionar(PA, FACIAL);
  confere(liberada(PA) && maiorSobreposicao == 0, "66 s depois de ligar: a A abre");
}

void cenarioPortaReiniciaComPortariaSabendo() {
  titulo("Regra 'liberar': a B morreu travada há tempo e a A reinicia; vale o que a portaria sabe, a A abre logo");
  reiniciarTudo();
  regra(PORTARIA, true);
  rodar(2000);
  desligar(PB);  // travada e fechada: a portaria sabe que ela não estava ocupada
  rodar(40000);
  desligar(PA);
  rodar(100);
  carregar(PA, &I_PORTA_A_R);
  rodar(8000);  // passou o "acabou de ligar" (5 s)
  acionar(PA, FACIAL);
  confere(liberada(PA), "8 s depois de ligar, a portaria libera pela regra e a A não segura 65 s à toa");
}

void cenarioComandoIncertoTempoMudou() {
  titulo("Regra 'liberar': a A muda para 60 s e o estado novo se perde; com o \"abrir\" sem resposta, a portaria segura a B 65 s");
  reiniciarTudo();
  regra(PORTARIA, true);
  rodar(2000);  // a portaria ouviu a A com 5 s de abertura
  calarEstadoDe = calarRespostaDe = PA;
  calarEstadoPara = TODAS;
  calarRespostaPara = PORTARIA;
  tempoAbertura(PA, 60);  // mudou na página da A; ninguém fica sabendo
  acionar(PORTARIA, BOTAO_A);
  confere(liberada(PA), "a A liberou por 60 s, sem ninguém ficar sabendo");
  placas[PA].wifi = false;
  placas[PA].canal = 1;
  rodar(40000);
  acionar(PB, FACIAL);
  confere(!liberada(PB) && liberada(PA), "40 s: a A ainda está liberada; a B espera");
  rodar(26000);
  acionar(PB, FACIAL);
  confere(liberada(PB) && maiorSobreposicao == 0, "66 s: a B abre");
}

void soltarEstadoAntigoA() {  // entrega agora (por UDP) o estado mais antigo que ficou preso; os outros se perdem
  for (const Pacote& p : estadosRetidos) {
    if (p.canalNow) continue;
    placas[PORTARIA].caixa.push_back(p);  // direto na caixa: de volta à rede, ele ficaria preso de novo
    break;
  }
  estadosRetidos.clear();
}

void cenarioEstadoAtrasadoNaoApagaComando() {
  titulo("'Abrir' sem resposta e um estado da A de antes dele chega atrasado: a portaria não solta a B");
  reiniciarTudo();
  tempoAbertura(PA, 20);
  rodar(2000);
  calarEstadoDe = PA;  // a B não ouve a A
  calarEstadoPara = PB;
  calarRespostaDe = PA;  // e a resposta da A à portaria se perde
  calarRespostaPara = PORTARIA;
  reterEstadoA = true;  // os estados da A para a portaria ficam presos na rede
  rodar(1100);          // um estado da A ainda travada fica preso
  acionar(PORTARIA, BOTAO_A);
  confere(liberada(PA), "a A liberou por 20 s, sem a portaria ficar sabendo");
  rodar(6500);  // a A sumiu para a portaria: o 'abrir' fica incerto
  size_t m = marca(PORTARIA);
  soltarEstadoAntigoA();  // chega o estado velho, de antes do 'abrir'
  rodar(100);
  acionar(PORTARIA, BOTAO_B);
  rodar(300);
  confere(!liberada(PB) && liberada(PA), "regra 'bloquear': a B segue travada; o estado velho não prova que a A travou");
  confere(!logTem(PORTARIA, "Porta B liberada", m), "a portaria não liberou a B");
  reterEstadoA = false;  // a A volta de verdade, já travada: o estado novo prova o fim do "abrir"
  calarEstadoDe = calarRespostaDe = -1;
  rodar(15000);
  acionar(PORTARIA, BOTAO_B);
  rodar(300);
  confere(!liberada(PA) && liberada(PB) && maiorSobreposicao == 0, "a A voltou travada: a reserva acaba e a B abre");
}

void cenarioAlarmeForcadaPadrao() {
  titulo("Atualização da 8.0.3: os tempos gravados ficam, e a porta forçada só dá alarme no tempo de alarme");
  reiniciarTudo();
  atual = PA;
  placas[PA].inst->gravarOperacaoV1(20);  // como a 8.0.3 gravou: abertura de 20 s, alarme em 60 s
  desligar(PA);
  rodar(100);
  carregar(PA, &I_PORTA_A_R);
  rodar(1500);
  confere(!logTem(PA, "gravada inválida"), "o registro da 8.0.3 foi lido");
  acionar(PA, FACIAL);
  rodar(15000);
  confere(liberada(PA), "o tempo de abertura de 20 s ficou");
  rodar(6000);
  confere(!liberada(PA), "e acabou");
  rodar(3000);
  size_t m = marca(PA);
  porta(PA, true);  // forçada
  rodar(5000);
  confere(logTem(PA, "abriu sem estar liberada", m) && !buzzer(PA), "alarme de porta forçada desligado: 5 s sem buzzer");
  rodar(56000);
  confere(buzzer(PA) && logTem(PA, "ALARME: porta aberta há mais de 60 s", m), "o alarme vem no tempo de alarme");
  porta(PA, false);
  rodar(300);
  confere(!buzzer(PA), "fechou: alarme encerrado");
  atual = PA;
  alarmeForcada(PA, 3);  // salvar na 9.0.0 (grava "oper" e "forcada")
  confere(placas[PA].inst->aberturaComoNa803() == 20, "depois de salvar, a 8.0.3 (voltando o firmware) ainda lê os 20 s");
}

void cenarioOtaConfirmaPeloEspNow() {
  titulo("Firmware novo com o roteador fora: confirma conversando com as outras placas pelo ESP-NOW");
  reiniciarTudo();
  rodar(2000);
  roteador = false;
  desligar(PA);
  rodar(100);
  otaPendente[PA] = true;  // a A volta do OTA com o firmware novo e o roteador cai
  carregar(PA, &I_PORTA_A_R);
  rodar(30000);
  confere(!logTem(PA, "confirmado:"), "30 s: ainda em teste");
  rodar(31000);
  confere(logTem(PA, "confirmado:") && logTem(PA, "conversando com outra placa"), "60 s estável e falando com as outras: confirmado");
  acionar(PA, FACIAL);
  confere(liberada(PA), "e a A funciona pelo ESP-NOW");
}

void cenarioOtaSozinhoNaoConfirma() {
  titulo("Firmware novo sem roteador e sem as outras placas: não confirma e tenta voltar ao anterior em 5 min");
  reiniciarTudo();
  rodar(2000);
  roteador = false;
  desligar(PORTARIA);
  desligar(PB);
  desligar(PA);
  rodar(100);
  otaPendente[PA] = true;
  carregar(PA, &I_PORTA_A_R);
  rodar(299000);
  confere(!logTem(PA, "confirmado:") && !logTem(PA, "não confirmou"), "quase 5 min: nem confirmado, nem voltou");
  rodar(2000);
  confere(logTem(PA, "não confirmou") && !logTem(PA, "confirmado:"), "5 min: tenta voltar ao firmware anterior");
}

void cenarioPermissoes() {
  titulo("Permissões por conta: escolhidas na portaria, copiadas para as portas, guardadas na flash");
  const int ABRIR = 1, BYPASS = 2, TEMPOS = 4, REINICIAR = 8, TODAS = 15;
  reiniciarTudo();
  definirSenha(PORTARIA, "admin", "Nova#123");
  criarConta(PORTARIA, "joao", "123456");  // como as contas de antes: pode tudo
  rodar(3000);
  confere(permissoes(PA, "joao") == TODAS && permissoes(PB, "joao") == TODAS, "conta nova com tudo marcado: pode tudo nas portas");
  size_t m = marca(PORTARIA);
  confere(definirPermissoes(PORTARIA, "joao", ABRIR | TEMPOS), "o admin deixa joao só abrir e mudar os tempos");
  confere(logTem(PORTARIA, "Permissões de joao (simulador): abrir, bypass, tempos, reiniciar → abrir, tempos", m),
          "a portaria registra a mudança");
  atual = PORTARIA;
  confere(placas[PORTARIA].inst->contasComoNa803() == 1,
          "a lista gravada só tem nível 0 ou 1: voltando para a 8.0.3, a portaria manda listas que as portas aceitam");
  rodar(3000);
  confere(permissoes(PORTARIA, "joao") == (ABRIR | TEMPOS) && permissoes(PA, "joao") == (ABRIR | TEMPOS) &&
              permissoes(PB, "joao") == (ABRIR | TEMPOS),
          "as portas recebem as permissões novas");
  confere(!definirPermissoes(PORTARIA, "admin", 0) && permissoes(PA, "admin") == TODAS, "o admin segue podendo tudo");
  confere(permissoes(PA, "ninguem") == 0, "conta que não existe não pode nada");
  definirSenha(PORTARIA, "joao", "654321");
  rodar(3000);
  confere(senhaConfere(PA, "joao", "654321") && permissoes(PA, "joao") == (ABRIR | TEMPOS),
          "trocar a senha não muda as permissões");
  definirPermissoes(PORTARIA, "joao", 0);
  rodar(3000);
  confere(permissoes(PB, "joao") == 0 && senhaConfere(PB, "joao", "654321"), "sem nenhuma permissão: só entra e vê");
  definirPermissoes(PORTARIA, "joao", BYPASS | REINICIAR);
  rodar(5000);  // a porta pede a lista no máximo a cada 3 s
  confere(permissoes(PA, "joao") == (BYPASS | REINICIAR), "a A recebeu bypass e reiniciar");
  desligar(PA);
  rodar(100);
  carregar(PA, &I_PORTA_A_R);
  rodar(500);
  confere(permissoes(PA, "joao") == (BYPASS | REINICIAR), "a porta A reinicia e lê da flash as permissões");

  // Uma portaria na 8.0.3 manda a lista sem o campo "p": a porta aceita, e todos podem tudo, como antes.
  char msg[2000];
  atual = PORTARIA;
  placas[PORTARIA].inst->mensagemContas(msg, sizeof(msg));
  char* p = strstr(msg, ";p=");
  confere(p && strcmp(p, ";p=05") == 0, "a cópia leva as negadas, um dígito por conta: admin 0, joao 5 (abrir e tempos)");
  *p = 0;
  atual = PB;
  confere(placas[PB].inst->receberContas(msg) && permissoes(PB, "joao") == TODAS, "lista sem \"p\": aceita, e joao pode tudo");
  atual = PORTARIA;
  placas[PORTARIA].inst->mensagemContas(msg, sizeof(msg));
  strcat(msg, "0");  // um dígito a mais
  atual = PB;
  confere(!placas[PB].inst->receberContas(msg), "\"p\" com um dígito a mais: lista recusada");
  atual = PORTARIA;
  placas[PORTARIA].inst->mensagemContas(msg, sizeof(msg));
  p = strstr(msg, ",joao:0:");
  if (p) p[6] = '1';
  atual = PB;
  confere(p && !placas[PB].inst->receberContas(msg),
          "lista com outra conta de nível admin: recusada (só a primeira, o admin, tem esse nível)");
}

void cenarioPermissoesForaDePasso() {
  titulo("Permissões e a 8.0.3: porta atualizada depois da mudança, portaria que voltou e mudou a lista");
  const int ABRIR = 1, TEMPOS = 4, TODAS = 15;
  reiniciarTudo();
  definirSenha(PORTARIA, "admin", "Nova#123");
  criarConta(PORTARIA, "joao", "123456");
  definirPermissoes(PORTARIA, "joao", ABRIR | TEMPOS);
  rodar(5000);
  confere(permissoes(PA, "joao") == (ABRIR | TEMPOS), "a A recebeu as permissões de joao");

  // A porta A estava na 8.0.3 quando o admin mudou: tem a lista da versão certa, sem as permissões.
  atual = PA;
  placas[PA].inst->apagarNegadas();
  desligar(PA);
  rodar(100);
  carregar(PA, &I_PORTA_A_R);
  rodar(5000);
  confere(logTem(PA, "fora de passo com a lista: pedindo a cópia da portaria") &&
              permissoes(PA, "joao") == (ABRIR | TEMPOS),
          "a A atualizada da 8.0.3 pede a cópia da portaria (mesma versão) e recebe as permissões");

  // A portaria voltou para a 8.0.3, que criou maria: as portas recebem a lista dela, sem permissões (pode tudo).
  atual = PORTARIA;
  placas[PORTARIA].inst->listaMudadaPela803("maria");
  rodar(5000);
  confere(permissoes(PB, "joao") == TODAS && permissoes(PB, "maria") == TODAS,
          "com a portaria na 8.0.3, as portas deixam todos fazerem tudo, como antes");
  desligar(PORTARIA);
  rodar(100);
  carregar(PORTARIA, &I_PORTEIRO_R);
  rodar(8000);
  confere(logTem(PORTARIA, "fora de passo com a lista: usuários sem permissões"), "a portaria atualizada de novo vê");
  confere(permissoes(PORTARIA, "joao") == 0 && permissoes(PORTARIA, "maria") == 0 && permissoes(PORTARIA, "admin") == TODAS,
          "fora de passo, nenhum usuário pode nada até o admin marcar (o admin pode tudo)");
  confere(permissoes(PA, "joao") == 0 && permissoes(PB, "joao") == 0 && permissoes(PA, "maria") == 0 &&
              permissoes(PB, "maria") == 0,
          "a versão nova chega às portas: as três placas iguais");
  definirPermissoes(PORTARIA, "joao", ABRIR | TEMPOS);
  rodar(5000);
  confere(permissoes(PB, "joao") == (ABRIR | TEMPOS), "o admin marca de novo, e as portas recebem");
}

void cenarioPedidoEComandoNaMesmaPorta() {
  titulo("Pedido da A e botão A da portaria juntos: a recusa do botão não solta a reserva do pedido");
  reiniciarTudo();
  rodar(3000);
  porta(PB, true);
  rodar(1500);
  // A A deixa de ouvir a B: para ela a B segue aberta; a portaria vê a B fechar.
  retencao[0] = {PB, PA, 'E', {}};
  porta(PB, false);
  rodar(1200);
  // O facial da A pede; a portaria libera, e a resposta fica presa no caminho.
  retencao[1] = {PORTARIA, PA, 'R', {}};
  acionar(PA, FACIAL);
  rodar(20);
  // O porteiro aperta o botão A: a A recusa (vê a B aberta) e o estado dela traz esse comando resolvido.
  size_t m = marca(PORTARIA);
  acionar(PORTARIA, BOTAO_A);
  rodar(50);
  confere(logTem(PORTARIA, "recusou abrir", m), "a A recusou o comando do botão");
  // A A recebe o estado novo da B (fechada) e a B pede para abrir.
  soltarRetidos(0, true);
  rodar(5);
  acionar(PB, FACIAL);
  rodar(20);
  // A resposta do pedido da A chega, ainda dentro do prazo dele.
  soltarRetidos(1, false);
  rodar(50);
  confere(liberada(PA), "o pedido da A, liberado pela portaria, vale");
  confere(!liberada(PB) && maiorSobreposicao == 0, "a B não é liberada: o pedido da A ainda podia valer");
  retencao[0].de = retencao[1].de = -1;
  rodar(8000);
  confere(maiorSobreposicao == 0, "nunca as duas liberadas juntas");
}

void cenarioComandoDepoisDoPedidoResolvido() {
  titulo("Pedido da A resolvido antes do botão A: o estado com esse pedido não encerra o 'abrir' preso");
  reiniciarTudo();
  acionar(PA, FACIAL);
  confere(liberada(PA), "o facial da A libera");
  porta(PA, true);
  rodar(100);
  porta(PA, false);
  rodar(1500);
  confere(!liberada(PA), "a A abriu, fechou e travou");
  reterLiberar = true;
  acionar(PORTARIA, BOTAO_A);  // fica preso na rede
  rodar(1100);  // estados da A chegam, ainda com o pedido como o último que ela resolveu
  calarEstadoDe = PB;  // a A não fica sabendo da B
  calarEstadoPara = PA;
  acionar(PORTARIA, BOTAO_B);
  confere(!liberada(PB), "a portaria não solta a B: o 'abrir' da A pode chegar e ainda vale");
  reterLiberar = false;
  for (auto& p : retidos) emTransito.push_back({agora + 1, PA, p.origemIp, p.destinoIp, p.dados});
  rodar(100);
  confere(liberada(PA) && maiorSobreposicao == 0, "o 'abrir' preso chega a tempo e libera a A, sozinha");
}

void cenarioBootComFlashQuebrada() {
  titulo("Botão BOOT com a flash falhando: avisa o erro e não reinicia (reiniciando, voltaria a senha de antes)");
  reiniciarTudo();
  rodar(1000);
  flashQuebrada[PORTARIA] = true;
  placas[PORTARIA].entrada[PINO_BOOT] = 0;
  rodar(11000);
  placas[PORTARIA].entrada[PINO_BOOT] = 1;
  rodar(200);
  confere(logTem(PORTARIA, "Botão BOOT: ERRO, a flash não gravou") && !logTem(PORTARIA, "Reiniciando"),
          "a portaria registra o erro e não reinicia");
  confere(senhaConfere(PORTARIA, "admin", "interlock123"), "a senha de fábrica do admin vale até reiniciar");
}

void cenarioPortariaReiniciaComAbrirNoCaminho() {
  titulo("Portaria reinicia com um 'abrir' para a A no caminho: a nova não sabe dele e não pode soltar a B");
  reiniciarTudo();
  rodar(3000);
  reterLiberar = true;
  acionar(PORTARIA, BOTAO_A);  // o "abrir" fica preso na rede
  desligar(PORTARIA);
  rodar(50);
  carregar(PORTARIA, &I_PORTEIRO_R);
  rodar(1500);  // a portaria nova já ouviu as duas portas (uma porta pode ainda não ter trocado de sessão)
  calarEstadoDe = PB;  // a A não fica sabendo da B
  calarEstadoPara = PA;
  acionar(PB, FACIAL);
  rodar(20);
  bool bLiberada = liberada(PB);
  reterLiberar = false;
  for (auto& p : retidos) emTransito.push_back({agora + 1, PA, p.origemIp, p.destinoIp, p.dados});
  rodar(100);
  confere(!bLiberada && logTem(PB, "acabou de ligar"),
          "nos primeiros 2 s a portaria não libera nada: um 'abrir' de antes do reinício ainda podia valer");
  confere(maiorSobreposicao == 0, "nunca as duas liberadas juntas");
}

int main(int argc, char** argv) {
  // simulador <n> [-v]: roda o cenário n (placas recém-ligadas); sem n, mostra quantos são.
  void (*cenarios[])() = {
      cenarioInicio, cenarioIntertravamento, cenarioTravarAoFechar, cenarioAlarme, cenarioBotoesPortaria,
      cenarioBypass, [] { cenarioSimultaneos(60, 0.0); }, [] { cenarioSimultaneos(60, 0.25); },
      cenarioPortariaFora, cenarioPortariaAcabouDeCair, cenarioSimultaneosSemPortaria,
      [] { cenarioIsoladas(true); }, [] { cenarioIsoladas(false); }, cenarioReinicioPortaria, cenarioRepeticao,
      cenarioPortaForcada, cenarioPerdaPesada, cenarioEstouroMillis, cenarioSemPortariaComPerda,
      cenarioBotaoPortariaContraFacial, cenarioContas, cenarioDestino, cenarioComandoAtrasado, cenarioEstadoPerdido,
      cenarioBypassDesliga, cenarioComandoAntesDaResolucao, cenarioPedidoSemResposta,
      cenarioRoteadorCai, cenarioRoteadorCaiLiberada, cenarioRoteadorMudaCanal, cenarioOrdemDosCaminhos,
      cenarioSumiuNaPassagem, cenarioEntradaPresa, cenarioPortariaSomeNoPedido, cenarioBotaoDuasVezes,
      cenarioIpComEspNowNaFrente, cenarioForcadaDepoisLiberada, cenarioCedeuEEmpurrou, cenarioComandoIncerto,
      cenarioSoABSabia, cenarioPortariaReiniciaSemAPorta, cenarioRecusaNaoSolta,
      cenarioAlarmeReinicia, cenarioAlarmeFechouSemAviso, cenarioCopiaDeOutroIp, cenarioFlashFalha,
      cenarioPortaReiniciaNaPassagem, cenarioPortariaReiniciaDurantePedido, cenarioCanalMudaDurantePassagem,
      cenarioCadaCaminhoSozinho, cenarioFacialAtivoNoBoot,
      cenarioLiberadaPorMaisTempo, cenarioLiberadaPorMaisTempoSemPortaria, cenarioComandoIncertoTempoLongo,
      cenarioBotaoNaLiberacaoPropria, cenarioPortariaReiniciaNaLiberacaoLonga, cenarioPortaReiniciaNaLiberacaoLonga,
      cenarioPortaReiniciaComPortariaSabendo, cenarioComandoIncertoTempoMudou, cenarioEstadoAtrasadoNaoApagaComando,
      cenarioAlarmeForcadaPadrao, cenarioOtaConfirmaPeloEspNow, cenarioOtaSozinhoNaoConfirma,
      cenarioPermissoes, cenarioPermissoesForaDePasso, cenarioPedidoEComandoNaMesmaPorta,
      cenarioComandoDepoisDoPedidoResolvido, cenarioBootComFlashQuebrada,
      cenarioPortariaReiniciaComAbrirNoCaminho};
  int total = sizeof(cenarios) / sizeof(cenarios[0]);
  if (argc < 2) {
    printf("%d\n", total);
    return 0;
  }
  verboso = argc > 2 && strcmp(argv[2], "-v") == 0;
  int n = atoi(argv[1]);
  if (n < 0 || n >= total) return 3;
  rng.seed(20261013 + n);
  cenarios[n]();
  printf("   -> %d ok, %d falharam\n", acertos, falhas);
  return falhas ? 1 : 0;
}
