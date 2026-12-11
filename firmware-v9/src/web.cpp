#include "web.h"
#include <WiFi.h>
#include <time.h>
#include "acesso.h"
#include "atualizacao.h"
#include "config.h"
#include "configuracao.h"
#include "contas.h"
#include "json.h"
#include "logica.h"
#include "logo.h"
#include "paginas_gz.h"  // gerado por scripts/paginas.py
#include "papel.h"
#include "protocolo.h"
#include "radio_now.h"
#include "rede_wifi.h"
#include "registro.h"
#include "sistema.h"

namespace {
// O WebServer atende uma conexão por vez e espera até 5 s pelo pedido de uma conexão aberta e parada
// (o navegador abre conexões de reserva), com o pedido da página na fila atrás dela. Com outra conexão
// esperando, larga a parada antes; sozinha, uma conexão lenta continua sendo atendida.
class Servidor : public WebServer {
 public:
  using WebServer::WebServer;
  void handleClient() override {
    if (_currentStatus == HC_WAIT_READ && millis() - _statusChange >= ESPERA_PEDIDO_WEB_MS &&
        _server.hasClient() && !_currentClient.available()) {  // available() por último: menos corrida
      _currentClient.stop();  // a base vê a conexão fechada e limpa o resto, como em qualquer outra
    }
    WebServer::handleClient();
  }
};
Servidor servidorDaPlaca(80);
}  // namespace

WebServer& servidor = servidorDaPlaca;

namespace {

String ipTexto(uint32_t ip) { return ip ? IPAddress(ip).toString() : String(); }

// Para o registro de mudanças da rede: "automático" ou "192.168.0.50/24 gw 192.168.0.1".
String textoIp(const ConfigRede& c) {
  if (c.dhcp) return String("automático");
  return ipTexto(c.ip) + "/" + String(__builtin_popcount(c.mascara)) + " gw " + ipTexto(c.gateway);
}
String textoDns(const ConfigRede& c) {
  if (c.dhcp) return String("automático");
  return c.dns ? ipTexto(c.dns) : String("o gateway");
}
String textoSsid(const char* ssid) { return ssid[0] ? String("\"") + ssid + "\"" : String("nenhum"); }

void enviarJson(const String& json) {
  servidor.sendHeader("Cache-Control", "no-store");
  servidor.send(200, "application/json", json);
}

void enviarLogo(const uint8_t* png, size_t tamanho) {
  servidor.sendHeader("Cache-Control", "public, max-age=604800");  // a página pede com ?v=<versão>
  servidor.send_P(200, "image/png", reinterpret_cast<const char*>(png), tamanho);
}

// Sem login: a página só tem o código; os dados vêm de /api/estado, que pede login.
// Vai já comprimida (gzip): todo navegador aceita.
void tratarPagina() {
  const uint8_t* gz = PAGINA_INICIAL_GZ;
  size_t tamanho = sizeof(PAGINA_INICIAL_GZ);
  if (souPortaria()) {
    gz = PAGINA_PORTARIA_GZ;
    tamanho = sizeof(PAGINA_PORTARIA_GZ);
  } else if (souPorta()) {
    gz = PAGINA_PORTA_GZ;
    tamanho = sizeof(PAGINA_PORTA_GZ);
  }
  servidor.sendHeader("Cache-Control", "no-store");
  servidor.sendHeader("Content-Encoding", "gzip");
  servidor.send_P(200, "text/html; charset=utf-8", reinterpret_cast<const char*>(gz), tamanho);
}

void tratarEstado() {
  String usuario;
  Nivel nivel;
  if (!exigirLogin(&usuario, &nivel)) return;
  bool admin = nivel == Nivel::ADMIN;
  unsigned long agora = millis();
  bool conectado = wifiConectado();
  String s;
  s.reserve(9000);
  JsonEscritor j(s);
  j.abrirObjeto();

  j.abrirObjeto("conta");
  j.texto("nome", usuario);
  j.logico("admin", admin);
  j.logico("trocarSenha", admin && senhaAdminDeFabrica());
  permissoesJson(j, "permissoes", permissoesDaConta(usuario.c_str()));
  j.fecharObjeto();
  contasJson(j, admin);

  j.logico("papelDefinido", papelDefinido());
  j.texto("papel", papelDefinido() ? nomeInterno(meuPapel()) : "");
  j.texto("nome", nomeDestaPlaca());
  j.texto("perfil", PERFIL_NOME);
  j.texto("placa", PERFIL_DESCRICAO);
  j.texto("fw", FW_VERSAO);
  j.texto("carimbo", FW_CARIMBO);
  j.numeroU("up", agora / 1000);
  j.texto("reinicio", motivoDoReinicio());
  j.numero("boot", numeroDoBoot());
  j.numeroU("heap", ESP.getFreeHeap());
  j.texto("conflito", conflitoDePapel());
  j.numeroU("rejeitadas", mensagensRecusadas());

  char impressao[5];
  impressaoDaChave(impressao);
  j.abrirObjeto("chave");
  j.logico("definida", chaveGrupoDefinida());
  j.texto("impressao", impressao);
  j.fecharObjeto();
  sistemaJson(j);
  diarioJson(j);

  j.abrirObjeto("wifi");
  j.logico("conectado", conectado);
  j.texto("ssid", conectado ? WiFi.SSID() : String());
  j.texto("ip", conectado ? WiFi.localIP().toString() : String());
  j.texto("mascara", conectado ? WiFi.subnetMask().toString() : String());
  j.texto("gateway", conectado ? WiFi.gatewayIP().toString() : String());
  j.texto("dns", conectado ? WiFi.dnsIP().toString() : String());
  j.numero("rssi", conectado ? WiFi.RSSI() : 0);
  j.numero("canal", wifiCanal());
  j.logico("espNow", espNowAtivo());
  j.texto("mac", WiFi.macAddress());
  j.texto("host", nomeHost());
  j.fecharObjeto();

  j.abrirObjeto("ap");
  j.logico("ligado", redePropriaLigada());
  j.texto("nome", nomeRedePropria());
  j.texto("ip", ipRedePropria().toString());
  j.numero("clientes", clientesRedePropria());
  j.logico("senhaDeFabrica", senhaRedePropriaDeFabrica());
  j.fecharObjeto();

  j.abrirObjeto("cfgRede");
  j.texto("ssid", cfgRede.ssid);
  j.logico("dhcp", cfgRede.dhcp);
  j.texto("ip", ipTexto(cfgRede.ip));
  j.texto("mascara", ipTexto(cfgRede.mascara));
  j.texto("gateway", ipTexto(cfgRede.gateway));
  j.texto("dns", ipTexto(cfgRede.dns));
  j.numero("grupo", cfgRede.grupo);
  j.fecharObjeto();

  j.abrirLista("pares");
  for (uint8_t i = 0; i < NUM_PAPEIS; i++) {
    Papel p = static_cast<Papel>(i);
    j.abrirObjeto();
    j.texto("nome", nomeExibicao(p));
    if (papelDefinido() && p == meuPapel()) {
      j.logico("eu", true);
      j.logico("online", true);
      j.texto("ip", conectado              ? WiFi.localIP().toString()
                    : redePropriaLigada() ? ipRedePropria().toString()
                                          : String());
      j.numero("rssi", conectado ? WiFi.RSSI() : 0);
      j.texto("fw", FW_VERSAO);
      j.numeroU("up", agora / 1000);
    } else {
      const InfoPar& par = infoPar(p);
      j.logico("eu", false);
      j.logico("online", parOnline(p));
      j.logico("conhecido", par.conhecida);
      j.texto("ip", conectado && static_cast<uint32_t>(par.ip) ? par.ip.toString() : String());
      j.numero("rssi", par.rssi);
      j.texto("fw", par.fw);
      j.numeroU("up", par.ligadaS);
    }
    j.fecharObjeto();
  }
  j.fecharLista();

  j.abrirLista("registro");
  registroJson(j);
  j.fecharLista();

  logicaJson(j, agora);
  j.fecharObjeto();
  enviarJson(s);
}

void tratarSalvarRede() {
  String usuario;
  if (!exigirAdmin(&usuario)) return;
  String ssid = servidor.arg("ssid");
  String senha = servidor.arg("senha");
  bool dhcp = servidor.hasArg("dhcp");
  long grupo = servidor.arg("grupo").toInt();
  IPAddress ip, mascara, gateway, dns;

  if (ssid.length() == 0 || ssid.length() > 32) return responderErro("Nome do Wi-Fi inválido (de 1 a 32 caracteres).");
  if (senha.length() > 0 && (senha.length() < 8 || senha.length() > 63)) {
    return responderErro("A senha do Wi-Fi precisa ter de 8 a 63 caracteres.");
  }
  if (grupo < 1 || grupo > GRUPO_MAX) return responderErro("Grupo inválido (de 1 a 99).");
  if (!dhcp) {
    if (!ip.fromString(servidor.arg("ip")) || !mascara.fromString(servidor.arg("mascara")) ||
        !gateway.fromString(servidor.arg("gateway"))) {
      return responderErro("IP, máscara ou gateway em formato errado (ex.: 192.168.0.50). Nada foi salvo.");
    }
    if (!mascaraValida(mascara)) return responderErro("Máscara inválida (o normal é 255.255.255.0). Nada foi salvo.");
    if (!redeValida(ip, gateway, mascara)) {
      return responderErro(
          "O IP tem que estar na mesma faixa do gateway e ser diferente dele "
          "(ex.: gateway 192.168.0.1, placa 192.168.0.50). Nada foi salvo.");
    }
    String textoDns = servidor.arg("dns");
    textoDns.trim();
    if (textoDns.length() && !dns.fromString(textoDns)) return responderErro("DNS em formato errado. Nada foi salvo.");
  }

  // Senha em branco mantém a atual; mas, se o nome do Wi-Fi mudou, é uma rede sem senha.
  bool mesmaRede = ssid == cfgRede.ssid;
  ConfigRede anterior = cfgRede;
  strlcpy(cfgRede.ssid, ssid.c_str(), sizeof(cfgRede.ssid));
  if (senha.length() || !mesmaRede) {
    memset(cfgRede.senha, 0, sizeof(cfgRede.senha));
    strlcpy(cfgRede.senha, senha.c_str(), sizeof(cfgRede.senha));
  }
  cfgRede.dhcp = dhcp;
  if (!dhcp) {
    cfgRede.ip = ip;
    cfgRede.mascara = mascara;
    cfgRede.gateway = gateway;
    cfgRede.dns = dns;
  }
  cfgRede.grupo = grupo;
  if (!salvarRede()) {
    cfgRede = anterior;
    return responderErro("Não consegui gravar a rede na flash. Nada mudou.");
  }
  registrarMudanca("Rede", usuario, "Wi-Fi", textoSsid(anterior.ssid), textoSsid(cfgRede.ssid));
  if (strcmp(anterior.senha, cfgRede.senha) != 0) registrar("Rede (%s): senha do Wi-Fi trocada", usuario.c_str());
  registrarMudanca("Rede", usuario, "IP", textoIp(anterior), textoIp(cfgRede));
  registrarMudanca("Rede", usuario, "DNS", textoDns(anterior), textoDns(cfgRede));
  registrarMudanca("Rede", usuario, "grupo", String(anterior.grupo), String(cfgRede.grupo));

  String s;
  JsonEscritor j(s);
  j.abrirObjeto();
  j.logico("ok", true);
  j.texto("msg", "Rede salva. A placa vai reiniciar.");
  if (!dhcp) j.texto("novoIp", ip.toString());
  j.fecharObjeto();
  enviarJson(s);
  agendarReinicio("rede salva pela página");
}

// A procura roda em segundo plano; a página pergunta de novo até a lista ficar pronta.
void tratarRedes() {
  if (!exigirAdmin()) return;
  // Sem o roteador, a placa procura por ele um canal por vez (rede_wifi.cpp) e as duas procuras se atrapalhariam.
  if (wifiBuscaFatiada() && !wifiConectado())
    return responderErro("Sem o roteador, a placa já procura por ele sozinha: digite o nome da rede.", 409);
  int16_t n = WiFi.scanComplete();
  if (n != WIFI_SCAN_RUNNING && (servidor.hasArg("novo") || n == WIFI_SCAN_FAILED)) {
    // A procura tira o rádio do canal das outras placas: não no meio de uma passagem.
    if (condicaoCritica()) return responderErro("Espere a porta fechar e travar antes de procurar redes.", 409);
    WiFi.scanDelete();
    n = WiFi.scanNetworks(true, false, false, 120);  // 120 ms por canal (o padrão é 300): menos tempo fora
    if (n == WIFI_SCAN_FAILED) return responderErro("Não consegui começar a procura. Tente de novo.", 503);
  }
  String s;
  JsonEscritor j(s);
  j.abrirObjeto();
  if (n < 0) {
    j.logico("procurando", true);
  } else {
    j.abrirLista("redes");
    for (int16_t i = 0; i < n; i++) {
      String nome = WiFi.SSID(i);
      if (nome.isEmpty()) continue;  // rede oculta
      bool repetida = false;         // o mesmo nome em mais de um roteador: a lista já vem do mais forte
      for (int16_t k = 0; k < i && !repetida; k++) repetida = WiFi.SSID(k) == nome;
      if (repetida) continue;
      j.abrirObjeto();
      j.texto("ssid", nome);
      j.numero("rssi", WiFi.RSSI(i));
      j.logico("aberta", WiFi.encryptionType(i) == WIFI_AUTH_OPEN);
      j.fecharObjeto();
    }
    j.fecharLista();
    WiFi.scanDelete();
  }
  j.fecharObjeto();
  enviarJson(s);
}

void tratarReiniciar() {
  String usuario;
  if (!exigirPermissao(PODE_REINICIAR, &usuario)) return;
  responderOk("A placa vai reiniciar.");
  String motivo = "pedido pela página (" + usuario + ")";
  agendarReinicio(motivo.c_str());
}

// Qualquer conta troca a própria senha, informando a atual. No primeiro acesso (admin com a senha
// de fábrica), troca junto a senha da rede própria. Nas portas, só o primeiro acesso: as contas
// vêm da portaria.
void tratarMinhaSenha() {
  String usuario;
  Nivel nivel;
  if (!exigirLogin(&usuario, &nivel)) return;
  bool primeiroAcesso = nivel == Nivel::ADMIN && senhaAdminDeFabrica();
  if (souPorta() && !primeiroAcesso) return responderErro("Troque a senha na página da portaria.");
  Nivel conferido;
  if (!conferirSenha(usuario.c_str(), servidor.arg("atual").c_str(), conferido)) {
    return responderErro("A senha atual não confere.");
  }
  String nova = servidor.arg("nova");
  // Confere a senha nova da conta antes de gravar qualquer coisa: uma senha recusada não pode
  // deixar a rede própria já trocada.
  String erro = erroNaSenha(nova);
  if (erro.length()) return responderErro(erro);
  String ap = servidor.arg("redePropria");
  if (nivel == Nivel::ADMIN && (ap.length() || senhaRedePropriaDeFabrica())) {
    if (ap == SENHA_FABRICA) return responderErro("Escolha uma senha da rede própria diferente da de fábrica.");
    erro = definirSenhaRedePropria(ap);
    if (erro.length()) return responderErro(erro);
    registrar("Senha da rede própria trocada (%s)", usuario.c_str());
  }
  erro = definirSenha(usuario, nova, usuario);
  if (erro.length()) return responderErro(erro);
  encerrarSessoesDe(usuario.c_str(), true);
  responderOk(primeiroAcesso ? "Senhas trocadas. A rede própria da placa usa a senha nova na próxima vez que ligar."
                             : "Sua senha foi trocada.");
}

// Só a senha da rede própria (admin, confirmando com a senha da conta). A rede própria usa a senha
// nova na próxima vez que ligar: trocar agora derrubaria quem está conectado nela.
void tratarRedePropria() {
  String usuario;
  if (!exigirAdmin(&usuario)) return;
  Nivel conferido;
  if (!conferirSenha(usuario.c_str(), servidor.arg("atual").c_str(), conferido)) {
    return responderErro("A senha da sua conta não confere.");
  }
  String nova = servidor.arg("senha");
  if (nova == SENHA_FABRICA) return responderErro("Escolha uma senha diferente da de fábrica.");
  String erro = definirSenhaRedePropria(nova);
  if (erro.length()) return responderErro(erro);
  registrar("Senha da rede própria trocada (%s)", usuario.c_str());
  responderOk("Senha da rede própria trocada. Vale na próxima vez que ela ligar (ou depois de reiniciar a placa).");
}

// Papel da placa (admin): vale depois do reinício.
void tratarPapel() {
  String usuario;
  if (!exigirAdmin(&usuario)) return;
  String codigo = servidor.arg("papel");
  Papel p;
  if (codigo.length() != 1 || !papelDoCodigo(codigo[0], p)) return responderErro("Papel inválido.");
  if (papelDefinido() && meuPapel() == p) return responderOk("Esta placa já é a " + String(nomeExibicao(p)) + ".");
  if (condicaoCritica()) return responderErro("Espere a porta fechar e travar antes de mudar o papel da placa.", 409);
  if (!salvarPapel(indice(p))) return responderErro("Não consegui gravar o papel na flash.");
  registrarMudanca("Papel da placa", usuario, "",
                   papelDefinido() ? String(nomeExibicao(meuPapel())) : String("sem papel"), nomeExibicao(p));
  responderOk(String("Esta placa agora é a ") + nomeExibicao(p) + ". Ela vai reiniciar.");
  agendarReinicio("papel da placa mudado pela página");
}

// Chave do grupo (admin): só entra, nunca sai. A página mostra a impressão para comparar.
void tratarChave() {
  String usuario;
  if (!exigirAdmin(&usuario)) return;
  char antes[5];
  impressaoDaChave(antes);  // "----" sem chave
  String erro = definirChaveGrupo(servidor.arg("chave"));
  if (erro.length()) return responderErro(erro);
  char impressao[5];
  impressaoDaChave(impressao);
  registrar("Chave do grupo definida (%s): impressão %s → %s", usuario.c_str(), antes, impressao);
  if (!papelDefinido()) return responderOk(String("Chave salva (impressão ") + impressao + ").");
  responderOk(String("Chave salva (impressão ") + impressao + "). A placa vai reiniciar para usar a chave.");
  agendarReinicio("chave do grupo mudada pela página");
}

void tratarHistorico() {
  if (!exigirLogin()) return;
  uint32_t antes = strtoul(servidor.arg("antes").c_str(), nullptr, 10);
  String s;
  s.reserve(4500);
  JsonEscritor j(s);
  j.abrirObjeto();
  j.abrirLista("eventos");
  historicoJson(j, antes, 25);
  j.fecharLista();
  j.fecharObjeto();
  enviarJson(s);
}

void tratarLimparHistorico() {
  String usuario;
  if (!exigirAdmin(&usuario)) return;
  if (!limparHistorico(usuario.c_str())) return responderErro("Não consegui apagar o diário da flash.");
  responderOk("Diário apagado.");
}

void tratarFabrica() {
  String usuario;
  if (!exigirAdmin(&usuario)) return;
  if (condicaoCritica()) return responderErro("Espere a porta fechar e travar antes de restaurar a fábrica.", 409);
  bool ok = apagarConfiguracao();
  ok = apagarContas() && ok;
  if (!ok) {
    registrar("ERRO: padrão de fábrica pela página (%s): a flash falhou no meio", usuario.c_str());
    return responderErro("Não consegui apagar tudo da flash. Tente de novo; se repetir, grave pelo cabo com erase.");
  }
  registrar("Padrão de fábrica restaurado pela página (%s): papel, rede, senhas, chave e contas apagados", usuario.c_str());
  responderOk("Tudo apagado. A placa vai reiniciar como nova (o diário de eventos continua).");
  agendarReinicio("padrão de fábrica pela página", true);
}

void tratarSairDoModoSeguro() {
  if (!exigirAdmin()) return;
  responderOk("A placa vai reiniciar normal.");
  sairDoModoSeguro();
}

}  // namespace

void registrarMudanca(const char* assunto, const String& usuario, const char* oque, const String& antes,
                      const String& depois) {
  if (antes == depois) return;
  if (oque[0]) {
    registrar("%s (%s): %s %s → %s", assunto, usuario.c_str(), oque, antes.c_str(), depois.c_str());
  } else {
    registrar("%s (%s): %s → %s", assunto, usuario.c_str(), antes.c_str(), depois.c_str());
  }
}

void responderOk(const String& mensagem) {
  String s;
  JsonEscritor j(s);
  j.abrirObjeto();
  j.logico("ok", true);
  j.texto("msg", mensagem);
  j.fecharObjeto();
  enviarJson(s);
}

void responderErro(const String& erro, int codigo) {
  String s;
  JsonEscritor j(s);
  j.abrirObjeto();
  j.logico("ok", false);
  j.texto("erro", erro);
  j.fecharObjeto();
  servidor.sendHeader("Cache-Control", "no-store");
  servidor.send(codigo, "application/json", s);
}

void entradaJson(JsonEscritor& j, const char* nome, const Entrada& e, const char* textoAtiva, const char* textoInativa,
                 bool podeTravar, unsigned long agora) {
  j.abrirObjeto();
  j.texto("nome", nome);
  j.numero("pino", e.pino());
  j.logico("ativa", e.ativa());
  j.texto("textoAtiva", textoAtiva);
  j.texto("textoInativa", textoInativa);
  j.numeroU("ha", (agora - e.mudouEm()) / 1000);
  j.numeroU("cont", e.acionamentos());
  j.logico("travada", podeTravar && e.ativa() && agora - e.mudouEm() > ENTRADA_TRAVADA_MS);
  j.fecharObjeto();
}

void saidaJson(JsonEscritor& j, const char* nome, const Saida& s, const char* textoLigada, const char* textoDesligada) {
  j.abrirObjeto();
  j.texto("nome", nome);
  j.numero("pino", s.pino());
  j.logico("ativa", s.ligada());
  j.texto("textoAtiva", textoLigada);
  j.texto("textoInativa", textoDesligada);
  j.fecharObjeto();
}

void iniciarWeb() {
  iniciarAcesso();
  servidor.on("/", HTTP_GET, tratarPagina);
  servidor.on("/logo-claro.png", HTTP_GET, [] { enviarLogo(LOGO_CLARO, sizeof(LOGO_CLARO)); });
  servidor.on("/logo-escuro.png", HTTP_GET, [] { enviarLogo(LOGO_ESCURO, sizeof(LOGO_ESCURO)); });
  servidor.on("/api/estado", HTTP_GET, tratarEstado);
  servidor.on("/api/rede", HTTP_POST, tratarSalvarRede);
  servidor.on("/api/redes", HTTP_GET, tratarRedes);
  servidor.on("/api/reiniciar", HTTP_POST, tratarReiniciar);
  servidor.on("/api/minha-senha", HTTP_POST, tratarMinhaSenha);
  servidor.on("/api/rede-propria", HTTP_POST, tratarRedePropria);
  servidor.on("/api/papel", HTTP_POST, tratarPapel);
  servidor.on("/api/chave", HTTP_POST, tratarChave);
  servidor.on("/api/registro", HTTP_GET, tratarHistorico);
  servidor.on("/api/registro/limpar", HTTP_POST, tratarLimparHistorico);
  servidor.on("/api/fabrica", HTTP_POST, tratarFabrica);
  servidor.on("/api/modo-seguro/sair", HTTP_POST, tratarSairDoModoSeguro);
  registrarRotaAtualizacao();
  registrarRotasLogica(servidor);
  servidor.on("/favicon.ico", HTTP_GET, [] { servidor.send(204); });
  servidor.onNotFound([] { servidor.send(404, "text/plain; charset=utf-8", "não encontrado"); });
  servidor.begin();
}

void atualizarWeb() { servidor.handleClient(); }
