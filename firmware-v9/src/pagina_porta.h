#pragma once
// Parte da página só da porta (ver pagina_comum.h).

static const char CORPO_PORTA[] = R"HTML(
<section data-pagina="painel">
<div class="cabeca"><div><h1>Painel</h1><p id="subPainel">Porta</p></div></div>
<div class="blocos" id="blocos"></div>
<div class="grade topo">
<div class="card"><h3 id="nomePorta">Porta</h3>
<div id="estado" class="estado n-mudo">...</div>
<div id="detalhes"></div>
<button class="abrir so-abrir" id="btnAbrir">Abrir</button>
<div class="res" id="resultado"></div>
</div>
<div class="card"><h3>Comunicação</h3><div id="comunicacao"></div></div>
</div>
<h2>Entradas e saídas</h2>
<div class="card" id="entradas"></div>
</section>

<section data-pagina="funcionamento" hidden>
<div class="cabeca"><div><h1>Funcionamento</h1><p>Tempos desta porta.</p></div></div>
<form class="card estreito" id="formOp">
<label style="margin-top:0">Tempo de abertura (segundos)<input name="tempoAbertura" type="number" min="1" max="60" required></label>
<label>Buzzer na portaria com a porta aberta há mais de (segundos)<input name="tempoAlarme" type="number" min="5" max="3600" required></label>
<label>Porta aberta sem liberação (forçada): buzzer em (segundos, 0 = desligado)<input name="alarmeForcada" type="number" min="0" max="3600" required></label>
<div class="dica">Com 0, a porta forçada dá o alarme no tempo de cima, como uma porta esquecida aberta. Com um valor menor, ela avisa antes. Abrir logo depois de travar (fim da passagem) não conta como forçada.</div>
<div class="dica so-sem-tempos">Sua conta não muda os tempos: peça ao admin.</div>
<div class="dica">A regra para quando falta comunicação é definida na página da portaria e vale para as três placas. Com a portaria fora do ar, mas a outra porta comunicando, as duas portas continuam se respeitando sozinhas.</div>
<button class="so-tempos">Salvar</button>
</form>
</section>

<section data-pagina="contas" hidden>
<div class="cabeca"><div><h1>Contas</h1><p>Quem pode entrar na página desta porta.</p></div></div>
<div class="card estreito"><div id="contasInfo"></div>
<div class="dica">As contas são criadas e editadas na página da portaria; esta porta recebe uma cópia e a usa mesmo sem comunicação.</div></div>
</section>
)HTML";

static const char JS_PORTA[] = R"JS(
const MODOS={C:'com a portaria',P:'sem a portaria: decide com a outra porta',I:'isolada: sem a portaria e sem a outra porta'};
function rapido(){return !!(E&&E.porta&&E.porta.pedido)}
function desenhar(e){
  const p=e.porta,o=p.outra;
  $('#blocos').innerHTML=
    bloco('Portaria',p.portaria?'OK':'Sem sinal',MODOS[p.modo]||p.modo,p.portaria?'ok':'perigo','placa')+
    bloco(o.nome,!o.comunicando?'Sem sinal':o.aberta?'Aberta':o.liberada?'Liberada':'Fechada',o.comunicando?'comunicando':'sem comunicação',!o.comunicando?'perigo':o.aberta||o.liberada?'aviso':'ok','porta')+
    bloco('Bypass',!p.portaria?'-':p.bypass?'Ligado':'Desligado',p.portaria?'informado pela portaria':'desconhecido',p.portaria&&p.bypass?'aviso':'','cadeado')+
    blocoWifi(e);
  $('#nomePorta').textContent=e.nome;
  mostrarSituacao($('#estado'),p);
  $('#detalhes').innerHTML=linhasPorta(p)+linha('Sinaleira',p.sinaleira?'acesa':'apagada');
  const b=$('#btnAbrir');b.disabled=p.pedido;b.textContent=p.pedido?'Pedindo à portaria...':'Abrir '+e.nome;
  mostrarResultado($('#resultado'),p.resultado);
  $('#comunicacao').innerHTML=
    linha('Funcionando',esc(MODOS[p.modo]||p.modo))+
    linha('Portaria',p.portaria?pill('comunicando','ok'):pill('sem comunicação','perigo'))+
    linha('Bypass',p.portaria?(p.bypass?pill('LIGADO','aviso'):'desligado'):'desconhecido')+
    linha(o.nome,!o.comunicando?pill('sem comunicação','perigo'):o.aberta?pill('aberta','aviso'):o.liberada?pill('liberada','aviso'):pill('fechada','ok'))+
    linha('Sem comunicação (regra da portaria)',p.cfg.liberarSemComunicacao?'libera':'bloqueia');
  $('#entradas').innerHTML=listaES(p.entradas)+listaES(p.saidas);
  const tempos=p.cfg.tempoAbertura+'/'+p.cfg.tempoAlarme+'/'+p.cfg.alarmeForcada;
  if(!opPreenchido||(!opSujo&&tempos!==opVisto)){
    const f=$('#formOp');
    f.tempoAbertura.value=p.cfg.tempoAbertura;f.tempoAlarme.value=p.cfg.tempoAlarme;f.alarmeForcada.value=p.cfg.alarmeForcada;
    opPreenchido=true}
  $('#formOp').querySelectorAll('input').forEach(i=>i.disabled=!e.conta.permissoes.tempos);
  opVisto=tempos;  // mesmo com o formulário mexido: o aviso compara com o valor atual da placa
  const c=e.contas;
  $('#contasInfo').innerHTML=linha('Cópia da portaria',c.total+' conta(s) · '+
    (c.atualizada?pill('atualizada','ok'):c.portariaConhecida?pill('atualizando...','aviso'):pill('portaria sem comunicação','perigo')))+
    (c.lista?c.lista.map(x=>linha(x.nome,x.admin?pill('admin','aviso'):pill('usuário')+' '+
      (Object.keys(x.permissoes).filter(k=>x.permissoes[k]).join(', ')||'só vê'))).join(''):'')}

$('#btnAbrir').onclick=()=>acao('/api/abrir');
ciclo();
)JS";
