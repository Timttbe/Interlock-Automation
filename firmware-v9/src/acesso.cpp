#include "acesso.h"
#include <mbedtls/base64.h>
#include "json.h"
#include "registro.h"
#include "web.h"

namespace {

constexpr uint8_t MAX_SESSOES = 8;
constexpr uint8_t MAX_SESSOES_POR_CONTA = 3;
constexpr size_t TAM_TOKEN = 32;
constexpr unsigned long SESSAO_PARADA_MS = 12UL * 60 * 60 * 1000;
constexpr uint8_t TENTATIVAS = 5;         // senhas erradas do mesmo IP em JANELA_TENTATIVAS_MS...
constexpr uint8_t TENTATIVAS_GERAL = 20;  // ...ou de todos os IPs juntos
constexpr unsigned long JANELA_TENTATIVAS_MS = 60000;
constexpr unsigned long BLOQUEIO_MS = 30000;
constexpr uint8_t IPS_LEMBRADOS = 8;
constexpr unsigned long LEMBRAR_BASIC_MS = 600000;

struct Sessao {
  bool usada = false;
  char token[TAM_TOKEN + 1] = "";
  char nome[TAM_NOME_MAX + 1] = "";
  uint32_t marca = 0;  // marcaDaConta() no login: a senha mudou, a sessão acaba
  unsigned long ultimoUso = 0;
};
Sessao sessoes[MAX_SESSOES];

// Senhas erradas, por IP e de todos juntos
struct Tentativas {
  uint32_t ip = 0;
  uint8_t erradas = 0;
  unsigned long primeira = 0;
  bool bloqueado = false;
  unsigned long bloqueadoEm = 0;
};
Tentativas porIp[IPS_LEMBRADOS];
Tentativas geral;

// Último usuário e senha no cabeçalho (curl): conferir de novo a cada pedido custaria ~100 ms.
String ultimoBasic;
unsigned long ultimoBasicEm = 0;
bool ultimoBasicAdmin = false;
char ultimoBasicNome[TAM_NOME_MAX + 1] = "";
uint32_t ultimoBasicMarca = 0;

const char* CABECALHOS[] = {"Cookie", "Authorization"};  // collectHeaders() não aceita a lista como const

// Primeiro acesso: com a senha de fábrica, o admin só pode ver o estado e trocar a senha.
bool rotaLiberadaNoPrimeiroAcesso() {
  const String& uri = servidor.uri();
  return uri == "/api/estado" || uri == "/api/minha-senha" || uri == "/api/sair";
}

String ipDoPedido() { return servidor.client().remoteIP().toString(); }

// Valor do cookie "sessao" do pedido, ou vazio.
String tokenDoPedido() {
  String cookies = servidor.header("Cookie");
  int inicio = 0;
  while (inicio < static_cast<int>(cookies.length())) {
    int fim = cookies.indexOf(';', inicio);
    if (fim < 0) fim = cookies.length();
    String par = cookies.substring(inicio, fim);
    par.trim();
    if (par.startsWith("sessao=")) return par.substring(7);
    inicio = fim + 1;
  }
  return String();
}

Sessao* sessaoDoPedido() {
  String token = tokenDoPedido();
  if (token.length() != TAM_TOKEN) return nullptr;
  unsigned long agora = millis();
  for (Sessao& s : sessoes) {
    if (!s.usada || token != s.token) continue;
    // A conta foi apagada ou a senha dela mudou (marca 0 ou outra): a sessão acaba.
    if (agora - s.ultimoUso > SESSAO_PARADA_MS || marcaDaConta(s.nome) != s.marca) {
      s.usada = false;
      return nullptr;
    }
    s.ultimoUso = agora;
    return &s;
  }
  return nullptr;
}

// Lugar para uma sessão nova da conta 'nome': com MAX_SESSOES_POR_CONTA sessões dela, a dela usada
// há mais tempo; senão, uma vaga, ou a usada há mais tempo de todas.
Sessao& vaga(const char* nome) {
  unsigned long agora = millis();
  Sessao* livre = nullptr;
  Sessao* maisVelha = nullptr;
  Sessao* maisVelhaDaConta = nullptr;
  uint8_t daConta = 0;
  for (Sessao& s : sessoes) {
    if (!s.usada) {
      if (!livre) livre = &s;
      continue;
    }
    if (!maisVelha || agora - s.ultimoUso > agora - maisVelha->ultimoUso) maisVelha = &s;
    if (strcmp(s.nome, nome) != 0) continue;
    daConta++;
    if (!maisVelhaDaConta || agora - s.ultimoUso > agora - maisVelhaDaConta->ultimoUso) maisVelhaDaConta = &s;
  }
  if (daConta >= MAX_SESSOES_POR_CONTA) return *maisVelhaDaConta;
  if (livre) return *livre;
  return *maisVelha;
}

bool bloqueado(Tentativas& t, unsigned long agora) {
  if (t.bloqueado && agora - t.bloqueadoEm >= BLOQUEIO_MS) {
    t.bloqueado = false;
    t.erradas = 0;
  }
  return t.bloqueado;
}

// Conta uma senha errada. Devolve true se acabou de bloquear.
bool contarErrada(Tentativas& t, uint8_t limite, unsigned long agora) {
  if (t.erradas == 0 || agora - t.primeira > JANELA_TENTATIVAS_MS) {
    t.erradas = 0;
    t.primeira = agora;
  }
  if (t.bloqueado || ++t.erradas < limite) return false;
  t.bloqueado = true;
  t.bloqueadoEm = agora;
  return true;
}

// As tentativas do IP do pedido. 'criar': se ele ainda não tem, ocupa um lugar vago ou o de um IP
// sem bloqueio (o que começou a errar há mais tempo).
Tentativas* tentativasDoIp(bool criar, unsigned long agora) {
  uint32_t ip = static_cast<uint32_t>(servidor.client().remoteIP());
  for (Tentativas& t : porIp) {
    if (t.ip == ip) return &t;
  }
  if (!criar) return nullptr;
  Tentativas* escolhida = nullptr;
  for (Tentativas& t : porIp) {
    if (t.ip == 0) {
      escolhida = &t;
      break;
    }
    if (bloqueado(t, agora)) continue;
    if (!escolhida || agora - t.primeira > agora - escolhida->primeira) escolhida = &t;
  }
  if (!escolhida) escolhida = &porIp[0];  // todos bloqueados: o bloqueio geral também já está valendo
  *escolhida = Tentativas();
  escolhida->ip = ip;
  return escolhida;
}

bool loginBloqueado(unsigned long agora) {
  if (bloqueado(geral, agora)) return true;
  Tentativas* t = tentativasDoIp(false, agora);
  return t && bloqueado(*t, agora);
}

void anotarSenhaErrada(unsigned long agora) {
  if (contarErrada(*tentativasDoIp(true, agora), TENTATIVAS, agora)) {
    registrar("Login bloqueado por 30 s para %s: muitas senhas erradas", ipDoPedido().c_str());
  }
  if (contarErrada(geral, TENTATIVAS_GERAL, agora)) {
    registrar("Login bloqueado por 30 s para todos: muitas senhas erradas, de vários IPs");
  }
}

void tratarEntrar() {
  unsigned long agora = millis();
  if (loginBloqueado(agora)) return responderErro("Muitas senhas erradas. Espere 30 segundos.", 429);
  String nome = servidor.arg("usuario");
  nome.trim();
  nome.toLowerCase();
  String senha = servidor.arg("senha");
  Nivel nivel;
  if (!conferirSenha(nome.c_str(), senha.c_str(), nivel)) {
    // Só mostra o nome se a conta existe: alguém pode ter digitado a senha no campo do usuário.
    if (contaExiste(nome.c_str())) {
      registrar("Senha errada na página para \"%s\" (%s)", nome.c_str(), ipDoPedido().c_str());
    } else {
      registrar("Tentativa de login com usuário que não existe (%s)", ipDoPedido().c_str());
    }
    anotarSenhaErrada(agora);
    return responderErro("Usuário ou senha errados.", 401);
  }

  Sessao& s = vaga(nome.c_str());
  static const char HEXA[] = "0123456789abcdef";
  for (size_t i = 0; i < TAM_TOKEN; i += 8) {
    uint32_t r = esp_random();
    for (size_t k = 0; k < 8; k++) s.token[i + k] = HEXA[(r >> (4 * k)) & 0x0F];
  }
  s.token[TAM_TOKEN] = 0;
  strlcpy(s.nome, nome.c_str(), sizeof(s.nome));
  s.marca = marcaDaConta(s.nome);
  s.ultimoUso = agora;
  s.usada = true;
  servidor.sendHeader("Set-Cookie", String("sessao=") + s.token + "; Path=/; HttpOnly; SameSite=Strict");
  registrar("Entrou na página: %s (%s)", s.nome, ipDoPedido().c_str());
  String json;
  JsonEscritor j(json);
  j.abrirObjeto();
  j.logico("ok", true);
  j.texto("msg", "Olá, " + nome + "!");
  j.logico("trocarSenha", nivel == Nivel::ADMIN && senhaAdminDeFabrica());
  j.fecharObjeto();
  servidor.sendHeader("Cache-Control", "no-store");
  servidor.send(200, "application/json", json);
}

void tratarSair() {
  Sessao* s = sessaoDoPedido();
  if (s) {
    registrar("Saiu da página: %s", s->nome);
    s->usada = false;
  }
  servidor.sendHeader("Set-Cookie", "sessao=; Path=/; Max-Age=0; HttpOnly; SameSite=Strict");
  responderOk("Até logo.");
}

// Usuário e senha de admin no cabeçalho Authorization (HTTP Basic), como manda o curl.
bool adminPeloCabecalho() {
  String cabecalho = servidor.header("Authorization");
  if (!cabecalho.startsWith("Basic ")) return false;
  unsigned long agora = millis();
  // O mesmo cabeçalho de há pouco vale de novo sem conferir, desde que a senha não tenha mudado.
  if (cabecalho == ultimoBasic && agora - ultimoBasicEm < LEMBRAR_BASIC_MS &&
      marcaDaConta(ultimoBasicNome) == ultimoBasicMarca) {
    return ultimoBasicAdmin;
  }
  if (loginBloqueado(agora)) return false;

  String codificado = cabecalho.substring(6);
  codificado.trim();
  unsigned char texto[TAM_NOME_MAX + TAM_SENHA_MAX + 4];
  size_t tamanho = 0;
  bool admin = false;
  ultimoBasicNome[0] = 0;
  if (mbedtls_base64_decode(texto, sizeof(texto) - 1, &tamanho, reinterpret_cast<const unsigned char*>(codificado.c_str()),
                            codificado.length()) == 0) {
    texto[tamanho] = 0;
    char* doisPontos = strchr(reinterpret_cast<char*>(texto), ':');
    if (doisPontos) {
      *doisPontos = 0;
      Nivel nivel;
      // A senha de fábrica não serve para gravar firmware: o primeiro acesso troca antes.
      admin = conferirSenha(reinterpret_cast<char*>(texto), doisPontos + 1, nivel) && nivel == Nivel::ADMIN &&
              !senhaAdminDeFabrica();
      strlcpy(ultimoBasicNome, reinterpret_cast<char*>(texto), sizeof(ultimoBasicNome));
    }
  }
  if (!admin) anotarSenhaErrada(agora);
  ultimoBasic = cabecalho;
  ultimoBasicEm = agora;
  ultimoBasicAdmin = admin;
  ultimoBasicMarca = marcaDaConta(ultimoBasicNome);
  return admin;
}

}  // namespace

void iniciarAcesso() {
  servidor.collectHeaders(CABECALHOS, sizeof(CABECALHOS) / sizeof(CABECALHOS[0]));
  servidor.on("/api/entrar", HTTP_POST, tratarEntrar);
  servidor.on("/api/sair", HTTP_POST, tratarSair);
}

bool exigirLogin(String* nome, Nivel* nivel) {
  Sessao* s = sessaoDoPedido();
  if (!s) {
    responderErro("Entre com seu usuário e senha.", 401);
    return false;
  }
  Nivel n = Nivel::USUARIO;
  contaExiste(s->nome, &n);
  if (n == Nivel::ADMIN && senhaAdminDeFabrica() && !rotaLiberadaNoPrimeiroAcesso()) {
    responderErro("Troque a senha de fábrica antes de usar a página.", 403);
    return false;
  }
  if (nome) *nome = s->nome;
  if (nivel) *nivel = n;
  return true;
}

bool exigirAdmin(String* nome) {
  Nivel nivel;
  if (!exigirLogin(nome, &nivel)) return false;
  if (nivel != Nivel::ADMIN) {
    responderErro("Só o admin pode fazer isso.", 403);
    return false;
  }
  return true;
}

bool exigirPermissao(uint8_t permissao, String* nome) {
  String n;
  if (!exigirLogin(&n)) return false;
  if (!(permissoesDaConta(n.c_str()) & permissao)) {
    responderErro("Sua conta não tem permissão para isso. Peça ao admin.", 403);
    return false;
  }
  if (nome) *nome = n;
  return true;
}

bool adminNoPedido() {
  Sessao* s = sessaoDoPedido();
  Nivel nivel;
  if (s && contaExiste(s->nome, &nivel)) return nivel == Nivel::ADMIN && !senhaAdminDeFabrica();
  return adminPeloCabecalho();
}

void encerrarSessoesDe(const char* nome, bool menosAtual) {
  // A sessão de quem pediu já tem a marca velha (a senha acabou de mudar): procura pelo token.
  String token = menosAtual ? tokenDoPedido() : String();
  for (Sessao& s : sessoes) {
    if (!s.usada || strcmp(s.nome, nome) != 0) continue;
    if (token.length() == TAM_TOKEN && token == s.token) {
      s.marca = marcaDaConta(nome);  // continua, com a senha nova
    } else {
      s.usada = false;
    }
  }
  ultimoBasic = String();
}
