// Página e rotas da porta:
//   POST /api/abrir      igual ao botão da porta (pede à portaria); permissão "abrir"
//   POST /api/operacao   tempoAbertura, tempoAlarme, alarmeForcada; permissão "tempos" (a regra vem da portaria)

#include "acesso.h"
#include "config.h"
#include "configuracao.h"
#include "json.h"
#include "logica.h"
#include "porta.h"
#include "registro.h"
#include "web.h"

namespace porta {
namespace {

void tratarAbrir() {
  String usuario;
  if (!exigirPermissao(PODE_ABRIR, &usuario)) return;
  unsigned long agora = millis();
  if (estadoPorta(agora).pedidoPendente) return responderOk("Já tem um pedido esperando a resposta da portaria");
  registrar("%s pediu pela página para abrir a porta", usuario.c_str());
  pedirAbertura(Origem::PAGINA_PORTA, agora);
  const EstadoPorta& e = estadoPorta(agora);
  if (e.pedidoPendente) return responderOk("Pedido enviado à portaria");
  // A portaria está sem comunicação: a porta decidiu na hora.
  if (e.resultado.liberou) return responderOk("Porta liberada (decidido sem a portaria)");
  responderErro(String("Abertura negada: ") + textoMotivo(e.resultado.motivo));
}

void tratarOperacao() {
  String usuario;
  if (!exigirPermissao(PODE_TEMPOS, &usuario)) return;
  long abertura = servidor.arg("tempoAbertura").toInt();
  long alarme = servidor.arg("tempoAlarme").toInt();
  long forcada = servidor.arg("alarmeForcada").toInt();
  if (abertura < TEMPO_ABERTURA_MIN_S || abertura > TEMPO_ABERTURA_MAX_S) {
    return responderErro("Tempo de abertura: de 1 a 60 segundos.");
  }
  if (alarme < TEMPO_ALARME_MIN_S || alarme > TEMPO_ALARME_MAX_S) {
    return responderErro("Tempo do alarme: de 5 a 3600 segundos.");
  }
  if (!servidor.hasArg("alarmeForcada") || forcada < 0 || forcada > TEMPO_ALARME_MAX_S) {
    return responderErro("Alarme de porta forçada: de 0 (desligado) a 3600 segundos.");
  }
  ConfigOperacao anterior = cfgOperacao;
  cfgOperacao.tempoAberturaS = abertura;
  cfgOperacao.tempoAlarmeS = alarme;  // a regra "sem comunicação" vem da portaria (porta.cpp)
  cfgOperacao.alarmeForcadaS = forcada;
  if (!salvarOperacao()) {
    cfgOperacao = anterior;
    return responderErro("Não consegui gravar na flash. Nada mudou.");
  }
  registrarMudanca("Funcionamento", usuario, "abertura", String(anterior.tempoAberturaS) + " s",
                   String(cfgOperacao.tempoAberturaS) + " s");
  registrarMudanca("Funcionamento", usuario, "alarme", String(anterior.tempoAlarmeS) + " s",
                   String(cfgOperacao.tempoAlarmeS) + " s");
  auto textoForcada = [](uint16_t s) { return s ? String(s) + " s" : String("desligado"); };
  registrarMudanca("Funcionamento", usuario, "alarme de porta forçada", textoForcada(anterior.alarmeForcadaS),
                   textoForcada(cfgOperacao.alarmeForcadaS));
  responderOk("Salvo. Já está valendo.");
}

}  // namespace

void json(JsonEscritor& j, unsigned long agora) {
  const EstadoPorta& e = estadoPorta(agora);
  const Entrada& sensor = sensorDaPorta();
  j.abrirObjeto("porta");
  j.logico("liberada", e.liberada);
  j.numeroU("restante", restanteLiberacaoMs(agora));
  j.texto("origem", textoOrigem(e.origem));
  j.logico("comBypass", e.comBypass);
  j.logico("aberta", sensor.ativa());
  j.numeroU("abertaHa", sensor.ativa() ? (agora - sensor.mudouEm()) / 1000 : 0);
  j.logico("alarme", e.alarme);
  j.logico("sinaleira", sinaleiraDaPorta().ligada());
  j.texto("modo", String(e.modo));
  j.logico("pedido", e.pedidoPendente);
  j.logico("portaria", e.portariaComunicando);
  j.logico("bypass", e.bypassPortaria);

  j.abrirObjeto("outra");
  j.texto("nome", nomeExibicao(outraPorta(meuPapel())));
  j.logico("comunicando", e.outra.comunicando);
  j.logico("liberada", e.outra.liberada);
  j.logico("aberta", e.outra.aberta);
  j.fecharObjeto();

  if (e.resultado.existe) {
    j.abrirObjeto("resultado");
    j.logico("liberou", e.resultado.liberou);
    j.texto("motivo", textoMotivo(e.resultado.motivo));
    j.texto("origem", textoOrigem(e.resultado.origem));
    j.texto("decidiu", e.resultado.pelaPortaria ? "pela portaria" : "pela própria porta");
    j.numeroU("ha", (agora - e.resultado.quando) / 1000);
    j.fecharObjeto();
  } else {
    j.nulo("resultado");
  }

  j.abrirLista("entradas");
  entradaJson(j, "Sensor da porta", sensor, "aberta", "fechada", false, agora);
  entradaJson(j, "Facial", facialDaPorta(), "acionado", "em repouso", true, agora);
  entradaJson(j, "Botão", botaoDaPorta(), "apertado", "solto", true, agora);
  j.fecharLista();

  j.abrirLista("saidas");
  saidaJson(j, "Relé do eletroímã", imaDaPorta(), "ligado (ímã solto)", "desligado (ímã travando)");
  saidaJson(j, "Relé da sinaleira", sinaleiraDaPorta(), "ligado (acesa)", "desligado (apagada)");
  j.fecharLista();

  j.abrirObjeto("cfg");
  j.numero("tempoAbertura", cfgOperacao.tempoAberturaS);
  j.numero("tempoAlarme", cfgOperacao.tempoAlarmeS);
  j.numero("alarmeForcada", cfgOperacao.alarmeForcadaS);
  j.logico("liberarSemComunicacao", cfgOperacao.liberarSemComunicacao);
  j.fecharObjeto();
  j.fecharObjeto();
}

void registrarRotas(WebServer& s) {
  s.on("/api/abrir", HTTP_POST, tratarAbrir);
  s.on("/api/operacao", HTTP_POST, tratarOperacao);
}

}  // namespace porta
