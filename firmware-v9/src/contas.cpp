#include "contas.h"
#include <Preferences.h>
#include <mbedtls/md.h>
#include <mbedtls/pkcs5.h>
#include "config.h"
#include "configuracao.h"
#include "json.h"
#include "papel.h"
#include "protocolo.h"
#include "rede_wifi.h"
#include "registro.h"
#include "registro_nvs.h"

namespace {

constexpr size_t TAM_SAL = 16;
constexpr size_t TAM_RESUMO = 32;
constexpr size_t TAM_SEGREDO = TAM_SAL + TAM_RESUMO;  // o que viaja cifrado para as portas
constexpr unsigned ITERACOES = 2000;
constexpr unsigned long INTERVALO_PEDIDO_MS = 3000;
const char* const ESPACO_CONTAS = "itl8c";
// Registro da lista de contas na NVS ("ITLC"). Mudou a struct Conta ou ListaContas? Suba a versão.
constexpr uint32_t MAGIC_CONTAS = 0x434C5449;
constexpr uint16_t VERSAO_CONTAS = 1;

struct Conta {
  char nome[TAM_NOME_MAX + 1];
  // Nível (Nivel) nos 4 bits de baixo e, só na memória, as permissões NEGADAS nos 4 de cima: as contas de
  // antes (0) seguem podendo tudo. Na NVS, a "lista" leva só o nível, como a 8.0.3 grava (ver salvar()).
  uint8_t nivel;
  uint8_t sal[TAM_SAL];
  uint8_t resumo[TAM_RESUMO];
};

// O que vai para a NVS (um registro só, com magic, versão e CRC).
struct ListaContas {
  uint32_t versao;  // 0 = de fábrica (só o admin, com a SENHA_FABRICA)
  uint8_t total;
  Conta contas[MAX_CONTAS];
};
// Permissões negadas, fora da "lista" (lá o nível fica 0 ou 1): uma portaria que voltar para a 8.0.3 segue
// mandando listas que as portas aceitam. Casadas pelo nome, e com a versão da lista em que foram gravadas
// (ver lerNegadas).
constexpr uint32_t MAGIC_NEGADAS = 0x4E4C5449;  // "ITLN"
constexpr uint16_t VERSAO_NEGADAS = 2;
struct ListaNegadas {
  uint32_t versaoLista;
  uint8_t total;
  char nomes[MAX_CONTAS][TAM_NOME_MAX + 1];
  uint8_t negadas[MAX_CONTAS];
};
ListaContas lista;
Conta* const contas = lista.contas;
uint8_t& totalContas = lista.total;
uint32_t& versao = lista.versao;
bool adminDeFabrica = true;

// Porta: última versão anunciada pela portaria e quando pediu a lista pela última vez
bool versaoDaPortariaConhecida = false;
uint32_t versaoDaPortaria = 0;
bool pediu = false;
unsigned long ultimoPedido = 0;

Nivel nivelDe(const Conta& c) { return static_cast<Nivel>(c.nivel & 0x0F); }
uint8_t permissoesDe(const Conta& c) {
  return nivelDe(c) == Nivel::ADMIN ? TODAS_PERMISSOES : ~(c.nivel >> 4) & TODAS_PERMISSOES;
}
uint8_t nivelComPermissoes(Nivel nivel, uint8_t permissoes) {
  return static_cast<uint8_t>(nivel) | (~permissoes & TODAS_PERMISSOES) << 4;
}

String textoPermissoes(uint8_t permissoes) {
  String s;
  for (uint8_t i = 0; i < NUM_PERMISSOES; i++) {
    if (!(permissoes & 1 << i)) continue;
    if (s.length()) s += ", ";
    s += NOMES_PERMISSOES[i];
  }
  return s.length() ? s : String("nenhuma");
}

// false = sem memória para o PBKDF2 (nada foi calculado).
bool resumir(const char* senha, const uint8_t* sal, uint8_t* resumo) {
  return mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256, reinterpret_cast<const unsigned char*>(senha), strlen(senha),
                                       sal, TAM_SAL, ITERACOES, TAM_RESUMO, resumo) == 0;
}

// Monta numa cópia e só troca no fim: sem memória para o resumo, a conta fica como estava.
// 'nivel': o byte inteiro (nível e permissões negadas), como fica na Conta.
bool preencher(Conta& c, const char* nome, uint8_t nivel, const char* senha) {
  Conta nova;
  memset(&nova, 0, sizeof(nova));
  strlcpy(nova.nome, nome, sizeof(nova.nome));
  nova.nivel = nivel;
  for (size_t i = 0; i < TAM_SAL; i += 4) {
    uint32_t r = esp_random();
    memcpy(nova.sal + i, &r, 4);
  }
  if (!resumir(senha, nova.sal, nova.resumo)) return false;
  memcpy(&c, &nova, sizeof(c));
  return true;
}

// Compara sem parar na primeira diferença (não revela pelo tempo quanto do resumo bate).
bool iguais(const uint8_t* a, const uint8_t* b, size_t n) {
  uint8_t diferenca = 0;
  for (size_t i = 0; i < n; i++) diferenca |= a[i] ^ b[i];
  return diferenca == 0;
}

int procurar(const char* nome) {
  for (uint8_t i = 0; i < totalContas; i++) {
    if (strcmp(contas[i].nome, nome) == 0) return i;
  }
  return -1;
}

void deFabrica() {
  totalContas = 1;
  preencher(contas[0], NOME_ADMIN, static_cast<uint8_t>(Nivel::ADMIN), SENHA_FABRICA);
  versao = 0;
}

// Lista gravada que não confere: o admin fica com uma senha sorteada (32 hexa), que ninguém sabe.
// Só o botão BOOT (restaurarSenhaAdmin) devolve a senha de fábrica; na porta, a cópia da portaria.
void bloquearAdmin() {
  static const char HEXA[] = "0123456789abcdef";
  char senha[33];
  for (size_t i = 0; i < 32; i += 8) {
    uint32_t r = esp_random();
    for (size_t k = 0; k < 8; k++) senha[i + k] = HEXA[(r >> (4 * k)) & 0x0F];
  }
  senha[32] = 0;
  totalContas = 1;
  preencher(contas[0], NOME_ADMIN, static_cast<uint8_t>(Nivel::ADMIN), senha);
  memset(senha, 0, sizeof(senha));
  versao = 0;
}

bool salvar() {
  // As contas sem uso ficam zeradas: o registro (e o CRC) não depende de lixo da memória.
  for (uint8_t i = totalContas; i < MAX_CONTAS; i++) memset(&contas[i], 0, sizeof(Conta));
  static ListaContas comoNa803;  // fora da pilha: uns 700 bytes
  static ListaNegadas neg;
  comoNa803 = lista;
  memset(&neg, 0, sizeof(neg));
  neg.versaoLista = versao;
  neg.total = totalContas;
  for (uint8_t i = 0; i < totalContas; i++) {
    comoNa803.contas[i].nivel &= 0x0F;
    strlcpy(neg.nomes[i], contas[i].nome, sizeof(neg.nomes[i]));
    neg.negadas[i] = contas[i].nivel >> 4;
  }
  static uint8_t bloco[sizeof(ListaContas) + TAM_EXTRA_REGISTRO];
  static uint8_t blocoNeg[sizeof(ListaNegadas) + TAM_EXTRA_REGISTRO];
  size_t n = montarRegistro(MAGIC_CONTAS, VERSAO_CONTAS, &comoNa803, sizeof(comoNa803), bloco, sizeof(bloco));
  size_t nn = montarRegistro(MAGIC_NEGADAS, VERSAO_NEGADAS, &neg, sizeof(neg), blocoNeg, sizeof(blocoNeg));
  Preferences p;
  bool ok = n && nn && p.begin(ESPACO_CONTAS, false) && p.putBytes("negadas", blocoNeg, nn) == nn &&
            p.putBytes("lista", bloco, n) == n;
  p.end();
  if (!ok) registrar("ERRO: não consegui gravar as contas na NVS");
  return ok;
}

// Junta à lista lida as permissões negadas, pelo nome, e diz se o registro é o desta lista (mesma versão).
// Sem o registro (lista gravada pela 8.0.3), todas podem tudo, como nela. Estragado ou de outra versão (a 8.0.3
// mudou a lista, ou a flash falhou entre os dois registros, até no meio de dar uma permissão): nenhum usuário
// pode nada até o admin marcar (falha fechada). Fora de passo, a placa se acerta com as outras (iniciarContas).
bool lerNegadas(Preferences& p) {
  if (!p.isKey("negadas")) return false;
  static uint8_t bloco[sizeof(ListaNegadas) + TAM_EXTRA_REGISTRO];
  static ListaNegadas neg;
  bool valido = p.getBytesLength("negadas") == sizeof(bloco) && p.getBytes("negadas", bloco, sizeof(bloco)) == sizeof(bloco) &&
                abrirRegistro(MAGIC_NEGADAS, VERSAO_NEGADAS, bloco, sizeof(bloco), &neg, sizeof(neg)) &&
                neg.total <= MAX_CONTAS;
  if (!valido) registrar("Permissões das contas gravadas inválidas: os usuários só veem até o admin mudar uma conta");
  const bool emPasso = valido && neg.versaoLista == versao;
  for (uint8_t i = 1; i < totalContas; i++) {  // a 0 é o admin, que pode tudo
    uint8_t d = TODAS_PERMISSOES;
    for (uint8_t k = 0; emPasso && k < neg.total; k++) {
      neg.nomes[k][TAM_NOME_MAX] = 0;
      if (strncmp(neg.nomes[k], contas[i].nome, TAM_NOME_MAX + 1) == 0) {  // o nome da lista ainda não tem o 0 garantido
        d = neg.negadas[k] & TODAS_PERMISSOES;
        break;
      }
    }
    contas[i].nivel = (contas[i].nivel & 0x0F) | d << 4;
  }
  return emPasso;
}

// A senha confere com o resumo da conta (o tempo não revela quanto do resumo bate).
bool senhaDaConta(const Conta& c, const char* senha) {
  uint8_t resumo[TAM_RESUMO];
  return resumir(senha, c.sal, resumo) && iguais(resumo, c.resumo, TAM_RESUMO);  // sem memória: não confere
}

void conferirAdminDeFabrica() { adminDeFabrica = senhaDaConta(contas[0], SENHA_FABRICA); }

// Portaria: toda mudança ganha uma versão nova; as portas veem no estado dela e pedem a lista.
// Se a flash falhar, a lista volta a ser 'anterior' e devolve false.
bool mudou(const ListaContas& anterior) {
  do {
    versao = esp_random();
  } while (versao == 0);
  if (!salvar()) {
    lista = anterior;
    return false;
  }
  conferirAdminDeFabrica();
  return true;
}

// Cópia da lista de antes de uma mudança (fora da pilha: são uns 700 bytes).
ListaContas& copiaDaLista() {
  static ListaContas copia;
  copia = lista;
  return copia;
}

const char* const ERRO_FLASH = "Não consegui gravar na flash. Nada mudou.";
const char* const ERRO_MEMORIA = "Falta memória na placa agora. Nada mudou: tente de novo.";

String erroNoNome(const String& nome) {
  if (nome.length() == 0 || nome.length() > TAM_NOME_MAX) return F("O nome precisa ter de 1 a 20 caracteres.");
  for (size_t i = 0; i < nome.length(); i++) {
    char c = nome[i];
    bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
    if (!ok) return F("Use no nome só letras minúsculas sem acento, números, ponto, hífen ou sublinhado.");
  }
  return String();
}

// Cifra (ou decifra: é a mesma operação) o sal e o resumo de uma conta que vai para as portas,
// com uma sequência tirada da chave do grupo. A versão entra na sequência, então ela nunca se repete.
// false = sem memória para o HMAC: o segredo não pode sair nem ser aceito.
bool cifrar(uint8_t* segredo, uint32_t versaoLista, uint8_t indice) {
  for (uint8_t bloco = 0; bloco * 32 < TAM_SEGREDO; bloco++) {
    char rotulo[40];
    int n = snprintf(rotulo, sizeof(rotulo), "contas|%08x|%u|%u", static_cast<unsigned>(versaoLista), indice, bloco);
    uint8_t sequencia[32];
    if (mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), reinterpret_cast<const uint8_t*>(chaveGrupo()),
                        strlen(chaveGrupo()), reinterpret_cast<const uint8_t*>(rotulo), n, sequencia) != 0) {
      return false;
    }
    for (size_t i = 0; i < 32 && bloco * 32 + i < TAM_SEGREDO; i++) segredo[bloco * 32 + i] ^= sequencia[i];
  }
  return true;
}

int valorHexa(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

}  // namespace

String erroNaSenha(const String& senha) {
  if (senha.length() < TAM_SENHA_MIN || senha.length() > TAM_SENHA_MAX) {
    return F("A senha precisa ter de 6 a 63 caracteres.");
  }
  // A senha de fábrica está no README: em qualquer conta, ela abriria a placa para quem o leu (no admin,
  // ainda voltaria ao primeiro acesso).
  if (senha == SENHA_FABRICA) return F("Escolha uma senha diferente da de fábrica.");
  return String();
}

void iniciarContas() {
  static uint8_t bloco[sizeof(ListaContas) + TAM_EXTRA_REGISTRO];
  Preferences p;
  bool gravada = false, ok = false, emPasso = false;
  if (p.begin(ESPACO_CONTAS, true)) {
    gravada = p.isKey("lista");
    ok = gravada && p.getBytesLength("lista") == sizeof(bloco) && p.getBytes("lista", bloco, sizeof(bloco)) == sizeof(bloco) &&
         abrirRegistro(MAGIC_CONTAS, VERSAO_CONTAS, bloco, sizeof(bloco), &lista, sizeof(lista)) &&
         totalContas >= 1 && totalContas <= MAX_CONTAS;
    if (ok) emPasso = lerNegadas(p);
    p.end();
  }
  for (uint8_t i = 0; ok && i < totalContas; i++) contas[i].nome[TAM_NOME_MAX] = 0;
  if (!ok || strcmp(contas[0].nome, NOME_ADMIN) != 0 || contas[0].nivel != static_cast<uint8_t>(Nivel::ADMIN)) {
    if (gravada) {
      bloquearAdmin();
      registrar(souPorta() ? "Lista de contas gravada inválida: página bloqueada até chegar a cópia da portaria"
                           : "Lista de contas gravada inválida: página bloqueada. Segure o BOOT 10 s para "
                             "voltar à senha de fábrica");
    } else {
      deFabrica();
    }
  } else if (!emPasso && versao != 0) {
    // Permissões de outra versão da lista, ou ainda sem elas (atualizou da 8.0.3): a porta pede a cópia da
    // portaria; a portaria grava uma versão nova, e as portas pedem.
    registrar(souPorta() ? "Permissões das contas fora de passo com a lista: pedindo a cópia da portaria"
                         : "Permissões das contas fora de passo com a lista: usuários sem permissões até o admin "
                           "marcar; versão nova para as portas");
    if (souPorta()) {
      versao = 0;
    } else {
      mudou(copiaDaLista());
    }
  }
  conferirAdminDeFabrica();
}

bool conferirSenha(const char* nome, const char* senha, Nivel& nivel) {
  int i = procurar(nome);
  if (i < 0) {
    // Gasta o mesmo tempo de uma conta que existe: o tempo não revela quais nomes existem.
    static const uint8_t SAL_QUALQUER[TAM_SAL] = {};
    uint8_t resumo[TAM_RESUMO];
    resumir(senha, SAL_QUALQUER, resumo);
    return false;
  }
  if (!senhaDaConta(contas[i], senha)) return false;
  nivel = nivelDe(contas[i]);
  return true;
}

uint32_t marcaDaConta(const char* nome) {
  int i = procurar(nome);
  if (i < 0) return 0;
  uint32_t marca;
  memcpy(&marca, contas[i].sal, sizeof(marca));
  return marca | 1;  // nunca 0
}

bool contaExiste(const char* nome, Nivel* nivel) {
  int i = procurar(nome);
  if (i < 0) return false;
  if (nivel) *nivel = nivelDe(contas[i]);
  return true;
}

uint8_t permissoesDaConta(const char* nome) {
  int i = procurar(nome);
  return i < 0 ? 0 : permissoesDe(contas[i]);
}

void permissoesJson(JsonEscritor& j, const char* chave, uint8_t permissoes) {
  j.abrirObjeto(chave);
  for (uint8_t i = 0; i < NUM_PERMISSOES; i++) j.logico(NOMES_PERMISSOES[i], permissoes & 1 << i);
  j.fecharObjeto();
}

bool senhaAdminDeFabrica() { return adminDeFabrica; }
uint32_t versaoContas() { return versao; }

String criarConta(const String& nome, const String& senha, uint8_t permissoes, const String& quem) {
  String erro = erroNoNome(nome);
  if (erro.isEmpty()) erro = erroNaSenha(senha);
  if (!erro.isEmpty()) return erro;
  if (procurar(nome.c_str()) >= 0) return F("Já existe uma conta com esse nome.");
  if (totalContas >= MAX_CONTAS) return F("Limite de contas atingido: apague uma antes.");
  const ListaContas& anterior = copiaDaLista();
  if (!preencher(contas[totalContas], nome.c_str(), nivelComPermissoes(Nivel::USUARIO, permissoes), senha.c_str())) {
    return ERRO_MEMORIA;
  }
  totalContas++;
  if (!mudou(anterior)) return ERRO_FLASH;
  registrar("Conta criada (%s): %s, pode: %s", quem.c_str(), nome.c_str(), textoPermissoes(permissoes).c_str());
  return String();
}

String definirPermissoes(const String& nome, uint8_t permissoes, const String& quem) {
  int i = procurar(nome.c_str());
  if (i < 0) return F("Conta não encontrada.");
  if (nivelDe(contas[i]) == Nivel::ADMIN) return F("O admin pode tudo: as permissões dele não mudam.");
  permissoes &= TODAS_PERMISSOES;
  uint8_t antes = permissoesDe(contas[i]);
  if (permissoes == antes) return String();
  const ListaContas& anterior = copiaDaLista();
  contas[i].nivel = nivelComPermissoes(Nivel::USUARIO, permissoes);
  if (!mudou(anterior)) return ERRO_FLASH;
  registrar("Permissões de %s (%s): %s → %s", nome.c_str(), quem.c_str(), textoPermissoes(antes).c_str(),
            textoPermissoes(permissoes).c_str());
  return String();
}

String apagarConta(const String& nome, const String& quem) {
  if (nome == NOME_ADMIN) return F("A conta admin não pode ser apagada.");
  int i = procurar(nome.c_str());
  if (i < 0) return F("Conta não encontrada.");
  const ListaContas& anterior = copiaDaLista();
  for (uint8_t k = i; k + 1 < totalContas; k++) contas[k] = contas[k + 1];
  totalContas--;
  if (!mudou(anterior)) return ERRO_FLASH;
  registrar("Conta apagada (%s): %s", quem.c_str(), nome.c_str());
  return String();
}

String definirSenha(const String& nome, const String& senha, const String& quem) {
  String erro = erroNaSenha(senha);
  if (!erro.isEmpty()) return erro;
  int i = procurar(nome.c_str());
  if (i < 0) return F("Conta não encontrada.");
  const ListaContas& anterior = copiaDaLista();
  if (!preencher(contas[i], contas[i].nome, contas[i].nivel, senha.c_str())) return ERRO_MEMORIA;
  if (!mudou(anterior)) return ERRO_FLASH;
  registrar("Senha trocada (%s): %s", quem.c_str(), nome.c_str());
  return String();
}

bool restaurarSenhaAdmin() {
  if (!preencher(contas[0], NOME_ADMIN, static_cast<uint8_t>(Nivel::ADMIN), SENHA_FABRICA)) return false;  // sem memória
  // A versão não muda: as portas ficam com a cópia de antes (e a senha de antes do admin) até o
  // primeiro acesso trocar a senha aqui. Na porta, a próxima cópia da portaria volta a valer.
  if (souPorta()) versao = 0;
  adminDeFabrica = true;
  return salvar();
}

bool apagarContas() {
  Preferences p;
  bool ok = p.begin(ESPACO_CONTAS, false) && p.clear();
  p.end();
  return ok;
}

void contasJson(JsonEscritor& j, bool admin) {
  j.abrirObjeto("contas");
  j.logico("daPortaria", souPorta());
  j.numero("total", totalContas);
  j.numero("max", MAX_CONTAS);
  if (souPorta()) {
    j.logico("atualizada", versaoDaPortariaConhecida && versaoDaPortaria == versao);
    j.logico("portariaConhecida", versaoDaPortariaConhecida);
  }
  if (admin) {
    j.abrirLista("lista");
    for (uint8_t i = 0; i < totalContas; i++) {
      j.abrirObjeto();
      j.texto("nome", contas[i].nome);
      j.logico("admin", nivelDe(contas[i]) == Nivel::ADMIN);
      permissoesJson(j, "permissoes", permissoesDe(contas[i]));
      j.fecharObjeto();
    }
    j.fecharLista();
  }
  j.fecharObjeto();
}

// "v=<versão>;n=<quantas>;c=<nome>:<nível>:<sal e resumo cifrados, hexa>,...;p=<permissões negadas>"
// O "p" (desde a 9.0.0) tem um dígito hexa por conta. Fica no fim e o nível vai sem as permissões: uma porta
// na 8.0.3 lê o "c" até o ";" e aceita a lista (sem as permissões, como antes).
String contasParaMensagem() {
  static const char HEXA[] = "0123456789abcdef";
  String s;
  s.reserve(40 + totalContas * (TAM_NOME_MAX + 5 + TAM_SEGREDO * 2));
  char cabecalho[32];
  snprintf(cabecalho, sizeof(cabecalho), "v=%08x;n=%u;c=", static_cast<unsigned>(versao), totalContas);
  s += cabecalho;
  for (uint8_t i = 0; i < totalContas; i++) {
    uint8_t segredo[TAM_SEGREDO];
    memcpy(segredo, contas[i].sal, TAM_SAL);
    memcpy(segredo + TAM_SAL, contas[i].resumo, TAM_RESUMO);
    if (!cifrar(segredo, versao, i)) return String();  // vazia: a porta recusa
    if (i) s += ',';
    s += contas[i].nome;
    s += ':';
    s += static_cast<char>('0' + static_cast<uint8_t>(nivelDe(contas[i])));
    s += ':';
    for (uint8_t b : segredo) {
      s += HEXA[b >> 4];
      s += HEXA[b & 0x0F];
    }
  }
  s += ";p=";
  for (uint8_t i = 0; i < totalContas; i++) s += HEXA[contas[i].nivel >> 4];
  return s;
}

void versaoContasDaPortaria(uint32_t versaoAnunciada, unsigned long agora) {
  versaoDaPortariaConhecida = true;
  versaoDaPortaria = versaoAnunciada;
  if (!wifiConectado() || !versaoAnunciada || versaoAnunciada == versao ||
      (pediu && agora - ultimoPedido < INTERVALO_PEDIDO_MS)) return;
  pediu = true;
  ultimoPedido = agora;
  enviarPara(Papel::PORTEIRO, MSG_PEDIR_CONTAS, String());
}

bool contasDaMensagem(const char* dados) {
  char texto[12];
  if (!campoTexto(dados, "v", texto, sizeof(texto))) return false;
  uint32_t versaoLista = strtoul(texto, nullptr, 16);
  if (versaoDaPortariaConhecida && versaoLista != versaoDaPortaria) return false;
  if (versaoLista == 0) return false;  // lista bloqueada da portaria (registro estragado): fica a cópia de antes
  long quantas = campoNumero(dados, "n", 0);
  const char* p = strstr(dados, ";c=");
  if (!p || quantas < 1 || quantas > MAX_CONTAS) return false;
  p += 3;

  // Monta numa lista separada e só troca se tudo estiver certo.
  Conta nova[MAX_CONTAS];
  uint8_t lidas = 0;
  while (*p && *p != ';' && lidas < quantas) {
    Conta& c = nova[lidas];
    memset(&c, 0, sizeof(c));
    size_t n = 0;
    while (*p && *p != ':' && n < TAM_NOME_MAX) c.nome[n++] = *p++;
    if (*p++ != ':' || n == 0 || erroNoNome(c.nome).length()) return false;
    if (*p != (lidas ? '0' : '1')) return false;  // só a primeira conta (o admin) tem nível de admin
    c.nivel = *p++ - '0';
    if (*p++ != ':') return false;
    uint8_t segredo[TAM_SEGREDO];
    for (size_t b = 0; b < TAM_SEGREDO; b++) {
      int alto = valorHexa(p[0]), baixo = alto < 0 ? -1 : valorHexa(p[1]);
      if (baixo < 0) return false;
      segredo[b] = alto << 4 | baixo;
      p += 2;
    }
    if (!cifrar(segredo, versaoLista, lidas)) return false;
    memcpy(c.sal, segredo, TAM_SAL);
    memcpy(c.resumo, segredo + TAM_SAL, TAM_RESUMO);
    lidas++;
    if (*p == ',') p++;
  }
  if (lidas != quantas || strcmp(nova[0].nome, NOME_ADMIN) != 0) return false;
  // Permissões negadas, um dígito por conta (o admin pode tudo: 0). Sem o campo (portaria na 8.0.3), todas
  // as contas podem tudo, como antes.
  char negadas[MAX_CONTAS + 2];
  if (campoTexto(dados, "p", negadas, sizeof(negadas))) {
    if (strlen(negadas) != lidas) return false;
    for (uint8_t i = 0; i < lidas; i++) {
      int d = valorHexa(negadas[i]);
      if (d < 0 || (i == 0 && d != 0)) return false;
      nova[i].nivel |= d << 4;
    }
  }
  // Admin na senha de fábrica: qualquer um na rede faria o primeiro acesso desta porta. Fica a
  // cópia de antes (a portaria nem oferece uma lista assim; ver porteiro.cpp).
  if (senhaDaConta(nova[0], SENHA_FABRICA)) {
    registrar("Cópia das contas recusada: o admin da portaria está com a senha de fábrica");
    return false;
  }
  // Quem estava com uma sessão aberta e teve a senha trocada sai da página (acesso.cpp: a marca muda).
  memcpy(contas, nova, sizeof(Conta) * lidas);
  totalContas = lidas;
  versao = versaoLista;
  salvar();  // se falhar, a lista vale até reiniciar; depois a porta pede de novo
  adminDeFabrica = false;
  registrar("Contas atualizadas pela portaria (%u contas)", totalContas);
  return true;
}
