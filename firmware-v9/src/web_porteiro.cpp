// Rotas da portaria (a página e as rotas comuns ficam em web.cpp):
//   POST /api/abrir           porta=A ou B (igual aos botões da portaria); permissão "abrir"
//   POST /api/bypass          ligar=1 ou 0 (o mesmo bypass da chave: vale o último comando); permissão "bypass"
//   POST /api/operacao        admin: regra para porta sem comunicação
//   POST /api/contas/criar    admin: nome, senha, e abrir/bypass/tempos/reiniciar = 1 para cada permissão
//   POST /api/contas/permissoes  admin: nome, e abrir/bypass/tempos/reiniciar = 1 ou 0
//   POST /api/contas/apagar   admin: nome
//   POST /api/contas/senha    admin: nome, senha (define a senha de qualquer conta)

#include "acesso.h"
#include "config.h"
#include "configuracao.h"
#include "contas.h"
#include "json.h"
#include "logica.h"
#include "porteiro.h"
#include "registro.h"
#include "web.h"

namespace portaria {
namespace {

const char* textoPermissao(Motivo m) {
  switch (m) {
    case Motivo::LIBERADO: return "pode abrir";
    case Motivo::LIBERADO_BYPASS: return "pode abrir (bypass)";
    case Motivo::LIBERADO_SEM_COMUNICACAO: return "pode abrir (outra porta sem comunicação)";
    default: return textoMotivo(m);
  }
}

void portaJson(JsonEscritor& j, Papel papel, unsigned long agora) {
  const PortaNaPortaria& p = portaNaPortaria(papel);
  VisaoPorta v = visaoDaPorta(papel, agora);
  Motivo permissao = avaliarAbertura(papel, agora);
  unsigned long desde = agora - p.noticia.em;  // o tempo restante e o "aberta há" vieram nesse estado
  j.abrirObjeto();
  j.texto("letra", papel == Papel::PORTA_A ? "A" : "B");
  j.texto("nome", nomeExibicao(papel));
  j.logico("comunicando", v.comunicando);
  j.logico("liberada", p.liberada);
  j.logico("aberta", p.aberta);
  j.logico("alarme", p.alarme);
  j.numeroU("restante", p.restanteMs > desde ? p.restanteMs - desde : 0);
  j.numeroU("abertaHa", p.aberta ? p.abertaHaS + desde / 1000 : 0);
  j.texto("modo", String(p.modo));
  j.texto("origem", textoOrigem(p.origem));
  j.logico("comBypass", p.comBypass);
  j.logico("buzzer", p.buzzer);
  j.logico("podeAbrir", motivoLibera(permissao));
  j.texto("permissao", textoPermissao(permissao));
  if (p.resultado.existe) {
    j.abrirObjeto("resultado");
    j.logico("aguardando", p.resultado.aguardando);
    j.logico("liberou", p.resultado.liberou);
    j.texto("motivo", textoMotivo(p.resultado.motivo));
    j.texto("origem", textoOrigem(p.resultado.origem));
    j.numeroU("ha", (agora - p.resultado.quando) / 1000);
    j.fecharObjeto();
  } else {
    j.nulo("resultado");
  }
  j.fecharObjeto();
}

void tratarAbrir() {
  String usuario;
  if (!exigirPermissao(PODE_ABRIR, &usuario)) return;
  String porta = servidor.arg("porta");
  if (porta != "A" && porta != "B") return responderErro("Porta inválida.");
  Papel papel = porta == "A" ? Papel::PORTA_A : Papel::PORTA_B;
  registrar("%s pediu pela página para abrir a %s", usuario.c_str(), nomeExibicao(papel));
  Motivo m = abrirPelaPortaria(papel, Origem::PAGINA_PORTARIA, millis());
  if (motivoLibera(m)) return responderOk(String(nomeExibicao(papel)) + ": enviado, esperando a porta confirmar");
  responderErro(String(nomeExibicao(papel)) + ": abertura negada, " + textoMotivo(m));
}

void tratarBypass() {
  String usuario;
  if (!exigirPermissao(PODE_BYPASS, &usuario)) return;
  bool ligar = servidor.arg("ligar") == "1";
  definirBypassDaPagina(ligar, usuario.c_str());
  responderOk(ligar ? "Bypass ligado" : "Bypass desligado");
}

// A regra vale para as três placas: só o admin muda.
void tratarOperacao() {
  String usuario;
  if (!exigirAdmin(&usuario)) return;
  String regra = servidor.arg("semComunicacao");
  if (regra != "0" && regra != "1") return responderErro("Regra inválida: use 0 (bloquear) ou 1 (liberar).");
  ConfigOperacao anterior = cfgOperacao;
  cfgOperacao.liberarSemComunicacao = regra == "1";
  if (!salvarOperacao()) {
    cfgOperacao = anterior;
    return responderErro("Não consegui gravar na flash. Nada mudou.");
  }
  registrarMudanca("Funcionamento", usuario, "sem comunicação", anterior.liberarSemComunicacao ? "libera" : "bloqueia",
                   cfgOperacao.liberarSemComunicacao ? "libera" : "bloqueia");
  responderOk("Salvo. Já está valendo.");
}

// ===== Contas (as portas recebem uma cópia; ver contas.h) =====

String nomeDoPedido() {
  String nome = servidor.arg("nome");
  nome.trim();
  nome.toLowerCase();
  return nome;
}

void responder(const String& erro, const String& mensagem) {
  if (erro.isEmpty()) {
    responderOk(mensagem);
  } else {
    responderErro(erro);
  }
}

// Cada caixa marcada da página vem como "1"; sem o campo, a permissão fica de fora.
uint8_t permissoesDoPedido() {
  uint8_t p = 0;
  for (uint8_t i = 0; i < NUM_PERMISSOES; i++) {
    if (servidor.arg(NOMES_PERMISSOES[i]) == "1") p |= 1 << i;
  }
  return p;
}

void tratarCriarConta() {
  String admin;
  if (!exigirAdmin(&admin)) return;
  String nome = nomeDoPedido();
  responder(criarConta(nome, servidor.arg("senha"), permissoesDoPedido(), admin), "Conta \"" + nome + "\" criada.");
}

void tratarPermissoesDaConta() {
  String admin;
  if (!exigirAdmin(&admin)) return;
  String nome = nomeDoPedido();
  responder(definirPermissoes(nome, permissoesDoPedido(), admin), "Permissões de \"" + nome + "\" salvas.");
}

void tratarApagarConta() {
  String admin;
  if (!exigirAdmin(&admin)) return;
  String nome = nomeDoPedido();
  String erro = apagarConta(nome, admin);
  if (erro.isEmpty()) encerrarSessoesDe(nome.c_str(), false);
  responder(erro, "Conta \"" + nome + "\" apagada.");
}

// O admin define a senha de qualquer conta (inclusive a dele).
void tratarSenhaDaConta() {
  String admin;
  if (!exigirAdmin(&admin)) return;
  String nome = nomeDoPedido();
  String erro = definirSenha(nome, servidor.arg("senha"), admin);
  if (erro.isEmpty()) encerrarSessoesDe(nome.c_str(), nome == admin);
  responder(erro, "Senha de \"" + nome + "\" trocada.");
}

}  // namespace

void json(JsonEscritor& j, unsigned long agora) {
  j.abrirObjeto("portaria");
  j.logico("bypass", bypassAtivo());
  j.logico("chave", chaveBypass().ativa());
  j.logico("pelaChave", bypassPelaChave());

  j.abrirLista("portas");
  portaJson(j, Papel::PORTA_A, agora);
  portaJson(j, Papel::PORTA_B, agora);
  j.fecharLista();

  j.abrirLista("entradas");
  entradaJson(j, "Botão da porta A", botaoPortaA(), "apertado", "solto", true, agora);
  entradaJson(j, "Botão da porta B", botaoPortaB(), "apertado", "solto", true, agora);
  entradaJson(j, "Chave do bypass", chaveBypass(), "ligada", "desligada", false, agora);
  j.fecharLista();

  j.abrirLista("saidas");
  saidaJson(j, "Buzzer da porta A", buzzerDaPorta(Papel::PORTA_A), "tocando", "desligado");
  saidaJson(j, "Buzzer da porta B", buzzerDaPorta(Papel::PORTA_B), "tocando", "desligado");
  j.fecharLista();

  j.abrirObjeto("cfg");
  j.logico("liberarSemComunicacao", cfgOperacao.liberarSemComunicacao);
  j.fecharObjeto();
  j.fecharObjeto();
}

void registrarRotas(WebServer& s) {
  s.on("/api/abrir", HTTP_POST, tratarAbrir);
  s.on("/api/bypass", HTTP_POST, tratarBypass);
  s.on("/api/operacao", HTTP_POST, tratarOperacao);
  s.on("/api/contas/criar", HTTP_POST, tratarCriarConta);
  s.on("/api/contas/apagar", HTTP_POST, tratarApagarConta);
  s.on("/api/contas/senha", HTTP_POST, tratarSenhaDaConta);
  s.on("/api/contas/permissoes", HTTP_POST, tratarPermissoesDaConta);
}

}  // namespace portaria
