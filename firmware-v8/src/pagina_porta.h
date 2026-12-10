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
<button class="abrir" id="btnAbrir">Abrir</button>
<div class="res" id="resultado"></div>
</div>
<div class="card"><h3>Comunicação</h3><div id="comunicacao"></div></div>
</div>
<h2>Entradas e saídas</h2>
<div class="card" id="entradas"></div>
</section>

<section data-pagina="funcionamento" hidden>
<div class="cabeca"><div><h1>Funcionamento</h1><p>Tempos e regra desta porta.</p></div></div>
<form class="card estreito" id="formOp">
<label style="margin-top:0">Tempo de abertura (segundos)<input name="tempoAbertura" type="number" min="1" max="60" required></label>
<label>Buzzer na portaria com a porta aberta há mais de (segundos)<input name="tempoAlarme" type="number" min="5" max="3600" required></label>
<label>Sem a portaria e sem notícia da outra porta
<select name="semComunicacao">
<option value="1">Liberar mesmo assim (ninguém fica preso entre as portas)</option>
<option value="0">Bloquear (esta porta só abre com notícia da outra)</option>
</select></label>
<div class="dica">Com a portaria fora do ar, mas a outra porta comunicando, as duas portas continuam se respeitando sozinhas. Para o intertravamento valer sempre, escolha Bloquear nas duas portas e na portaria.</div>
<button>Salvar</button>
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
    linha('Sem portaria e sem a outra porta',p.cfg.liberarSemComunicacao?'libera':'bloqueia');
  $('#entradas').innerHTML=listaES(p.entradas)+listaES(p.saidas);
  if(!opPreenchido){
    const f=$('#formOp');
    f.tempoAbertura.value=p.cfg.tempoAbertura;f.tempoAlarme.value=p.cfg.tempoAlarme;
    f.semComunicacao.value=p.cfg.liberarSemComunicacao?'1':'0';opPreenchido=true}
  const c=e.contas;
  $('#contasInfo').innerHTML=linha('Cópia da portaria',c.total+' conta(s) · '+
    (c.atualizada?pill('atualizada','ok'):c.portariaConhecida?pill('atualizando...','aviso'):pill('portaria sem comunicação','perigo')))+
    (c.lista?c.lista.map(x=>linha(x.nome,x.admin?pill('admin','aviso'):pill('usuário'))).join(''):'')}

$('#btnAbrir').onclick=()=>acao('/api/abrir');
ciclo();
)JS";
