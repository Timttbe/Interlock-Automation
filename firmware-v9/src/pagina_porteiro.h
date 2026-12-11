#pragma once
// Parte da página só da portaria (ver pagina_comum.h).

static const char CORPO_PORTEIRO[] = R"HTML(
<section data-pagina="painel">
<div class="cabeca"><div><h1>Painel</h1><p id="subPainel">Portaria</p></div>
<div class="acoes"><button class="sec so-bypass" id="btnBypass">Ligar bypass pela página</button></div></div>
<div class="blocos" id="blocos"></div>
<div class="grade">
<div class="card"><h3>Porta A</h3>
<div id="estA" class="estado n-mudo">...</div><div id="detA"></div>
<button class="abrir so-abrir" data-porta="A">Abrir Porta A</button><div class="res" id="resA"></div></div>
<div class="card"><h3>Porta B</h3>
<div id="estB" class="estado n-mudo">...</div><div id="detB"></div>
<button class="abrir so-abrir" data-porta="B">Abrir Porta B</button><div class="res" id="resB"></div></div>
</div>
<h2>Bypass e entradas</h2>
<div class="grade topo">
<div class="card"><h3>Bypass</h3><div id="bypassInfo"></div>
<div class="dica">Com o bypass ligado, as duas portas podem abrir ao mesmo tempo. A chave e a página mandam no mesmo bypass e vale o último comando: a página desliga o bypass mesmo com a chave ligada, e mexer na chave liga ou desliga de novo. Se a portaria reiniciar, o bypass segue a posição da chave.</div></div>
<div class="card"><h3>Entradas e saídas</h3><div id="entradas"></div></div>
</div>
</section>

<section data-pagina="funcionamento" hidden>
<div class="cabeca"><div><h1>Funcionamento</h1><p>Regra do intertravamento, para as três placas.</p></div></div>
<form class="card estreito" id="formOp">
<label style="margin-top:0">Quando falta notícia de uma placa (rede fora, placa desligada)
<select name="semComunicacao">
<option value="0">Bloquear: o intertravamento vale sempre</option>
<option value="1">Liberar mesmo assim: ninguém fica preso, mas as duas portas podem abrir juntas</option>
</select></label>
<div class="dica">As portas copiam esta regra e seguem com ela mesmo sem a portaria. Com Bloquear, instale em cada porta uma botoeira de emergência que corta a alimentação do eletroímã por fora da placa: é ela que garante a saída se uma placa ou a rede falhar. Só o admin muda esta regra. Tempo de abertura e tempo do alarme ficam na página de cada porta.</div>
<button class="so-admin">Salvar</button>
</form>
</section>

<section data-pagina="contas" hidden>
<div class="cabeca"><div><h1>Contas</h1><p>Quem pode entrar nas páginas das 3 placas.</p></div></div>
<div class="grade topo">
<div class="card so-admin"><h3>Contas</h3>
<div id="listaContas"></div>
<form id="formNovaConta" autocomplete="off">
<label>Nome da conta nova<input name="nome" maxlength="20" required autocapitalize="none" spellcheck="false" placeholder="ex.: joao"></label>
<label>Senha<input name="senha" type="password" minlength="6" maxlength="63" required autocomplete="new-password"></label>
<label>Pode</label><div class="permissoes" id="permNova"></div>
<button>Criar conta</button>
</form>
<div class="dica">As contas valem nas 3 placas: as portas recebem uma cópia sozinhas, com as permissões. Toda conta vê o painel e o registro e troca a própria senha; o resto é o que estiver marcado. Rede, regra para quando falta comunicação, firmware e contas são só do admin.</div>
</div>
<form class="card" id="formMinhaSenha" autocomplete="off"><h3>Minha senha</h3>
<label>Senha atual<input name="atual" type="password" required autocomplete="current-password"></label>
<label>Nova senha<input name="nova" type="password" minlength="6" maxlength="63" required autocomplete="new-password"></label>
<label>Repita a nova senha<input name="repete" type="password" minlength="6" maxlength="63" required autocomplete="new-password"></label>
<button>Trocar minha senha</button>
</form>
</div>
</section>
)HTML";

static const char JS_PORTEIRO[] = R"JS(
const MODOS={C:'com a portaria',P:'sem a portaria',I:'isolada'};
function rapido(){return !!(E&&E.portaria&&E.portaria.portas.some(p=>p.resultado&&p.resultado.aguardando))}
function desenhar(e){
  const pt=e.portaria,tocando=pt.portas.filter(p=>p.buzzer).map(p=>p.nome),placas=e.pares.filter(x=>x.eu||x.online).length;
  const mudas=pt.portas.filter(p=>!p.comunicando).map(p=>p.nome);  // sem notícia: o buzzer dela não diz nada
  $('#blocos').innerHTML=
    bloco('Bypass',pt.bypass?'Ligado':'Desligado',pt.bypass?(pt.pelaChave?'pela chave':'pela página'):'só uma porta por vez',pt.bypass?'aviso':'ok','cadeado')+
    bloco('Buzzer',tocando.length?'Tocando':'Desligado',[tocando.join(' e '),mudas.length?'sem notícia da '+mudas.join(' e '):''].filter(Boolean).join(' · ')||'nenhuma porta em alarme',tocando.length?'perigo':mudas.length?'aviso':'ok','sino')+
    bloco('Placas',placas+' de '+e.pares.length,placas===e.pares.length?'todas comunicando':'alguma sem comunicação',placas===e.pares.length?'ok':'perigo','placa')+
    blocoWifi(e);
  pt.portas.forEach(p=>{
    const L=p.letra;
    mostrarSituacao($('#est'+L),p);
    const permissao=linha('Abrir agora',pill(p.permissao,p.podeAbrir?'ok':'aviso'));
    $('#det'+L).innerHTML=!p.comunicando?permissao:linhasPorta(p)+
      linha('Buzzer',p.buzzer?pill('TOCANDO','perigo'):'desligado')+
      linha('Funcionando',esc(MODOS[p.modo]||p.modo))+permissao;
    mostrarResultado($('#res'+L),p.resultado)});
  $('#bypassInfo').innerHTML=linha('Chave',pt.chave?pill('ligada','aviso'):'desligada')+linha('Bypass',pt.bypass?pill(pt.pelaChave?'ligado pela chave':'ligado pela página','aviso'):'desligado');
  const b=$('#btnBypass');b.textContent=pt.bypass?'Desligar bypass pela página':'Ligar bypass pela página';b.classList.toggle('sec',!pt.bypass);
  $('#entradas').innerHTML=listaES(pt.entradas)+listaES(pt.saidas);
  const op=$('#formOp').semComunicacao;op.disabled=!e.conta.admin;  // os outros só veem a regra
  const regra=pt.cfg.liberarSemComunicacao?'1':'0';
  if(!opPreenchido||op.disabled||(!opSujo&&regra!==opVisto)){op.value=regra;opPreenchido=true}
  opVisto=regra;  // mesmo com o formulário mexido: o aviso de "liberar" compara com o valor atual da placa
  desenharContas(e.contas)}

// Permissões de uma conta de usuário (contas.h): caixas com o nome do campo que vai no pedido.
const PERMISSOES={abrir:'abrir as portas pela página',bypass:'ligar e desligar o bypass',tempos:'mudar os tempos das portas',reiniciar:'reiniciar as placas'};
function caixasPermissoes(p,conta){
  return Object.keys(PERMISSOES).map(k=>'<label class="check"><input type="checkbox" name="'+k+'" value="1"'+(p[k]?' checked':'')+
    (conta?' data-conta="'+esc(conta)+'"':'')+'> '+PERMISSOES[k]+'</label>').join('')}
$('#permNova').innerHTML=caixasPermissoes({abrir:1,bypass:1,tempos:1,reiniciar:1});

// A lista só é redesenhada quando muda (os botões dela continuam funcionando entre uma consulta e outra).
let contasDesenhadas='';
function desenharContas(c){
  if(!c.lista)return;
  const chave=JSON.stringify(c.lista);
  if(chave===contasDesenhadas)return;
  contasDesenhadas=chave;
  $('#listaContas').innerHTML=c.lista.map(x=>linha(x.nome,
    (x.admin?pill('admin','aviso'):pill('usuário'))+
    ' <button type="button" class="sec pequeno" data-senha="'+esc(x.nome)+'">Nova senha</button>'+
    (x.admin?'':' <button type="button" class="perigo pequeno" data-apagar="'+esc(x.nome)+'">Apagar</button>'))+
    (x.admin?'':'<div class="permissoes">'+caixasPermissoes(x.permissoes,x.nome)+'</div>')).join('')+
    '<div class="dica">'+c.total+' de '+c.max+' contas</div>'}
$('#listaContas').onclick=ev=>{
  const b=ev.target.closest('button');if(!b)return;
  if(b.dataset.apagar){
    const nome=b.dataset.apagar;
    if(confirm('Apagar a conta "'+nome+'"? Ela sai das 3 placas.'))acao('/api/contas/apagar',{nome});
  }else if(b.dataset.senha){
    const nome=b.dataset.senha,senha=prompt('Nova senha para "'+nome+'" (de 6 a 63 caracteres):');
    if(senha)acao('/api/contas/senha',{nome,senha});
  }};
// Mudar uma caixa salva na hora as 4 permissões daquela conta.
$('#listaContas').onchange=ev=>{
  const c=ev.target.dataset.conta;if(!c)return;
  const dados={nome:c};
  $('#listaContas').querySelectorAll('input[data-conta]').forEach(i=>{if(i.dataset.conta===c)dados[i.name]=i.checked?'1':'0'});
  acao('/api/contas/permissoes',dados).then(j=>{if(!j)contasDesenhadas=''})};  // falhou: a próxima consulta volta ao valor da placa
$('#formNovaConta').onsubmit=async ev=>{
  ev.preventDefault();
  if(await acao('/api/contas/criar',new FormData(ev.target)))ev.target.reset()};  // reset volta as caixas a marcadas
$('#formMinhaSenha').onsubmit=async ev=>{
  ev.preventDefault();
  const f=ev.target;
  if(f.nova.value!==f.repete.value)return aviso('As duas senhas novas não são iguais.',true);
  if(await acao('/api/minha-senha',new FormData(f)))f.reset()};

document.querySelectorAll('button[data-porta]').forEach(b=>b.onclick=()=>acao('/api/abrir',{porta:b.dataset.porta}));
$('#btnBypass').onclick=()=>{
  if(!E)return;
  const ligar=!E.portaria.bypass;
  if(ligar&&!confirm('Ligar o bypass? As duas portas vão poder abrir ao mesmo tempo.'))return;
  acao('/api/bypass',{ligar:ligar?1:0})};
ciclo();
)JS";
