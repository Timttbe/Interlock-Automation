// Uma placa simulada: o firmware real inteiro dentro do namespace INSTANCIA.
#define JUNTA2(a, b) a##b
#define JUNTA(a, b) JUNTA2(a, b)
// O papel e a chave do grupo vêm de SIMULADOR_PAPEL e SIMULADOR_CHAVE (dev_*.cpp), como se o
// primeiro acesso já tivesse sido feito na página (configuracao.cpp).
namespace INSTANCIA {
#include "proj/src/crc32.cpp"
#include "proj/src/registro_nvs.cpp"
#include "proj/src/papel.cpp"
#include "proj/src/intertravamento.cpp"
#include "proj/src/sessao.cpp"
#include "proj/src/entradas.cpp"
#include "proj/src/json.cpp"
#include "proj/src/diario.cpp"
#include "proj/src/registro.cpp"
#include "proj/src/configuracao.cpp"
#include "proj/src/sistema.cpp"
#include "proj/src/protocolo.cpp"
#include "proj/src/contas.cpp"
#include "proj/src/porta.cpp"
#include "proj/src/porteiro.cpp"
#include "proj/src/logica.cpp"
#include "proj/src/main.cpp"
// diario_esp32.cpp: a partição "logs" é a memória do PC (stubs/flash_sim.h). Como na flash, gravar
// só muda bits de 1 para 0, e apagar volta o setor inteiro para 0xFF.
class MemoriaSim : public MemoriaDiario {
 public:
  size_t tamanho() const override { return flashDoDiario().size(); }
  bool ler(size_t e, void* d, size_t n) override {
    if (e + n > tamanho()) return false;
    memcpy(d, flashDoDiario().data() + e, n);
    return true;
  }
  bool gravar(size_t e, const void* d, size_t n) override {
    if (e + n > tamanho()) return false;
    const uint8_t* b = static_cast<const uint8_t*>(d);
    for (size_t i = 0; i < n; i++) flashDoDiario()[e + i] &= b[i];
    return true;
  }
  bool apagarSetor(size_t e) override {
    if (e % TAM_SETOR_DIARIO || e + TAM_SETOR_DIARIO > tamanho()) return false;
    memset(flashDoDiario().data() + e, 0xFF, TAM_SETOR_DIARIO);
    return true;
  }
};
MemoriaDiario* abrirMemoriaDoDiario() {
  static MemoriaSim memoria;
  return &memoria;
}
// web_porta.cpp / web_porteiro.cpp: sem página no simulador
namespace porta {
void json(JsonEscritor&, unsigned long) {}
void registrarRotas(WebServer&) {}
}  // namespace porta
namespace portaria {
void json(JsonEscritor&, unsigned long) {}
void registrarRotas(WebServer&) {}
}  // namespace portaria
// radio_now.h: o mesmo protocolo recebe de uma segunda fila.
void atualizarEspNow(unsigned long) {}
void enviarEspNow(const char* dados, size_t n) {
  sim::host()->nowEnviar(sim::dispositivo(), dados, n);
}
int receberEspNow(char* dados) {
  return sim::host()->nowReceber(sim::dispositivo(), dados, TAM_ESP_NOW);
}
// rede_wifi.h: o Wi-Fi é controlado pelo simulador
void iniciarWifi() {}
bool wifiConectado() { return sim::host()->wifiConectado(sim::dispositivo()); }
// A janela de "recém conectado" igual à do rede_wifi.cpp (iniciando, em sistema.cpp).
bool simConectadoAntes = false, simRecemConectado = false, simRedePropria = false;
unsigned long simConectadoDesde = 0, simSemWifiDesde = 0;
void atualizarWifi(unsigned long agora) {
  bool conectado = wifiConectado();
  if (conectado && !simConectadoAntes) {
    simConectadoDesde = agora;
    simRecemConectado = true;
  }
  if (!conectado && simConectadoAntes) simSemWifiDesde = agora;
  // A rede própria como no rede_wifi.cpp: liga depois de AP_SEM_WIFI_MS sem Wi-Fi e desliga quando ele volta.
  simRedePropria = !conectado && agora - simSemWifiDesde >= AP_SEM_WIFI_MS;
  simConectadoAntes = conectado;
  if (simRecemConectado && (!conectado || agora - simConectadoDesde >= INICIANDO_MS)) simRecemConectado = false;
}
bool wifiRecemConectado() { return simRecemConectado; }
bool redePropriaLigada() { return simRedePropria; }
uint8_t clientesRedePropria() { return 0; }
IPAddress ipRedePropria() { return IPAddress(192, 168, 4, 1); }
const char* nomeHost() { return "sim"; }
const char* nomeRedePropria() { return "sim"; }
// web.h: sem página no simulador
void iniciarWeb() {}
void atualizarWeb() {}
}  // namespace INSTANCIA
void JUNTA(INSTANCIA, _setup)() { INSTANCIA::setup(); }
void JUNTA(INSTANCIA, _loop)() { INSTANCIA::loop(); }
void JUNTA(INSTANCIA, _regra)(int liberar) { INSTANCIA::cfgOperacao.liberarSemComunicacao = liberar != 0; }
void JUNTA(INSTANCIA, _tempoAbertura)(int s) { INSTANCIA::cfgOperacao.tempoAberturaS = s; }
void JUNTA(INSTANCIA, _alarmeForcada)(int s) {
  INSTANCIA::cfgOperacao.alarmeForcadaS = s;
  INSTANCIA::salvarOperacao();
}
// Grava na NVS simulada o funcionamento como a 8.0.3 gravava (versão 1), para o cenário da atualização.
void JUNTA(INSTANCIA, _gravarOperacaoV1)(int abertura) {
  struct {
    uint16_t abertura, alarme;
    bool liberar;
  } v1 = {static_cast<uint16_t>(abertura), 60, true};
  uint8_t bloco[sizeof(v1) + INSTANCIA::TAM_EXTRA_REGISTRO];
  size_t n = INSTANCIA::montarRegistro(0x4F4C5449, 1, &v1, sizeof(v1), bloco, sizeof(bloco));
  Preferences p;
  p.begin("itl8", false);
  p.putBytes("oper", bloco, n);
  p.end();
}
// Contas, para o cenário de cópia da portaria para as portas
bool JUNTA(INSTANCIA, _criarConta)(const char* nome, const char* senha) {
  return INSTANCIA::criarConta(nome, senha, INSTANCIA::TODAS_PERMISSOES, "simulador").isEmpty();
}
bool JUNTA(INSTANCIA, _definirPermissoes)(const char* nome, int permissoes) {
  return INSTANCIA::definirPermissoes(nome, permissoes, "simulador").isEmpty();
}
int JUNTA(INSTANCIA, _permissoes)(const char* nome) { return INSTANCIA::permissoesDaConta(nome); }
// O que a 8.0.3 leria da NVS desta placa (voltando o firmware): o tempo de abertura do "oper" (ou -1 se o
// registro não for o dela), e se a "lista" de contas só tem nível 0 ou 1 (a 8.0.3 manda '0' + nível às portas).
int JUNTA(INSTANCIA, _aberturaComoNa803)() {
  Preferences p;
  p.begin("itl8", true);
  INSTANCIA::ConfigOperacaoGravada o;
  return INSTANCIA::ler(p, "oper", INSTANCIA::MAGIC_OPERACAO, 1, o) ? o.tempoAberturaS : -1;
}
int JUNTA(INSTANCIA, _contasComoNa803)() {
  static uint8_t bloco[sizeof(INSTANCIA::ListaContas) + INSTANCIA::TAM_EXTRA_REGISTRO];
  static INSTANCIA::ListaContas l;
  Preferences p;
  p.begin("itl8c", true);
  if (p.getBytes("lista", bloco, sizeof(bloco)) != sizeof(bloco) ||
      !INSTANCIA::abrirRegistro(INSTANCIA::MAGIC_CONTAS, 1, bloco, sizeof(bloco), &l, sizeof(l))) return 0;
  for (uint8_t i = 0; i < l.total; i++)
    if (l.contas[i].nivel > 1) return 0;
  return 1;
}
// A placa estava na 8.0.3 quando o admin mudou as permissões: a lista certa, sem o registro delas.
void JUNTA(INSTANCIA, _apagarNegadas)() {
  Preferences p;
  p.begin("itl8c", false);
  p.remove("negadas");
  p.end();
}
// A portaria voltou para a 8.0.3, que criou uma conta: a lista (na memória e na "lista") muda de versão, com o
// nível só 0 ou 1 (a 8.0.3 não conhece as permissões), e o registro delas ("negadas") fica o de antes.
void JUNTA(INSTANCIA, _listaMudadaPela803)(const char* novaConta) {
  INSTANCIA::preencher(INSTANCIA::contas[INSTANCIA::totalContas++], novaConta, 0, "123456");
  for (uint8_t i = 0; i < INSTANCIA::totalContas; i++) INSTANCIA::contas[i].nivel &= 0x0F;
  INSTANCIA::versao = 0x00803803;
  static uint8_t bloco[sizeof(INSTANCIA::ListaContas) + INSTANCIA::TAM_EXTRA_REGISTRO];
  size_t n = INSTANCIA::montarRegistro(INSTANCIA::MAGIC_CONTAS, 1, &INSTANCIA::lista, sizeof(INSTANCIA::lista),
                                       bloco, sizeof(bloco));
  Preferences p;
  p.begin("itl8c", false);
  p.putBytes("lista", bloco, n);
  p.end();
}
// A cópia das contas como a portaria manda, e a porta recebendo uma (cenário da portaria na 8.0.3).
void JUNTA(INSTANCIA, _mensagemContas)(char* saida, int n) { strlcpy(saida, INSTANCIA::contasParaMensagem().c_str(), n); }
bool JUNTA(INSTANCIA, _receberContas)(const char* dados) { return INSTANCIA::contasDaMensagem(dados); }
bool JUNTA(INSTANCIA, _apagarConta)(const char* nome) { return INSTANCIA::apagarConta(nome, "simulador").isEmpty(); }
bool JUNTA(INSTANCIA, _definirSenha)(const char* nome, const char* senha) {
  return INSTANCIA::definirSenha(nome, senha, "simulador").isEmpty();
}
void JUNTA(INSTANCIA, _restaurarAdmin)() { INSTANCIA::restaurarSenhaAdmin(); }  // botão BOOT (só as contas)
bool JUNTA(INSTANCIA, _conferirSenha)(const char* nome, const char* senha) {
  INSTANCIA::Nivel nivel;
  return INSTANCIA::conferirSenha(nome, senha, nivel);
}
uint32_t JUNTA(INSTANCIA, _versaoContas)() { return INSTANCIA::versaoContas(); }
// Botão do bypass na página da portaria
void JUNTA(INSTANCIA, _bypassPagina)(int ligar) { INSTANCIA::portaria::definirBypassDaPagina(ligar != 0, "simulador"); }
