#pragma once
// Página da placa ainda sem papel (ver pagina_comum.h): o passo a passo do primeiro acesso.
// Só traz o painel; rede, registro e sistema são as seções comuns (o papel e a chave do grupo
// são escolhidos em Sistema).

static const char CORPO_INICIAL[] = R"HTML(
<section data-pagina="painel">
<div class="cabeca"><div><h1>Configuração inicial</h1><p id="subPainel">Placa nova</p></div></div>
<div class="card estreito"><h3>Passo a passo</h3><div id="passos"></div>
<div class="dica">Faça o mesmo nas 3 placas do conjunto: a chave do grupo é igual nas 3, e o papel é diferente em cada uma.</div></div>
</section>
)HTML";

static const char JS_INICIAL[] = R"JS(
function rapido(){return false}
$$('#menu a[href="#funcionamento"],#menu a[href="#contas"]').forEach(a=>a.hidden=true);
function passo(feito,titulo,detalhe,destino,botao){
  return '<div class="passo"><div><b>'+esc(titulo)+'</b><small>'+detalhe+'</small></div>'+
    (feito?pill('pronto','ok'):'<button class="sec pequeno" data-ir="'+destino+'">'+esc(botao)+'</button>')+'</div>'}
// Só troca o HTML quando muda: redesenhar a cada segundo tiraria o foco do botão.
let passosAtuais='';
function desenhar(e){
  const w=e.wifi,c=e.cfgRede;
  const h=
    passo(e.chave.definida,'1. Chave do grupo',e.chave.definida?'Impressão <span class="chave-impressao">'+esc(e.chave.impressao)+'</span>: confira se é igual nas 3 placas.':'Gere a chave na primeira placa e use a mesma nas outras duas.','#sistema','Definir')+
    passo(!!c.ssid&&w.conectado&&w.ssid===c.ssid,'2. Wi-Fi do prédio',c.ssid?esc(c.ssid)+(w.conectado?' · conectada, IP '+esc(w.ip):' · sem conexão agora'):'As 3 placas conversam pelo Wi-Fi do prédio. Com IP fixo, fica fácil achar a página depois.','#rede','Configurar')+
    passo(false,'3. Papel desta placa','Portaria, Porta A ou Porta B. Deixe por último: ao salvar, a placa reinicia já com a página do papel.','#sistema','Escolher');
  if(h!==passosAtuais)$('#passos').innerHTML=passosAtuais=h}
$('#passos').onclick=ev=>{const b=ev.target.closest('button[data-ir]');if(b)location.hash=b.dataset.ir};
ciclo();
)JS";
