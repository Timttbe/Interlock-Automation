#include "configuracao.h"
#include <Preferences.h>
#include <mbedtls/sha256.h>
#include "config.h"
#include "papel.h"
#include "registro.h"
#include "registro_nvs.h"

ConfigRede cfgRede;
ConfigOperacao cfgOperacao;
ConfigPlaca cfgPlaca;

namespace {

ConfigSegredos segredos;

const char* const ESPACO = "itl8";
// Magic de cada registro ("ITLR", "ITLO"...) e a versão do formato da struct. Mudou a struct?
// Suba a versão: o registro antigo deixa de valer e a placa volta ao padrão daquele grupo.
constexpr uint32_t MAGIC_REDE = 0x524C5449, MAGIC_OPERACAO = 0x4F4C5449, MAGIC_PLACA = 0x504C5449,
                   MAGIC_SEGREDOS = 0x534C5449;
constexpr uint16_t VERSAO_REDE = 1, VERSAO_OPERACAO = 1, VERSAO_PLACA = 1, VERSAO_SEGREDOS = 1;
// "oper" fica sempre no formato da 8.0.3: voltar para ela, antes ou depois de salvar, não perde os tempos nem
// a regra. O que veio depois fica em chave própria: "forcada" (sem ela, desligado, como na 8.0.3).
struct ConfigOperacaoGravada {
  uint16_t tempoAberturaS;
  uint16_t tempoAlarmeS;
  bool liberarSemComunicacao;
};
constexpr uint32_t MAGIC_FORCADA = 0x464C5449;  // "ITLF"
constexpr uint16_t VERSAO_FORCADA = 1;

template <typename T>
bool ler(Preferences& p, const char* chave, uint32_t magic, uint16_t versao, T& destino) {
  uint8_t bloco[sizeof(T) + TAM_EXTRA_REGISTRO];
  if (p.getBytesLength(chave) != sizeof(bloco)) return false;
  if (p.getBytes(chave, bloco, sizeof(bloco)) != sizeof(bloco)) return false;
  return abrirRegistro(magic, versao, bloco, sizeof(bloco), &destino, sizeof(T));
}

// Só grava se o conteúdo mudou: a NVS também se desgasta.
template <typename T>
bool gravar(const char* chave, uint32_t magic, uint16_t versao, const T& origem) {
  uint8_t bloco[sizeof(T) + TAM_EXTRA_REGISTRO];
  size_t n = montarRegistro(magic, versao, &origem, sizeof(T), bloco, sizeof(bloco));
  Preferences p;
  if (!n || !p.begin(ESPACO, false)) {
    registrar("ERRO: não consegui abrir a NVS para gravar \"%s\"", chave);
    return false;
  }
  uint8_t atual[sizeof(bloco)];
  bool igual = p.getBytesLength(chave) == n && p.getBytes(chave, atual, n) == n && memcmp(atual, bloco, n) == 0;
  bool ok = igual || p.putBytes(chave, bloco, n) == n;
  p.end();
  if (!ok) registrar("ERRO: não consegui gravar \"%s\" na NVS (a configuração vale até reiniciar)", chave);
  return ok;
}

void redeDeFabrica() {
  memset(&cfgRede, 0, sizeof(cfgRede));
  strlcpy(cfgRede.ssid, WIFI_SSID_PADRAO, sizeof(cfgRede.ssid));
  strlcpy(cfgRede.senha, WIFI_SENHA_PADRAO, sizeof(cfgRede.senha));
  cfgRede.dhcp = true;
  cfgRede.grupo = 1;
}

void operacaoDeFabrica() {
  memset(&cfgOperacao, 0, sizeof(cfgOperacao));
  cfgOperacao.tempoAberturaS = TEMPO_ABERTURA_PADRAO_S;
  cfgOperacao.tempoAlarmeS = TEMPO_ALARME_PADRAO_S;
  cfgOperacao.liberarSemComunicacao = LIBERAR_SEM_COMUNICACAO_PADRAO;
  cfgOperacao.alarmeForcadaS = ALARME_FORCADA_PADRAO_S;
}

void segredosDeFabrica() {
  memset(&segredos, 0, sizeof(segredos));
  strlcpy(segredos.senhaRedePropria, SENHA_FABRICA, sizeof(segredos.senhaRedePropria));
}

// O simulador (simulador/dispositivo.inc) monta cada placa já com papel e chave, como se alguém
// tivesse feito o primeiro acesso. No firmware de verdade isto não faz nada.
void configuracaoDoSimulador() {
#ifdef SIMULADOR_PAPEL
  if (cfgPlaca.papel == PAPEL_NAO_DEFINIDO) cfgPlaca.papel = SIMULADOR_PAPEL;
#endif
#ifdef SIMULADOR_CHAVE
  if (!segredos.chaveGrupo[0]) strlcpy(segredos.chaveGrupo, SIMULADOR_CHAVE, sizeof(segredos.chaveGrupo));
  if (!cfgRede.ssid[0]) strlcpy(cfgRede.ssid, "simulador", sizeof(cfgRede.ssid));  // Wi-Fi configurado, como em campo
#endif
}

bool caracteresVisiveis(const String& s) {
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c < 0x21 || c > 0x7E) return false;
  }
  return true;
}

}  // namespace

bool mascaraValida(uint32_t mascara) {
  uint32_t zeros = ~__builtin_bswap32(mascara);  // IPAddress guarda os bytes na ordem da rede
  return mascara != 0 && (zeros & (zeros + 1)) == 0;
}

bool redeValida(uint32_t ip, uint32_t gateway, uint32_t mascara) {
  return mascaraValida(mascara) && ip != gateway && (ip & mascara) == (gateway & mascara) &&
         (ip & ~mascara) != 0 && (ip | mascara) != 0xFFFFFFFF;
}

void carregarConfiguracao() {
  redeDeFabrica();
  operacaoDeFabrica();
  segredosDeFabrica();
  memset(&cfgPlaca, 0, sizeof(cfgPlaca));
  cfgPlaca.papel = PAPEL_NAO_DEFINIDO;

  Preferences p;
  if (!p.begin(ESPACO, true)) {
    // Ainda não existe (placa nova) ou a NVS falhou: vale tudo de fábrica.
    configuracaoDoSimulador();
    return;
  }
  if (p.isKey("rede") && !ler(p, "rede", MAGIC_REDE, VERSAO_REDE, cfgRede)) {
    redeDeFabrica();
    registrar("Configuração de rede gravada inválida: valendo a de fábrica");
  }
  ConfigOperacaoGravada oper;
  if (p.isKey("oper")) {
    if (ler(p, "oper", MAGIC_OPERACAO, VERSAO_OPERACAO, oper)) {
      cfgOperacao.tempoAberturaS = oper.tempoAberturaS;
      cfgOperacao.tempoAlarmeS = oper.tempoAlarmeS;
      cfgOperacao.liberarSemComunicacao = oper.liberarSemComunicacao;
    } else {
      registrar("Configuração de funcionamento gravada inválida: valendo a de fábrica");
    }
  }
  uint16_t forcada;
  if (p.isKey("forcada")) {
    if (ler(p, "forcada", MAGIC_FORCADA, VERSAO_FORCADA, forcada)) cfgOperacao.alarmeForcadaS = forcada;
    else registrar("Alarme de porta forçada gravado inválido: desligado");
  }
  if (p.isKey("placa") && !ler(p, "placa", MAGIC_PLACA, VERSAO_PLACA, cfgPlaca)) {
    cfgPlaca.papel = PAPEL_NAO_DEFINIDO;
    registrar("Papel da placa gravado inválido: escolha de novo na página");
  }
  if (p.isKey("segredos") && !ler(p, "segredos", MAGIC_SEGREDOS, VERSAO_SEGREDOS, segredos)) {
    segredosDeFabrica();
    registrar("Senha da rede própria e chave do grupo gravadas inválidas: valendo as de fábrica");
  }
  p.end();

  // Valores fora da faixa (gravados por uma versão com outros limites) voltam para dentro dela.
  if (cfgRede.grupo < 1 || cfgRede.grupo > GRUPO_MAX) cfgRede.grupo = 1;
  if (!cfgRede.dhcp && !redeValida(cfgRede.ip, cfgRede.gateway, cfgRede.mascara)) cfgRede.dhcp = true;
  cfgRede.ssid[sizeof(cfgRede.ssid) - 1] = cfgRede.senha[sizeof(cfgRede.senha) - 1] = 0;
  cfgOperacao.tempoAberturaS = constrain(cfgOperacao.tempoAberturaS, TEMPO_ABERTURA_MIN_S, TEMPO_ABERTURA_MAX_S);
  cfgOperacao.tempoAlarmeS = constrain(cfgOperacao.tempoAlarmeS, TEMPO_ALARME_MIN_S, TEMPO_ALARME_MAX_S);
  if (cfgOperacao.alarmeForcadaS > TEMPO_ALARME_MAX_S) cfgOperacao.alarmeForcadaS = 0;
  if (cfgPlaca.papel >= NUM_PAPEIS) cfgPlaca.papel = PAPEL_NAO_DEFINIDO;
  segredos.senhaRedePropria[sizeof(segredos.senhaRedePropria) - 1] = 0;
  segredos.chaveGrupo[sizeof(segredos.chaveGrupo) - 1] = 0;
  if (strlen(segredos.senhaRedePropria) < 8) strlcpy(segredos.senhaRedePropria, SENHA_FABRICA, sizeof(segredos.senhaRedePropria));
  if (strlen(segredos.chaveGrupo) < CHAVE_MIN) segredos.chaveGrupo[0] = 0;
  configuracaoDoSimulador();
}

bool salvarRede() { return gravar("rede", MAGIC_REDE, VERSAO_REDE, cfgRede); }
bool salvarOperacao() {
  ConfigOperacaoGravada oper;
  memset(&oper, 0, sizeof(oper));  // o byte de alinhamento zerado: gravar() compara antes de gravar
  oper.tempoAberturaS = cfgOperacao.tempoAberturaS;
  oper.tempoAlarmeS = cfgOperacao.tempoAlarmeS;
  oper.liberarSemComunicacao = cfgOperacao.liberarSemComunicacao;
  // "forcada" antes: a flash falhando no meio deixa só ela nova, nunca a regra ou os tempos de "oper" (quem
  // chama diz "nada mudou"). Uma tentativa só por vez: quem chama tenta de novo, e o que está igual é pulado.
  return gravar("forcada", MAGIC_FORCADA, VERSAO_FORCADA, cfgOperacao.alarmeForcadaS) &&
         gravar("oper", MAGIC_OPERACAO, VERSAO_OPERACAO, oper);
}

bool salvarPapel(uint8_t papel) {
  ConfigPlaca nova = cfgPlaca;
  nova.papel = papel;
  return gravar("placa", MAGIC_PLACA, VERSAO_PLACA, nova);  // cfgPlaca só muda no próximo boot
}

// Só na flash: vale depois do reinício. Se ela falhar, a placa segue com a rede de agora (a de fábrica, sem a
// chave do grupo certa e com a senha de fábrica na rede própria, a tiraria do intertravamento).
bool restaurarRedeDeFabrica() {
  const ConfigRede rede = cfgRede;
  const ConfigSegredos seg = segredos;
  redeDeFabrica();
  strlcpy(segredos.senhaRedePropria, SENHA_FABRICA, sizeof(segredos.senhaRedePropria));
  bool ok = salvarRede() && gravar("segredos", MAGIC_SEGREDOS, VERSAO_SEGREDOS, segredos);
  cfgRede = rede;
  segredos = seg;
  return ok;
}

bool apagarConfiguracao() {
  Preferences p;
  bool ok = p.begin(ESPACO, false) && p.clear();
  p.end();
  return ok;
}

// As duas só mudam na memória depois de gravadas: se a flash falhar, nada muda.
String definirSenhaRedePropria(const String& senha) {
  // WPA2: de 8 a 63 caracteres ASCII visíveis (espaço vale; acento não).
  bool ascii = true;
  for (size_t i = 0; i < senha.length() && ascii; i++) ascii = senha[i] >= 0x20 && senha[i] <= 0x7E;
  if (senha.length() < 8 || senha.length() > 63 || !ascii) {
    return F("A senha da rede própria precisa ter de 8 a 63 caracteres, sem acentos.");
  }
  ConfigSegredos novo = segredos;
  strlcpy(novo.senhaRedePropria, senha.c_str(), sizeof(novo.senhaRedePropria));
  if (!gravar("segredos", MAGIC_SEGREDOS, VERSAO_SEGREDOS, novo)) return F("Não consegui gravar a senha.");
  segredos = novo;
  return String();
}

const char* senhaRedePropria() { return segredos.senhaRedePropria; }
bool senhaRedePropriaDeFabrica() { return strcmp(segredos.senhaRedePropria, SENHA_FABRICA) == 0; }

String definirChaveGrupo(const String& chave) {
  if (chave.length() < CHAVE_MIN || chave.length() > CHAVE_MAX || !caracteresVisiveis(chave)) {
    return F("A chave do grupo precisa ter de 16 a 64 caracteres, sem espaços nem acentos.");
  }
  ConfigSegredos novo = segredos;
  strlcpy(novo.chaveGrupo, chave.c_str(), sizeof(novo.chaveGrupo));
  if (!gravar("segredos", MAGIC_SEGREDOS, VERSAO_SEGREDOS, novo)) return F("Não consegui gravar a chave.");
  segredos = novo;
  return String();
}

bool chaveGrupoDefinida() { return segredos.chaveGrupo[0] != 0; }
const char* chaveGrupo() { return segredos.chaveGrupo; }

void impressaoDaChave(char* saida) {
  if (!chaveGrupoDefinida()) {
    strcpy(saida, "----");
    return;
  }
  uint8_t resumo[32];
  mbedtls_sha256(reinterpret_cast<const uint8_t*>(segredos.chaveGrupo), strlen(segredos.chaveGrupo), resumo, 0);
  snprintf(saida, 5, "%02x%02x", resumo[0], resumo[1]);
}
