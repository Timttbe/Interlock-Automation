// Lógica da portaria (PORTEIRO).
//
// Entradas: botão da porta A, botão da porta B e chave do bypass. Saídas: buzzer de cada porta.
//
// A portaria é quem decide o intertravamento: as portas pedem para abrir (facial, botão) e ela
// responde; os botões e a página dela mandam a porta abrir. Como tudo passa por um lugar só, dois
// pedidos quase simultâneos nunca liberam as duas portas: assim que libera uma, a portaria marca
// essa porta como "em liberação" e segura a outra até a porta mostrar que já resolveu aquele "abrir",
// ou que não o aceita mais (tratarEstadoPorta).
//
// O buzzer de cada porta toca enquanto ela avisa que está aberta há mais que o tempo de alarme (ou aberta
// sem liberação: o alarme de porta forçada da página dela). Se ela sumir em alarme, segue tocando; se sumir aberta, dá um toque
// curto a cada 2 s. Nos dois casos, até ela voltar a comunicar.

#include "porteiro.h"
#include <algorithm>
#include "config.h"
#include "configuracao.h"
#include "contas.h"
#include "logica.h"
#include "protocolo.h"
#include "registro.h"
#include "sistema.h"

namespace portaria {
namespace {

Entrada botaoA(PINO_BOTAO_A, LOW, DEBOUNCE_MS);
Entrada botaoB(PINO_BOTAO_B, LOW, DEBOUNCE_MS);
Entrada chave(PINO_CHAVE_BYPASS, LOW, DEBOUNCE_CHAVE_MS);
Saida buzzerA(PINO_BUZZER_A, BUZZER_ATIVO_EM);
Saida buzzerB(PINO_BUZZER_B, BUZZER_ATIVO_EM);
// Um bypass só: mexer na chave e o botão da página ligam e desligam o mesmo bypass, e vale o último
// comando. Não fica salvo: ao ligar, a portaria segue a posição da chave.
bool bypassLigado = false;
bool ultimoPelaChave = true;  // quem mexeu por último, para a página

PortaNaPortaria portas[2];

// Comando LIBERAR esperando a porta confirmar (repetido até a resposta chegar)
struct Comando {
  bool ativo = false;
  uint32_t id = 0;
  Origem origem = Origem::DESCONHECIDA;
  bool bypass = false;
  uint32_t ref = 0;  // vai em todas as repetições: a porta mede o atraso por ele (porta.cpp)
  unsigned long inicio = 0, ultimoEnvio = 0;
};
Comando comandos[2];

RespostaGuardada respostasPedido[2];  // último PEDIDO de cada porta

bool conflitoAvisado = false;
AgendaEstado agenda;

uint8_t idx(Papel porta) { return porta == Papel::PORTA_A ? 0 : 1; }
Saida& buzzer(uint8_t i) { return i == 0 ? buzzerA : buzzerB; }

enum TipoReserva : uint8_t { DO_PEDIDO, DO_COMANDO };

void marcarEmLiberacao(Papel porta, TipoReserva tipo, uint32_t id, unsigned long agora) {
  Reserva& r = portas[idx(porta)].reservas[tipo];
  r.ativa = true;
  r.incerta = false;
  r.id = id;
  r.ref = ultimoSeqDe(porta);
  r.em = agora;
}

bool emLiberacao(const PortaNaPortaria& p) { return p.reservas[DO_PEDIDO].ativa || p.reservas[DO_COMANDO].ativa; }

void novoResultado(PortaNaPortaria& p, bool liberou, Motivo motivo, Origem origem, unsigned long agora) {
  p.resultado = ResultadoComando();
  p.resultado.existe = true;
  p.resultado.liberou = liberou;
  p.resultado.motivo = motivo;
  p.resultado.origem = origem;
  p.resultado.quando = agora;
  if (!liberou) {
    registrar("%s: abertura negada (%s): %s", nomeExibicao(p.papel), textoOrigem(origem), textoMotivo(motivo));
  }
}

void enviarLiberar(uint8_t i, unsigned long agora) {
  Comando& c = comandos[i];
  String dados = "id=" + String(c.id) + ";byp=" + (c.bypass ? "1" : "0") + ";ori=" + codigoOrigem(c.origem) +
                 ";ref=" + String(c.ref);
  enviarPara(portas[i].papel, MSG_LIBERAR, dados);
  c.ultimoEnvio = agora;
}

void tratarEstadoPorta(uint8_t i, const char* dados, unsigned long agora) {
  PortaNaPortaria& p = portas[i];
  bool liberada = campoLogico(dados, "lib");
  bool aberta = campoLogico(dados, "abe");
  // A porta só encerra o alarme ao fechar: aberta, sem alarme e sem liberação logo depois dele é ela que
  // reiniciou (e o alarme dela recomeça). O buzzer segue até ela fechar. Liberada, a passagem é normal
  // (o estado "fechada" pode ter se perdido no meio).
  bool alarme = campoLogico(dados, "alm") || (p.alarme && aberta && !liberada);
  bool comBypass = campoLogico(dados, "lbp");
  Origem origem = campoOrigem(dados);
  char modo[4];
  campoTexto(dados, "modo", modo, sizeof(modo));

  if (p.noticia.recebida) {
    if (liberada && !p.liberada) {
      registrar("%s liberada (%s%s)", nomeExibicao(p.papel), textoOrigem(origem), comBypass ? ", bypass" : "");
      // O comando tinha ficado sem resposta, mas a porta abriu: só a confirmação se perdeu.
      if (p.resultado.existe && p.resultado.motivo == Motivo::SEM_RESPOSTA && agora - p.resultado.quando < 3000) {
        p.resultado.liberou = true;
        p.resultado.motivo = Motivo::LIBERADO;
      }
    }
    if (alarme && !p.alarme) registrar("ALARME: %s aberta há muito tempo (buzzer ligado)", nomeExibicao(p.papel));
    if (!alarme && p.alarme) registrar("%s fechada: alarme encerrado", nomeExibicao(p.papel));
  }

  // Pedido liberado aqui: a porta ainda pode recusar (viu a outra porta antes da portaria) ou ter
  // desistido de esperar a resposta. O estado que o resolve traz como foi (res; sem ele, versão velha).
  long res = campoNumero(dados, "res", -1);
  if (p.resultado.pedido && campoSemSinal(dados, "cmd") == p.resultado.pedido) {
    p.resultado.pedido = 0;
    if (res >= 0 && !motivoLibera(motivoDoNumero(res))) {
      p.resultado.liberou = false;
      p.resultado.motivo = motivoDoNumero(res);
      p.resultado.quando = agora;
      registrar("%s não abriu o pedido liberado: %s", nomeExibicao(p.papel), textoMotivo(p.resultado.motivo));
    }
  }

  p.noticia.chegou(agora);
  p.liberada = liberada;
  p.aberta = aberta;
  p.alarme = alarme;
  p.comBypass = comBypass;
  p.restanteMs = campoNumero(dados, "rest", 0);
  p.abertaHaS = campoNumero(dados, "ha", 0);
  p.modo = modo[0] ? modo[0] : 'I';
  p.origem = origem;
  // Cada reserva acaba quando este estado já é o de depois do "abrir" dela: a porta resolveu aquele pedido
  // ou comando (cmd) ou não o aceita mais (vel, porta.cpp). Daí em diante vale o que ele mostra
  // (liberada, aberta). Um seq abaixo do da reserva quer dizer que a porta reiniciou (sessão nova),
  // e um comando da sessão antiga não vale nela. Um estado que não prova isso (preso na rede, de
  // antes do "abrir") não apaga um "abrir" incerto: a reserva volta.
  // Só a prova da própria reserva vale: o "cmd" de um pedido não prova nada do comando (a 8.0.3 não recusa um
  // comando decidido antes da resolução, e uma cópia atrasada do pedido pode ser liberada depois de ela
  // desistir dele), nem o de um comando prova algo do pedido (ele segue esperando a resposta).
  const uint32_t cmd = campoSemSinal(dados, "cmd"), vel = campoSemSinal(dados, "vel");
  for (Reserva& r : p.reservas) {
    if (cmd == r.id || vel >= r.ref || ultimoSeqDe(p.papel) < r.ref) {
      r.ativa = r.incerta = false;
    } else if (r.incerta) {
      r.ativa = true;
      r.incerta = false;
    }
  }
}

// O intertravamento visto pela portaria. 'conferirPorta': exigir notícia recente da própria porta
// (comando da portaria); num pedido não precisa, a porta acabou de mostrar que está comunicando.
Motivo avaliar(Papel porta, bool conferirPorta, unsigned long agora) {
  if (conferirPorta && !visaoDaPorta(porta, agora).comunicando) return Motivo::PORTA_SEM_COMUNICACAO;
  Papel outra = outraPorta(porta);
  // Logo depois de ligar, a portaria ainda não sabe se a outra porta está liberada: só decide
  // depois de ouvir dela, ou de passar o tempo de dar uma placa como sem comunicação.
  // Nos primeiros PRAZO_LIBERACAO_MS, nada: um "abrir" mandado antes de a portaria reiniciar ainda vale numa
  // porta que não trocou para a sessão nova, e esta portaria não guardou a reserva dele.
  if (iniciando() && (agora < PRAZO_LIBERACAO_MS || !visaoDaPorta(outra, agora).comunicando)) return Motivo::INICIANDO;
  return decidirAbertura(visaoDaPorta(outra, agora), emLiberacao(portas[idx(outra)]), bypassAtivo(),
                         cfgOperacao.liberarSemComunicacao);
}

void tratarPedido(Papel porta, const char* dados, unsigned long agora) {
  uint8_t i = idx(porta);
  uint32_t id = campoId(dados);
  if (id == 0 || respostasPedido[i].repetida(porta, id)) return;
  Motivo motivo = avaliar(porta, false, agora);
  bool ok = motivoLibera(motivo);
  if (ok) marcarEmLiberacao(porta, DO_PEDIDO, id, agora);
  respostasPedido[i].responder(porta, id, motivo);
  novoResultado(portas[i], ok, motivo, campoOrigem(dados), agora);
  if (ok) portas[i].resultado.pedido = id;
}

void tratarResposta(uint8_t i, const char* dados, unsigned long agora) {
  Comando& c = comandos[i];
  if (!c.ativo || campoId(dados) != c.id) return;  // resposta atrasada de um comando já resolvido
  c.ativo = false;
  PortaNaPortaria& p = portas[i];
  // Só mexe no resultado mostrado se ele ainda for o deste comando (um pedido da própria porta
  // pode ter chegado no meio e ficado no lugar).
  bool resultadoDoComando = p.resultado.aguardando;
  p.resultado.aguardando = false;
  if (!campoLogico(dados, "ok")) {
    Motivo motivo = campoMotivo(dados);
    // A reserva fica até o estado da porta (logo atrás): ela pode recusar este por já ter aceitado um
    // anterior ("atrasado") que a portaria ainda não viu.
    if (resultadoDoComando) {
      p.resultado.liberou = false;
      p.resultado.motivo = motivo;
      p.resultado.quando = agora;
    }
    registrar("%s recusou abrir: %s", nomeExibicao(p.papel), textoMotivo(motivo));
  }
}

}  // namespace

const PortaNaPortaria& portaNaPortaria(Papel porta) { return portas[idx(porta)]; }

VisaoPorta visaoDaPorta(Papel porta, unsigned long agora) {
  const PortaNaPortaria& p = portas[idx(porta)];
  VisaoPorta v;
  v.comunicando = p.noticia.recente(agora);
  v.liberada = p.liberada;
  v.aberta = p.aberta;
  // Liberada, ela fica solta até o fim do tempo dela, que pode passar dos 30 s (até 60 s). Sem notícia
  // nenhuma desde que esta placa ligou, ou com um "abrir" sem resposta nem estado novo (ela pode ter aberto
  // antes de sumir, e o tempo de abertura dela pode ter mudado sem a portaria saber), vale o maior tempo.
  const unsigned long segurarMaximo = SEM_COMUNICACAO_MS + std::max(SEGURAR_OCUPADA_MS, TEMPO_ABERTURA_MAX_S * 1000UL);
  const unsigned long segurar =
      !p.noticia.recebida
          ? segurarMaximo
          : SEM_COMUNICACAO_MS + std::max(SEGURAR_OCUPADA_MS, p.liberada ? static_cast<unsigned long>(p.restanteMs) : 0UL);
  bool incerta = false;
  for (const Reserva& r : p.reservas) incerta = incerta || segueOcupada(true, r.incerta, r.em, agora, segurarMaximo);
  v.ocupadaHaPouco =
      !v.comunicando && (segueOcupada(p.noticia.recebida, p.aberta || p.liberada, p.noticia.em, agora, segurar) || incerta);
  return v;
}

bool bypassAtivo() { return bypassLigado; }
bool bypassPelaChave() { return ultimoPelaChave; }

void definirBypassDaPagina(bool ligado, const char* quem) {
  if (ligado == bypassLigado) return;
  bypassLigado = ligado;
  ultimoPelaChave = false;
  agenda.mudou();
  registrar("Bypass %s pela página (%s)", ligado ? "LIGADO" : "desligado", quem);
}

Motivo avaliarAbertura(Papel porta, unsigned long agora) { return avaliar(porta, true, agora); }

Motivo abrirPelaPortaria(Papel porta, Origem origem, unsigned long agora) {
  uint8_t i = idx(porta);
  // Um "abrir" para esta porta ainda sem resposta: não manda outro (liberada, ela só renovaria; travada,
  // recusaria o segundo como atrasado e o guarda veria uma recusa à toa). A reserva fica de qualquer jeito.
  if (comandos[i].ativo) return Motivo::LIBERADO;
  Motivo motivo = avaliarAbertura(porta, agora);
  bool ok = motivoLibera(motivo);
  novoResultado(portas[i], ok, motivo, origem, agora);
  if (!ok) return motivo;

  portas[i].resultado.aguardando = true;
  Comando& c = comandos[i];
  c.ativo = true;
  c.id = novoId();
  c.origem = origem;
  c.bypass = motivo == Motivo::LIBERADO_BYPASS;
  marcarEmLiberacao(porta, DO_COMANDO, c.id, agora);
  c.ref = portas[i].reservas[DO_COMANDO].ref;
  c.inicio = agora;
  enviarLiberar(i, agora);
  return motivo;
}

void iniciar() {
  buzzerA.iniciar();  // buzzers desligados antes de qualquer outra coisa
  buzzerB.iniciar();
  botaoA.iniciar();
  botaoB.iniciar();
  chave.iniciar();
  bypassLigado = chave.ativa();
  if (bypassLigado) registrar("Chave do bypass LIGADA: bypass ligado");
  portas[0].papel = Papel::PORTA_A;
  portas[1].papel = Papel::PORTA_B;
}

void atualizar(unsigned long agora) {
  if (botaoA.atualizar(agora) && botaoA.ativa()) abrirPelaPortaria(Papel::PORTA_A, Origem::BOTAO_PORTARIA, agora);
  if (botaoB.atualizar(agora) && botaoB.ativa()) abrirPelaPortaria(Papel::PORTA_B, Origem::BOTAO_PORTARIA, agora);
  avisarSePresa(botaoA, "botão A da portaria", agora);
  avisarSePresa(botaoB, "botão B da portaria", agora);
  if (chave.atualizar(agora)) {
    bypassLigado = chave.ativa();
    ultimoPelaChave = true;
    agenda.mudou();
    registrar("Bypass %s pela chave", bypassLigado ? "LIGADO" : "desligado");
  }

  for (uint8_t i = 0; i < 2; i++) {
    PortaNaPortaria& p = portas[i];
    Comando& c = comandos[i];
    p.noticia.atualizar(agora);
    if (c.ativo) {
      if (agora - c.inicio >= PRAZO_COMANDO_MS) {
        // A reserva continua até a porta mostrar que não aceita mais este comando: ela pode ter
        // aberto e só a resposta ter se perdido.
        c.ativo = false;
        if (p.resultado.aguardando) {
          p.resultado.aguardando = false;
          p.resultado.liberou = false;
          p.resultado.motivo = Motivo::SEM_RESPOSTA;
          p.resultado.quando = agora;
        }
        registrar("%s não confirmou o comando de abrir", nomeExibicao(p.papel));
      } else if (agora - c.ultimoEnvio >= REENVIO_COMANDO_MS) {
        enviarLiberar(i, agora);
      }
    }
    // Porta sem estado novo: passado o prazo em que ela ainda aceitaria o "abrir" (o pedido dela pode
    // ter chegado sem os estados), quem decide é a regra "sem comunicação".
    for (Reserva& r : p.reservas) {
      if (r.ativa && !visaoDaPorta(p.papel, agora).comunicando && agora - r.em >= PRAZO_LIBERACAO_MS) {
        r.ativa = false;
        r.incerta = true;
      }
    }

    // Porta que some aberta ou tocando (placa sem energia, rádio cortado): o silêncio não quer dizer que
    // fechou. Em alarme segue tocando; aberta dá um toque curto a cada 2 s. Até ela voltar a comunicar.
    bool comunicando = visaoDaPorta(p.papel, agora).comunicando;
    bool sumiu = !comunicando && p.noticia.recebida && (p.aberta || p.alarme);
    if (sumiu && !p.sumiu)
      registrar("%s sem comunicação %s: o buzzer avisa até ela voltar", nomeExibicao(p.papel),
                p.alarme ? "durante o alarme" : "com a porta aberta");
    p.sumiu = sumiu;
    p.buzzer = (comunicando && p.alarme) || sumiu;
    bool tocar = p.alarme ? p.buzzer && (!BUZZER_INTERMITENTE || (agora / 500) % 2 == 0) : sumiu && agora % 2000 < 150;
    buzzer(i).ligar(tocar);
  }

  // Diagnóstico: as duas portas abertas ao mesmo tempo sem bypass (regra "liberar sem
  // comunicação" em uso, porta forçada...).
  VisaoPorta a = visaoDaPorta(Papel::PORTA_A, agora), b = visaoDaPorta(Papel::PORTA_B, agora);
  bool conflito = a.comunicando && b.comunicando && (a.liberada || a.aberta) && (b.liberada || b.aberta) &&
                  !bypassAtivo() && !portas[0].comBypass && !portas[1].comBypass;
  if (conflito && !conflitoAvisado) registrar("ATENÇÃO: as duas portas abertas ao mesmo tempo sem bypass");
  conflitoAvisado = conflito;

  bool direto;
  if (agenda.hora(agora, direto)) {
    char dados[48];
    // sc: a regra "sem comunicação", que as portas copiam (porta.cpp).
    int n = snprintf(dados, sizeof(dados), "byp=%d;sc=%d", bypassAtivo(), cfgOperacao.liberarSemComunicacao);
    // As portas pedem a lista de contas quando a versão muda. Com o admin na senha de fábrica
    // (botão BOOT, padrão de fábrica) ou com a lista bloqueada (versão 0: registro estragado na
    // flash), a lista não é oferecida: as portas ficam com a cópia de antes.
    if (!senhaAdminDeFabrica() && versaoContas() != 0) {
      snprintf(dados + n, sizeof(dados) - n, ";ctv=%08x", static_cast<unsigned>(versaoContas()));
    }
    enviarEstado(dados, direto);
  }
}

void tratarMensagem(Papel origem, char tipo, const char* dados, unsigned long agora) {
  if (origem == Papel::PORTEIRO) return;
  uint8_t i = idx(origem);
  switch (tipo) {
    case MSG_ESTADO: tratarEstadoPorta(i, dados, agora); break;
    case MSG_PEDIDO: tratarPedido(origem, dados, agora); break;
    case MSG_RESPOSTA: tratarResposta(i, dados, agora); break;
    case MSG_PEDIR_CONTAS:
      if (!senhaAdminDeFabrica() && versaoContas() != 0) enviarPara(origem, MSG_CONTAS, contasParaMensagem());
      break;
    default: break;
  }
}

void colocarEmEstadoSeguro() {
  buzzerA.ligar(false);
  buzzerB.ligar(false);
}

const Entrada& botaoPortaA() { return botaoA; }
const Entrada& botaoPortaB() { return botaoB; }
const Entrada& chaveBypass() { return chave; }
const Saida& buzzerDaPorta(Papel porta) { return porta == Papel::PORTA_A ? buzzerA : buzzerB; }

bool saidaAcionada() { return buzzerA.ligada() || buzzerB.ligada(); }

// Alguma porta liberada, aberta, em alarme ou esperando confirmar uma liberação.
bool condicaoCritica(unsigned long agora) {
  for (const PortaNaPortaria& p : portas) {
    if (!p.noticia.recente(agora)) continue;
    if (p.liberada || p.aberta || p.alarme || emLiberacao(p)) return true;
  }
  return false;
}

}  // namespace portaria
