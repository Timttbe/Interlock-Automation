// Lógica de uma porta (PORTA_A ou PORTA_B).
//
// Entradas: sensor da porta, leitor facial e botão. Saídas (relés): eletroímã e sinaleira
// puxe/empurre (acesa enquanto a porta está liberada).
//
// Facial, botão e o botão da página pedem a abertura à portaria, que decide pelo intertravamento
// e responde. Com a portaria sem comunicação, a porta decide sozinha com o que sabe da outra porta,
// que avisa o próprio estado direto para esta. Com a portaria no ar, a porta nunca decide sozinha:
// se a resposta não chega em PRAZO_PEDIDO_MS, ou se a portaria acabou de ligar e ainda não ouviu a
// outra porta (INICIANDO), a abertura é negada e a pessoa tenta de novo. Duas portas decidindo
// sozinhas ao mesmo tempo poderiam liberar juntas; com um árbitro só, isso não acontece.
// A portaria também pode mandar abrir (botões e página dela).
//
// Depois de liberada, a porta trava de novo quando o tempo de abertura acaba ou, antes disso,
// quando ela abre e fecha (TRAVAR_AO_FECHAR). Um temporizador desliga os relés no fim do tempo mesmo
// se o laço estiver parado. O "abrir" da portaria só vale se ela decidiu com um estado recente desta
// porta (ref, PRAZO_LIBERACAO_MS): um comando atrasado na rede é recusado. Aberta por mais que o
// tempo de alarme, avisa a portaria, que liga o buzzer até a porta fechar.

#include "porta.h"
#include <esp_timer.h>
#include <algorithm>
#include "config.h"
#include "configuracao.h"
#include "contas.h"
#include "logica.h"
#include "protocolo.h"
#include "registro.h"
#include "sistema.h"

namespace porta {
namespace {

Papel outra() { return outraPorta(meuPapel()); }
bool souA() { return meuPapel() == Papel::PORTA_A; }

Entrada sensor(PINO_SENSOR, SENSOR_ABERTO_EM, DEBOUNCE_SENSOR_MS);
Entrada facial(PINO_FACIAL, LOW, DEBOUNCE_MS);
Entrada botao(PINO_BOTAO, LOW, DEBOUNCE_MS);
Saida ima(PINO_IMA, RELE_ATIVO_EM);  // relé ligado = eletroímã sem energia = porta destravada
Saida sinaleira(PINO_SINALEIRA, RELE_ATIVO_EM);

EstadoPorta est;
bool abriuNaLiberacao = false;  // o sensor abriu durante a liberação: trava quando fechar
bool abriuSemLiberacao = false;  // aberta sem liberação, ou já aberta ao ligar: alarme em ALARME_FORCADA_MS
bool toleraAbertura = false;  // travou no fim normal da passagem: abrir logo depois não é forçada
unsigned long travouEm = 0;

// Pedido esperando a resposta da portaria
struct {
  bool ativo = false;
  uint32_t id = 0;
  Origem origem = Origem::DESCONHECIDA;
  unsigned long inicio = 0, ultimoEnvio = 0;
} pedido;
uint32_t resolvido = 0;  // último pedido ou comando que esta porta resolveu (aceitou ou recusou)
Motivo motivoResolvido = Motivo::LIBERADO;  // como ele foi resolvido (vai no estado: a portaria mostra)
// Seq da última mensagem desta porta antes de resolver 'resolvido'. Um "abrir" da portaria baseado em
// mensagens até este seq foi decidido sem saber dessa resolução (a porta pode ter liberado, aberto e
// travado de novo, e a portaria já ter soltado a outra porta): é recusado como atrasado.
uint32_t refMinima = 0;
bool primeiraVolta = true;

// Último estado recebido da outra porta e da portaria
struct {
  Noticia noticia;
  bool liberada = false, aberta = false;
  unsigned long restanteMs = 0;  // da liberação dela, no último estado
} infoOutra;

struct {
  Noticia noticia;
  bool bypass = false;
} infoPortaria;

// Trava de reserva: no fim do tempo de abertura desliga os relés mesmo com o laço parado (servidor
// web esperando um cliente lento, gravação na flash). Roda na tarefa do esp_timer e só desliga; quando
// o laço voltar, ele vê o tempo acabado e trava de vez.
esp_timer_handle_t temporizador = nullptr;
volatile unsigned long fimDaLiberacao = 0;

// Ele roda em outra tarefa (outro núcleo): o corte dele e o liga de uma renovação passam pela mesma
// seção crítica, senão um disparo atrasado cortaria a renovação (ou um liga atrasado viria depois do corte).
portMUX_TYPE travaRele = portMUX_INITIALIZER_UNLOCKED;

void cortarNoFim(void*) {
  portENTER_CRITICAL(&travaRele);
  if (static_cast<long>(millis() - fimDaLiberacao) >= 0) {  // senão a liberação foi renovada depois de armar
    ima.cortar();
    sinaleira.cortar();
  }
  portEXIT_CRITICAL(&travaRele);
}

RespostaGuardada respostaLiberar;  // último LIBERAR da portaria
AgendaEstado agenda;
char modoAnterior = 0;

VisaoPorta visaoOutra(unsigned long agora) {
  VisaoPorta v;
  v.comunicando = infoOutra.noticia.recente(agora);
  v.liberada = infoOutra.liberada;
  v.aberta = infoOutra.aberta;
  // Liberada, ela fica solta até o fim do tempo dela, que pode passar dos 30 s (até 60 s). Sem notícia
  // nenhuma desde que esta placa ligou, ela pode ter sido liberada pouco antes, com o maior tempo.
  const unsigned long restante = !infoOutra.noticia.recebida ? TEMPO_ABERTURA_MAX_S * 1000UL
                                 : infoOutra.liberada        ? infoOutra.restanteMs
                                                             : 0UL;
  const unsigned long segurar = SEM_COMUNICACAO_MS + std::max(SEGURAR_OCUPADA_MS, restante);
  v.ocupadaHaPouco = !v.comunicando && segueOcupada(infoOutra.noticia.recebida, infoOutra.aberta || infoOutra.liberada,
                                                    infoOutra.noticia.em, agora, segurar);
  return v;
}

bool portariaComunicando(unsigned long agora) { return infoPortaria.noticia.recente(agora); }
bool bypassConhecido(unsigned long agora) { return portariaComunicando(agora) && infoPortaria.bypass; }

char calcularModo(unsigned long agora) {
  if (portariaComunicando(agora)) return 'C';
  if (visaoOutra(agora).comunicando) return 'P';
  return 'I';
}

const char* textoModo(char modo) {
  switch (modo) {
    case 'C': return "com a portaria";
    case 'P': return "sem a portaria, decidindo com a outra porta";
    default: return "isolada (sem a portaria e sem a outra porta)";
  }
}

void liberar(Origem origem, bool comBypass, unsigned long agora) {
  bool renovacao = est.liberada;
  est.liberada = true;
  est.liberadaEm = agora;
  est.duracaoMs = cfgOperacao.tempoAberturaS * 1000UL;
  est.comBypass = comBypass;
  est.origem = origem;
  abriuNaLiberacao = sensor.ativa();  // se já estava aberta, trava assim que fechar
  // abriuSemLiberacao fica: uma liberação depois de forçada não apaga o alarme rápido (só fechar apaga).
  refMinima = meuUltimoSeq();  // um "abrir" decidido antes desta liberação chega atrasado (tratarLiberar)
  portENTER_CRITICAL(&travaRele);
  fimDaLiberacao = agora + est.duracaoMs;  // antes de ligar: um disparo antigo não corta esta liberação
  ima.ligar(true);
  sinaleira.ligar(true);
  portEXIT_CRITICAL(&travaRele);
  if (temporizador) {
    esp_timer_stop(temporizador);
    esp_timer_start_once(temporizador, est.duracaoMs * 1000ULL);
  }
  agenda.mudou();
  registrar("%s (%s%s)", renovacao ? "Liberação renovada" : "Porta liberada", textoOrigem(origem),
            comBypass ? ", bypass" : "");
}

void travar(const char* motivo, bool fimDaPassagem = false) {
  if (!est.liberada) return;
  est.liberada = false;
  est.comBypass = false;  // senão o "lbp" do estado seguiria ligado depois de travar
  toleraAbertura = fimDaPassagem;  // travar por conflito ou bypass desligado não tolera quem empurra
  travouEm = millis();
  ima.ligar(false);
  sinaleira.ligar(false);
  agenda.mudou();
  registrar("Porta travada: %s", motivo);
}

void anotarResultado(bool liberou, Motivo motivo, Origem origem, bool pelaPortaria, unsigned long agora) {
  est.resultado.existe = true;
  est.resultado.liberou = liberou;
  est.resultado.motivo = motivo;
  est.resultado.origem = origem;
  est.resultado.pelaPortaria = pelaPortaria;
  est.resultado.quando = agora;
  if (!liberou) {
    registrar("Abertura negada (%s)%s: %s", textoOrigem(origem), pelaPortaria ? "" : " sem a portaria",
              textoMotivo(motivo));
  }
}

// Conflito que esta porta enxerga e a portaria talvez ainda não (a outra porta acabou de abrir).
Motivo vetoLocal(bool comBypass, unsigned long agora) {
  if (comBypass) return Motivo::LIBERADO_BYPASS;
  VisaoPorta o = visaoOutra(agora);
  // A portaria pode não saber (reiniciou e perdeu o estado da outra): vale a memória desta porta também.
  // Sem notícia nenhuma da outra desde que ligou, esta porta não tem memória: vale a da portaria.
  if (o.ocupadaHaPouco && infoOutra.noticia.recebida) return Motivo::OUTRA_SUMIU_OCUPADA;
  if (o.comunicando && o.liberada) return Motivo::OUTRA_LIBERADA;
  if (o.comunicando && o.aberta) return Motivo::OUTRA_ABERTA;
  return Motivo::LIBERADO;
}

// Portaria sem comunicação (então também sem notícia do bypass): decide com o que sabe da outra porta.
Motivo decidirSemPortaria(Origem origem, unsigned long agora) {
  // Em modo seguro esta placa não fala com ninguém: com "liberar" seria uma porta solta com as outras duas
  // no ar. Bloqueia; quem está entre as portas sai pela outra (que a vê sem comunicação) ou pela botoeira.
  bool liberarSem = cfgOperacao.liberarSemComunicacao && !modoSeguro();
  Motivo m = iniciando() ? Motivo::INICIANDO : decidirAbertura(visaoOutra(agora), false, false, liberarSem);
  bool ok = motivoLibera(m);
  if (ok) liberar(origem, false, agora);
  anotarResultado(ok, m, origem, false, agora);
  return m;
}

void enviarPedido(unsigned long agora) {
  String dados = "id=" + String(pedido.id) + ";ori=" + codigoOrigem(pedido.origem);
  enviarPara(Papel::PORTEIRO, MSG_PEDIDO, dados);
  pedido.ultimoEnvio = agora;
}

void avisarEstado(unsigned long agora, bool direto) {
  char dados[128];
  unsigned long abertaHaS = sensor.ativa() ? (agora - sensor.mudouEm()) / 1000 : 0;
  // Com estes dois a portaria sabe quando pode soltar a outra porta (porteiro.cpp, tratarEstadoPorta):
  // cmd = o último pedido ou comando que esta porta já resolveu, e este estado já mostra o resultado;
  // vel = esta porta não aceita mais comando baseado em mensagens dela até esse seq (tratarLiberar).
  // res = como 'cmd' foi resolvido (Motivo): a portaria mostra a recusa de um pedido que ela tinha liberado.
  // tab = tempo de abertura (s): quanto uma liberação desta porta pode durar se ela sumir (porteiro.cpp).
  snprintf(dados, sizeof(dados),
           "lib=%d;abe=%d;alm=%d;rest=%lu;ha=%lu;lbp=%d;ori=%c;modo=%c;cmd=%lu;vel=%lu;res=%d;tab=%u",
           est.liberada, sensor.ativa(), est.alarme, restanteLiberacaoMs(agora), abertaHaS, est.comBypass,
           codigoOrigem(est.origem), est.modo, static_cast<unsigned long>(resolvido),
           static_cast<unsigned long>(seqVencido(PRAZO_LIBERACAO_MS, agora)), static_cast<int>(motivoResolvido),
           static_cast<unsigned>(cfgOperacao.tempoAberturaS));
  enviarEstado(dados, direto);
}

// Chamada antes de mandar qualquer mensagem sobre o resultado (a resposta de um LIBERAR, o estado).
void resolver(uint32_t id, Motivo motivo) {
  resolvido = id;
  motivoResolvido = motivo;
  refMinima = meuUltimoSeq();
  agenda.mudou();  // a portaria espera este estado para soltar a outra porta
}

// Um "abrir" com bypass só vale como bypass se esta porta também sabe que o bypass está ligado. Se ele
// desligou no caminho (ou a portaria sumiu), vale como abertura normal e passa pelo intertravamento.
bool bypassValido(const char* dados, unsigned long agora) { return campoLogico(dados, "byp") && bypassConhecido(agora); }

void tratarResposta(const char* dados, unsigned long agora) {
  // Resposta de um pedido já resolvido, ou que chegou depois do prazo (antes de atualizar() encerrar
  // o pedido): a portaria pode já ter soltado a outra porta.
  if (!pedido.ativo || campoId(dados) != pedido.id || agora - pedido.inicio >= PRAZO_PEDIDO_MS) return;
  pedido.ativo = false;
  bool ok = campoLogico(dados, "ok");
  Motivo motivo = campoMotivo(dados);
  bool comBypass = bypassValido(dados, agora);
  if (ok) {
    Motivo veto = vetoLocal(comBypass, agora);
    if (!motivoLibera(veto) || motivo == Motivo::LIBERADO_BYPASS) motivo = veto;
    ok = motivoLibera(veto);
  }
  if (ok) liberar(pedido.origem, comBypass, agora);
  anotarResultado(ok, motivo, pedido.origem, true, agora);
  resolver(pedido.id, motivo);
}

// A portaria mandou abrir (botão ou página da portaria).
void tratarLiberar(const char* dados, unsigned long agora) {
  uint32_t id = campoId(dados);
  if (id == 0 || respostaLiberar.repetida(Papel::PORTEIRO, id)) return;
  bool comBypass = bypassValido(dados, agora);
  Origem origem = campoOrigem(dados);
  // ref: a mensagem desta porta mais nova que a portaria tinha ao decidir. Se ela saiu daqui há mais
  // de PRAZO_LIBERACAO_MS, ou antes da última resolução desta porta (refMinima), o comando chegou
  // tarde: a portaria pode já ter soltado a outra porta. Ainda liberada, é a mesma passagem: o "abrir" só
  // renova (o porteiro apertou junto com o pedido da própria porta), como na 8.0.3.
  uint32_t ref = campoSemSinal(dados, "ref");
  bool aTempo = seqRecente(ref, PRAZO_LIBERACAO_MS, agora) && (ref > refMinima || est.liberada);
  Motivo motivo = aTempo ? vetoLocal(comBypass, agora) : Motivo::COMANDO_ATRASADO;
  bool ok = motivoLibera(motivo);
  if (ok) liberar(origem, comBypass, agora);
  resolver(id, motivo);  // antes da resposta: ela já sai com o seq de depois da resolução
  respostaLiberar.responder(Papel::PORTEIRO, id, motivo);
  anotarResultado(ok, motivo, origem, true, agora);
}

// A regra "sem comunicação" é a da portaria e vem no estado dela. Fica gravada para valer também
// quando a portaria sumir; se a gravação falhar, vale até reiniciar, e a portaria manda de novo.
void adotarRegra(const char* dados, unsigned long agora) {
  long sc = campoNumero(dados, "sc", -1);
  // A flash falhou: tenta de novo com um estado da portaria, no máximo uma vez por minuto (cada falha
  // pode segurar o laço).
  static bool faltaGravar = false;
  static unsigned long tentouEm = 0;
  if (sc < 0) return;
  bool mudou = (sc == 1) != cfgOperacao.liberarSemComunicacao;
  if (!mudou && (!faltaGravar || agora - tentouEm < 60000UL)) return;
  cfgOperacao.liberarSemComunicacao = sc == 1;
  tentouEm = agora;
  bool gravou = salvarOperacao();
  faltaGravar = !gravou;
  if (!mudou && gravou) registrar("Regra sem comunicação gravada na flash");
  if (!mudou) return;
  registrar("Regra sem comunicação recebida da portaria: %s%s", sc == 1 ? "liberar" : "bloquear",
            gravou ? "" : " (ERRO: não consegui gravar na flash)");
}

}  // namespace

void pedirAbertura(Origem origem, unsigned long agora) {
  if (pedido.ativo) return;  // já tem um pedido esperando a portaria
  if (portariaComunicando(agora)) {
    pedido.ativo = true;
    pedido.id = novoId();
    pedido.origem = origem;
    pedido.inicio = agora;
    enviarPedido(agora);
  } else {
    decidirSemPortaria(origem, agora);
  }
}

void iniciar() {
  ima.iniciar();  // relés desligados antes de qualquer outra coisa: porta travada
  sinaleira.iniciar();
  esp_timer_create_args_t args = {};
  args.callback = cortarNoFim;
  args.name = "fimLiberacao";
  if (esp_timer_create(&args, &temporizador) != ESP_OK) temporizador = nullptr;  // segue sem a reserva (avisa no laço)
  sensor.iniciar();
  abriuSemLiberacao = sensor.ativa();  // aberta ao ligar: ninguém a liberou nesta vida da placa
  facial.iniciar();
  botao.iniciar();
}

void atualizar(unsigned long agora) {
  if (primeiraVolta) {  // o registro ainda não estava aberto em iniciar()
    primeiraVolta = false;
    if (!temporizador) registrar("ERRO: sem o temporizador de reserva do relé: a porta trava só pelo laço");
    if (sensor.ativa()) registrar("Porta aberta ao ligar a placa (ou fio do sensor cortado)");
  }
  infoOutra.noticia.atualizar(agora);
  infoPortaria.noticia.atualizar(agora);
  if (facial.atualizar(agora) && facial.ativa()) pedirAbertura(Origem::FACIAL, agora);
  if (botao.atualizar(agora) && botao.ativa()) pedirAbertura(Origem::BOTAO, agora);
  avisarSePresa(facial, "facial", agora);
  avisarSePresa(botao, "botão", agora);

  if (sensor.atualizar(agora)) {
    agenda.mudou();
    if (sensor.ativa()) {
      if (est.liberada) {
        abriuNaLiberacao = true;
      } else {
        // Logo depois de travar ainda é a mesma passagem: o eletroímã leva um instante para segurar.
        abriuSemLiberacao = !toleraAbertura || agora - travouEm >= TOLERANCIA_FIM_LIBERACAO_MS;
        registrar(abriuSemLiberacao ? "Porta abriu sem estar liberada (forçada, botoeira ou eletroímã sem força?)"
                                    : "Porta abriu logo depois de travar (fim da passagem)");
      }
    } else {
      abriuSemLiberacao = false;
      if (est.alarme) registrar("Porta fechada: alarme encerrado");
      est.alarme = false;
      if (TRAVAR_AO_FECHAR && est.liberada && abriuNaLiberacao) travar("a porta abriu e fechou", true);
    }
  }

  if (est.liberada && agora - est.liberadaEm >= est.duracaoMs) travar("tempo de abertura acabou", true);

  unsigned long limiteAlarme = cfgOperacao.tempoAlarmeS * 1000UL;
  bool forcada = abriuSemLiberacao && ALARME_FORCADA_MS < limiteAlarme;
  if (forcada) limiteAlarme = ALARME_FORCADA_MS;
  if (!est.alarme && sensor.ativa() && agora - sensor.mudouEm() >= limiteAlarme) {
    est.alarme = true;
    agenda.mudou();
    if (forcada) registrar("ALARME: porta aberta sem liberação (forçada, botoeira ou eletroímã sem força?)");
    else registrar("ALARME: porta aberta há mais de %u s", cfgOperacao.tempoAlarmeS);
  }

  // Com o bypass ligado as duas podem ficar liberadas. Desligado (ou sem notícia da portaria), o
  // intertravamento volta a valer na hora, também para quem foi liberada com o bypass.
  if (est.liberada && !bypassConhecido(agora) && deveCancelarLiberacao(souA(), sensor.ativa(), visaoOutra(agora))) {
    travar(est.comBypass ? "o bypass desligou e a outra porta está liberada ou aberta"
                         : "a outra porta também foi liberada ao mesmo tempo (conflito resolvido)");
  }

  if (pedido.ativo) {
    if (agora - pedido.inicio >= PRAZO_PEDIDO_MS) {
      pedido.ativo = false;
      // resolver(): daqui em diante a resposta da portaria é ignorada, e o estado diz como terminou.
      if (portariaComunicando(agora)) {
        // A portaria está no ar (avisou o estado há pouco) e só a resposta não veio. Decidir
        // sozinha agora poderia liberar junto com uma porta que ela acabou de liberar e cujo
        // aviso também se perdeu: melhor negar, e a pessoa tenta de novo.
        resolver(pedido.id, Motivo::PORTARIA_SEM_RESPOSTA);
        anotarResultado(false, Motivo::PORTARIA_SEM_RESPOSTA, pedido.origem, true, agora);
      } else {
        registrar("A portaria parou de responder: decidindo sem ela");
        resolver(pedido.id, decidirSemPortaria(pedido.origem, agora));
      }
    } else if (agora - pedido.ultimoEnvio >= REENVIO_COMANDO_MS) {
      enviarPedido(agora);
    }
  }

  est.modo = calcularModo(agora);
  if (est.modo != modoAnterior) {
    if (modoAnterior) registrar("Funcionando %s", textoModo(est.modo));
    modoAnterior = est.modo;
    agenda.mudou();
  }

  bool direto;
  if (agenda.hora(agora, direto)) avisarEstado(agora, direto);
}

void tratarMensagem(Papel origem, char tipo, const char* dados, unsigned long agora) {
  if (tipo == MSG_ESTADO) {
    if (origem == outra()) {
      infoOutra.noticia.chegou(agora);
      infoOutra.liberada = campoLogico(dados, "lib");
      infoOutra.aberta = campoLogico(dados, "abe");
      infoOutra.restanteMs = campoNumero(dados, "rest", 0);
    } else if (origem == Papel::PORTEIRO) {
      infoPortaria.noticia.chegou(agora);
      infoPortaria.bypass = campoLogico(dados, "byp");
      adotarRegra(dados, agora);
      char versao[12];
      uint32_t ctv = campoTexto(dados, "ctv", versao, sizeof(versao)) ? strtoul(versao, nullptr, 16) : 0;
      versaoContasDaPortaria(ctv, agora);
    }
  } else if (origem == Papel::PORTEIRO && tipo == MSG_RESPOSTA) {
    tratarResposta(dados, agora);
  } else if (origem == Papel::PORTEIRO && tipo == MSG_LIBERAR) {
    tratarLiberar(dados, agora);
  } else if (origem == Papel::PORTEIRO && tipo == MSG_CONTAS) {
    contasDaMensagem(dados);
  }
}

void colocarEmEstadoSeguro() {
  travar("a placa vai reiniciar ou gravar firmware");
  ima.ligar(false);
  sinaleira.ligar(false);
}

const EstadoPorta& estadoPorta(unsigned long agora) {
  est.pedidoPendente = pedido.ativo;
  est.portariaComunicando = portariaComunicando(agora);
  est.bypassPortaria = bypassConhecido(agora);  // sem notícia da portaria, o bypass não vale
  est.outra = visaoOutra(agora);
  return est;
}

unsigned long restanteLiberacaoMs(unsigned long agora) {
  if (!est.liberada) return 0;
  unsigned long passou = agora - est.liberadaEm;
  return passou >= est.duracaoMs ? 0 : est.duracaoMs - passou;
}

const Entrada& sensorDaPorta() { return sensor; }
const Entrada& facialDaPorta() { return facial; }
const Entrada& botaoDaPorta() { return botao; }
const Saida& imaDaPorta() { return ima; }
const Saida& sinaleiraDaPorta() { return sinaleira; }

bool saidaAcionada() { return est.liberada; }

// Liberada, aberta ou em alarme: gravar firmware agora travaria a porta no meio da passagem.
bool condicaoCritica() { return est.liberada || sensor.ativa() || est.alarme; }

}  // namespace porta
