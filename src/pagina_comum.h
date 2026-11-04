#pragma once
// Partes da página comuns às 3 placas, no padrão visual dos sites da Wires (o mesmo do Wires Task
// Manager e do Wires-Elevator): menu lateral, as cores e a fonte deles, nos dois temas.
//
// Sem bibliotecas. A fonte Plus Jakarta Sans vem da internet quando o navegador tem internet; sem
// ela (ex.: na rede própria da placa) a página usa a fonte do sistema, sem travar.
//
// Montagem (web_porta.cpp / web_porteiro.cpp):
//   PAGINA_INICIO + CSS_COMUM + PAGINA_CABECALHO + corpo do papel + SECOES_COMUNS
//   + PAGINA_SCRIPT + JS_COMUM + script do papel + PAGINA_FIM
// O corpo do papel traz as seções painel, funcionamento e contas; as outras são comuns. Cada seção
// é um <section data-pagina="..."> e aparece conforme o endereço (#painel, #rede...).
// O script do papel define desenhar(e) e rapido(), e chama ciclo() no fim.
//
// Sem login, a página mostra a tela de login (os dados vêm de /api/estado, que pede login).
// Elementos com a classe "so-admin" só aparecem para o admin (as rotas também conferem).

#include "config.h"

static const char PAGINA_INICIO[] = R"HTML(<!DOCTYPE html>
<html lang="pt-BR"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Interlock</title>
<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Plus+Jakarta+Sans:wght@400;500;600;700&display=swap" media="print" onload="this.media='all'">
<script>try{document.documentElement.dataset.tema=localStorage.getItem('tema')||(matchMedia('(prefers-color-scheme: light)').matches?'claro':'escuro')}catch(e){document.documentElement.dataset.tema='escuro'}</script>
<style>)HTML";

static const char CSS_COMUM[] = R"CSS(
:root{color-scheme:dark;
--fundo:#171717;--lateral:#141414;--card:#1e1e1e;--card2:#222;--borda:#ffffff17;--campo:#ffffff21;--linha:#ffffff10;
--texto:#e8e8e8;--mudo:#a4a4a4;--ativo:#deae621f;
--primaria:#deae62;--primariaTexto:#161616;--primariaForte:#e6bc78;
--ouro:#deae62;--ouroTexto:#e1b671;--ouroFundo:#e1b6711a;--ouroBorda:#e1b67166;
--ok:#82c298;--okFundo:#82c2981a;--okBorda:#82c29866;
--perigo:#ef958e;--perigoFundo:#ef958e1a;--perigoBorda:#ef958e66;
--info:#7abbda;--infoFundo:#7abbda1a;--infoBorda:#7abbda66;
--laranja:#eba575;--laranjaFundo:#eba5751a;--laranjaBorda:#eba57566;
--elev1:0 1px 2px #00000038,0 10px 24px -20px #0009;--elev2:0 2px 8px #00000047,0 24px 50px -32px #000c}
:root[data-tema=claro]{color-scheme:light;
--fundo:#f2f2f2;--lateral:#ededed;--card:#f7f7f7;--card2:#ebebeb;--borda:#d1d1d1;--campo:#cacaca;--linha:#e3e3e3;
--texto:#0a0a0a;--mudo:#737373;--ativo:#e1e1e1;
--primaria:#171717;--primariaTexto:#fafafa;--primariaForte:#333;
--ouro:#f4ba5a;--ouroTexto:#845a00;--ouroFundo:#845a0014;--ouroBorda:#845a004d;
--ok:#00713d;--okFundo:#00713d14;--okBorda:#00713d4d;
--perigo:#a80018;--perigoFundo:#a8001814;--perigoBorda:#a800184d;
--info:#005bb4;--infoFundo:#005bb414;--infoBorda:#005bb44d;
--laranja:#a8480a;--laranjaFundo:#a8480a14;--laranjaBorda:#a8480a4d;
--elev1:0 1px 2px #0f172a0f,0 10px 24px -20px #0f172a33;--elev2:0 2px 8px #0f172a14,0 24px 50px -32px #0f172a47}
*{box-sizing:border-box}
[hidden]{display:none!important}
html,body{background:var(--lateral)}
body{margin:0;color:var(--texto);font:14px/1.5 "Plus Jakarta Sans",system-ui,-apple-system,"Segoe UI",Roboto,sans-serif}
body:not(.logado) .app{display:none}
body:not(.admin) .so-admin{display:none!important}
a{color:var(--info)}
::selection{background:var(--ouroFundo)}
.logo{display:block;height:28px;width:auto}
:root[data-tema=claro] .logo-escuro,:root:not([data-tema=claro]) .logo-claro{display:none}
svg.ic{width:18px;height:18px;flex-shrink:0;fill:none;stroke:currentColor;stroke-width:2;stroke-linecap:round;stroke-linejoin:round}
.app{display:grid;grid-template-columns:236px minmax(0,1fr);min-height:100vh}
.lateral{position:sticky;top:0;height:100vh;display:flex;flex-direction:column;padding:14px 12px;background:var(--lateral);overflow-y:auto}
.lateral-topo{display:flex;align-items:center;justify-content:space-between;gap:8px;padding:0 2px 18px}
.marca{display:flex;flex-direction:column;align-items:flex-start;gap:3px;text-decoration:none;min-width:0}
.marca span{font-size:10px;font-weight:700;letter-spacing:3px;color:var(--mudo);text-transform:uppercase;white-space:nowrap}
#menu{display:flex;flex-direction:column;gap:2px}
#menu a{display:flex;align-items:center;gap:12px;padding:8px 12px;border-radius:10px;color:var(--texto);opacity:.92;text-decoration:none;font-weight:500;font-size:14px;white-space:nowrap}
#menu a:hover{background:var(--card2);opacity:1}
#menu a.ativo{background:var(--ativo);color:var(--ouroTexto);opacity:1}
#menu .divisor{height:1px;margin:10px 4px}
.lateral-pe{margin-top:auto;display:flex;align-items:center;gap:8px;padding:12px 2px 2px}
.avatar{width:36px;height:36px;border-radius:50%;flex-shrink:0;display:flex;align-items:center;justify-content:center;background:var(--ativo);color:var(--ouroTexto);font-weight:700;font-size:13px}
.quem{flex:1;min-width:0;line-height:1.25}
.quem b{display:block;font-weight:600;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.quem span{display:block;font-size:12px;color:var(--mudo);overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
button.icone{margin:0;padding:0;width:34px;height:34px;display:inline-flex;align-items:center;justify-content:center;background:transparent;color:var(--mudo);border:0;border-radius:8px;font-weight:500}
button.icone:hover{background:var(--card2);color:var(--texto)}
.app.recolhido{grid-template-columns:68px minmax(0,1fr)}
.app.recolhido .lateral{padding:14px 10px}
.app.recolhido .marca,.app.recolhido #menu a span,.app.recolhido .quem{display:none}
.app.recolhido .lateral-topo{justify-content:center}
.app.recolhido #menu a{justify-content:center;padding:9px 0}
.app.recolhido .lateral-pe{flex-direction:column}
.topo-celular,.veu{display:none}
main{margin:10px 10px 10px 0;background:var(--fundo);border-radius:14px;padding:28px 32px 40px;min-width:0;min-height:calc(100vh - 20px)}
main>*{max-width:1280px;margin-left:auto;margin-right:auto}
.cabeca{display:flex;align-items:flex-start;justify-content:space-between;gap:16px;flex-wrap:wrap;padding-bottom:18px;margin-bottom:20px;border-bottom:1px solid var(--borda)}
.cabeca p{margin:2px 0 0;color:var(--mudo);font-size:14px}
.cabeca .acoes{margin:0}
h1{font-size:24px;line-height:32px;font-weight:600;margin:0}
h2{font-size:16px;font-weight:600;margin:28px 0 12px}
h3{margin:0 0 10px;font-size:15px;font-weight:600}
.grade{display:grid;gap:14px;grid-template-columns:repeat(auto-fit,minmax(300px,1fr))}
.grade.topo{align-items:start}
.pilha{display:grid;gap:14px}
.estreito{max-width:560px}
.card{background:var(--card);border:1px solid var(--borda);border-radius:14px;padding:18px;min-width:0;box-shadow:var(--elev1)}
.linha{display:flex;justify-content:space-between;align-items:center;gap:12px;padding:7px 0;border-bottom:1px solid var(--linha);font-size:14px}
.linha:last-child{border-bottom:0}
.linha>span:first-child{color:var(--mudo);flex:1 1 0;min-width:0}
.linha>span:last-child{flex:0 1 auto;max-width:62%;text-align:right;overflow-wrap:break-word}
.pill{display:inline-flex;align-items:center;gap:4px;padding:2px 8px;border-radius:999px;font-size:11px;line-height:15px;font-weight:500;border:1px solid var(--borda);color:var(--mudo);background:var(--card2);white-space:nowrap}
.pill.ok{color:var(--ok);border-color:var(--okBorda);background:var(--okFundo)}
.pill.aviso{color:var(--ouroTexto);border-color:var(--ouroBorda);background:var(--ouroFundo)}
.pill.perigo{color:var(--perigo);border-color:var(--perigoBorda);background:var(--perigoFundo)}
.mudo{color:var(--mudo)}
.vermelho{color:var(--perigo)}
.dica{font-size:12px;color:var(--mudo);margin-top:6px}
.estado{font-size:20px;font-weight:600;letter-spacing:.6px;padding:14px;border-radius:10px;text-align:center;margin:0 0 10px;border:1px solid transparent;overflow-wrap:anywhere}
.n-info{background:var(--infoFundo);color:var(--info);border-color:var(--infoBorda)}
.n-aviso{background:var(--ouroFundo);color:var(--ouroTexto);border-color:var(--ouroBorda)}
.n-laranja{background:var(--laranjaFundo);color:var(--laranja);border-color:var(--laranjaBorda)}
.n-perigo{background:var(--perigoFundo);color:var(--perigo);border-color:var(--perigoBorda)}
.n-mudo{background:var(--card2);color:var(--mudo);border-color:var(--borda)}
.pisca{animation:pisca 1s infinite}
@keyframes pisca{50%{opacity:.55}}
button{font:inherit;font-size:14px;font-weight:500;cursor:pointer;border-radius:10px;height:40px;padding:0 16px;border:1px solid var(--primaria);background:var(--primaria);color:var(--primariaTexto);margin-top:14px;display:inline-flex;align-items:center;justify-content:center;gap:8px;white-space:nowrap}
button:hover{background:var(--primariaForte);border-color:var(--primariaForte)}
button.sec{background:transparent;color:var(--texto);border-color:var(--borda)}
button.sec:hover{background:var(--card2)}
button.perigo{background:transparent;border-color:var(--perigoBorda);color:var(--perigo)}
button.perigo:hover{background:var(--perigoFundo)}
button.pequeno{margin:0;height:32px;padding:0 12px;font-size:13px}
button:disabled{opacity:.45;cursor:not-allowed}
button:focus-visible,a:focus-visible{outline:2px solid var(--ouro);outline-offset:2px}
.abrir{width:100%}
.acoes{display:flex;flex-wrap:wrap;gap:8px;margin-top:10px}
.acoes button{margin:0}
.res{font-size:13px;color:var(--mudo);min-height:1.4em;margin-top:8px}
.res.ok{color:var(--ok)}
.res.erro{color:var(--perigo)}
label{display:block;font-size:13px;color:var(--texto);margin-top:12px}
input,select{display:block;width:100%;margin-top:6px;height:40px;padding:0 12px;background:transparent;border:1px solid var(--campo);border-radius:6px;color:var(--texto);font:inherit;font-size:14px}
select{background:var(--fundo)}
input::placeholder{color:var(--mudo)}
input:focus,select:focus{outline:none;border-color:var(--ouro);box-shadow:0 0 0 3px var(--ouroFundo)}
input:disabled{opacity:.5}
input[type=file]{height:auto;padding:6px;cursor:pointer;color:var(--mudo)}
input[type=file]::file-selector-button{font:inherit;font-size:13px;font-weight:500;height:30px;margin-right:10px;padding:0 12px;border:1px solid var(--borda);border-radius:8px;background:var(--card2);color:var(--texto);cursor:pointer}
label.check{display:flex;align-items:center;gap:8px;margin-top:14px}
label.check input{display:inline;width:16px;height:16px;margin:0;accent-color:var(--ouro)}
.faixa{padding:10px 14px;border-radius:10px;margin-bottom:8px;font-size:14px;border:1px solid}
.faixa.aviso{background:var(--ouroFundo);color:var(--ouroTexto);border-color:var(--ouroBorda)}
.faixa.perigo{background:var(--perigoFundo);color:var(--perigo);border-color:var(--perigoBorda)}
.faixa a{color:inherit}
.blocos{display:grid;gap:12px;grid-template-columns:repeat(auto-fit,minmax(170px,1fr));margin-bottom:14px}
.bloco{background:var(--card);border:1px solid var(--borda);border-radius:14px;padding:14px 16px;box-shadow:var(--elev1);min-width:0;position:relative}
.bloco span{display:block;font-size:11px;font-weight:600;letter-spacing:.6px;text-transform:uppercase;color:var(--mudo);padding-right:40px}
.bloco b{display:block;font-size:26px;line-height:34px;font-weight:600;overflow-wrap:anywhere}
.bloco small{display:block;font-size:12px;color:var(--mudo);overflow-wrap:anywhere}
.bloco .caixa-icone{position:absolute;top:12px;right:12px;width:34px;height:34px;border:1px solid var(--borda);border-radius:8px;display:flex;align-items:center;justify-content:center;color:var(--mudo)}
.bloco.ok b{color:var(--ok)}.bloco.perigo b{color:var(--perigo)}.bloco.aviso b{color:var(--ouroTexto)}
.tabela{width:100%;border-collapse:collapse;font-size:13px}
.tabela th{text-align:left;color:var(--mudo);font-weight:500;padding:10px 12px;border-bottom:1px solid var(--borda);white-space:nowrap}
.tabela td{padding:10px 12px;border-bottom:1px solid var(--linha);vertical-align:middle;white-space:nowrap}
.tabela tr:last-child td{border-bottom:0}
.rolagem{overflow-x:auto}
.mono{font-family:ui-monospace,Consolas,monospace;font-size:12.5px}
.registro{font-family:ui-monospace,Consolas,monospace;font-size:12.5px;max-height:560px;overflow:auto}
.registro div{padding:4px 0;border-bottom:1px solid var(--linha)}
.registro time{color:var(--mudo);margin-right:8px}
#listaRedes{display:flex;flex-direction:column;gap:4px;margin-top:8px}
#listaRedes button{margin:0;height:auto;min-height:36px;padding:6px 10px;justify-content:flex-start;white-space:normal;text-align:left;background:var(--card2);border-color:var(--borda);color:var(--texto)}
#listaRedes button:hover{border-color:var(--ouroBorda)}
#listaRedes small{color:var(--mudo)}
progress{width:100%;margin-top:10px;accent-color:var(--ouro)}
.login{min-height:100vh;display:flex;align-items:center;justify-content:center;padding:16px;background:var(--fundo)}
.login form{width:100%;max-width:300px;padding:24px 18px 20px;border-radius:14px;box-shadow:var(--elev2)}
.login .logo{height:32px;margin:0 auto 4px}
.login h3{text-align:center;color:var(--mudo);font-weight:600;font-size:10px;letter-spacing:3px;text-transform:uppercase;margin-bottom:8px}
.login #btnEntrar{width:100%;margin-top:18px}
.campo-senha{position:relative}
.campo-senha input{padding-right:40px}
.campo-senha button.icone{position:absolute;right:3px;bottom:3px}
.toast{position:fixed;left:50%;bottom:20px;transform:translate(-50%,200%);background:var(--card);border:1px solid var(--borda);box-shadow:var(--elev2);padding:12px 16px;border-radius:12px;transition:transform .25s;max-width:calc(100vw - 32px);z-index:30}
.toast.mostra{transform:translate(-50%,0)}
.toast.ok{border-color:var(--okBorda)}
.toast.erro{border-color:var(--perigoBorda)}
@media (max-width:860px){
.app,.app.recolhido{grid-template-columns:minmax(0,1fr)}
.lateral{position:fixed;left:0;top:0;z-index:25;width:260px;transform:translateX(-100%);transition:transform .2s;box-shadow:var(--elev2)}
.app.recolhido .lateral{padding:14px 12px}
.app.recolhido .marca,.app.recolhido #menu a span,.app.recolhido .quem{display:revert}
.app.recolhido #menu a{justify-content:flex-start;padding:8px 12px}
.app.recolhido .lateral-pe{flex-direction:row}
body.menu-aberto .lateral{transform:none}
body.menu-aberto .veu{display:block;position:fixed;inset:0;z-index:24;background:rgba(0,0,0,.5)}
#btnRecolher{display:none}
.topo-celular{display:flex;align-items:center;gap:10px;padding:10px 12px;position:sticky;top:0;z-index:5;background:var(--lateral)}
.topo-celular .marca{flex:1}
main{margin:0;border-radius:0;padding:18px 14px 32px;min-height:calc(100vh - 56px)}
h1{font-size:21px;line-height:28px}
.blocos{grid-template-columns:repeat(2,minmax(0,1fr))}
.bloco b{font-size:20px;line-height:28px}
}
@media (max-width:360px){.bloco .caixa-icone{display:none}.bloco span{padding-right:0}}
)CSS";

static const char PAGINA_CABECALHO[] = R"HTML(</style></head><body>
<div id="login" class="login" hidden>
<form class="card" id="formLogin">
<img class="logo logo-claro" src="/logo-claro.png?v=)HTML" FW_VERSAO R"HTML(" alt="Wires">
<img class="logo logo-escuro" src="/logo-escuro.png?v=)HTML" FW_VERSAO R"HTML(" alt="Wires">
<h3>Interlock</h3>
<label>Usuário<input name="usuario" autocomplete="username" autocapitalize="none" spellcheck="false" required placeholder="Usuário"></label>
<label class="campo-senha">Senha<input name="senha" type="password" autocomplete="current-password" required placeholder="Digite sua senha">
<button type="button" class="icone" id="btnVerSenha" title="Mostrar a senha" aria-label="Mostrar a senha"></button></label>
<button id="btnEntrar">Entrar</button>
<div class="res erro" id="loginErro"></div>
</form>
</div>

<div class="app" id="app">
<aside class="lateral">
<div class="lateral-topo">
<a class="marca" href="#painel">
<img class="logo logo-claro" src="/logo-claro.png?v=)HTML" FW_VERSAO R"HTML(" alt="Wires">
<img class="logo logo-escuro" src="/logo-escuro.png?v=)HTML" FW_VERSAO R"HTML(" alt="Wires">
<span>Interlock</span>
</a>
<button type="button" class="icone" id="btnRecolher" title="Recolher o menu" aria-label="Recolher o menu"></button>
</div>
<nav id="menu">
<a href="#painel" data-icone="painel"><span>Painel</span></a>
<a href="#funcionamento" data-icone="porta"><span>Funcionamento</span></a>
<a href="#registro" data-icone="lista"><span>Registro</span></a>
<div class="divisor"></div>
<a href="#contas" data-icone="contas"><span>Contas</span></a>
<a href="#rede" data-icone="wifi"><span>Rede</span></a>
<a href="#sistema" data-icone="ajustes"><span>Sistema</span></a>
</nav>
<div class="lateral-pe">
<span class="avatar" id="avatar"></span>
<div class="quem" id="quem"></div>
<button type="button" class="icone" id="btnTema" title="Tema claro ou escuro" aria-label="Tema claro ou escuro"></button>
<button type="button" class="icone" id="btnSair" title="Sair" aria-label="Sair"></button>
</div>
</aside>
<div>
<div class="topo-celular">
<button type="button" class="icone" id="btnMenu" title="Menu" aria-label="Menu"></button>
<a class="marca" href="#painel">
<img class="logo logo-claro" src="/logo-claro.png?v=)HTML" FW_VERSAO R"HTML(" alt="Wires">
<img class="logo logo-escuro" src="/logo-escuro.png?v=)HTML" FW_VERSAO R"HTML(" alt="Wires">
</a>
<span class="avatar" id="avatarCelular"></span>
</div>
<main>
<div id="offline" class="faixa perigo" hidden>Sem resposta da placa. Tentando de novo...</div>
<div id="faixas"></div>
)HTML";

static const char SECOES_COMUNS[] = R"HTML(
<section data-pagina="registro" hidden>
<div class="cabeca"><div><h1>Registro</h1><p>Os últimos 40 eventos desta placa (somem quando ela reinicia).</p></div></div>
<div class="card registro" id="listaRegistro"></div>
</section>

<section data-pagina="rede" hidden>
<div class="cabeca"><div><h1>Rede</h1><p>Wi-Fi do prédio. A página abre no IP que o roteador der (DHCP) ou no IP fixo salvo aqui.</p></div></div>
<div class="grade topo">
<div class="card"><h3>Agora</h3><div id="redeAtual"></div></div>
<form class="card so-admin" id="formRede" autocomplete="off"><h3>Configurar</h3>
<label>Nome do Wi-Fi<input name="ssid" maxlength="32" required></label>
<button type="button" class="sec" id="btnProcurar">Procurar redes</button>
<div id="listaRedes"></div>
<label>Senha do Wi-Fi<input name="senha" type="password" maxlength="63" placeholder="em branco = manter a atual"></label>
<div class="dica">Ao trocar o nome do Wi-Fi, deixe a senha em branco só se a rede for aberta.</div>
<label class="check"><input type="checkbox" name="dhcp"> IP automático (DHCP)</label>
<div id="ipFixo">
<label>IP<input name="ip" required placeholder="192.168.0.50"></label>
<label>Máscara<input name="mascara" required placeholder="255.255.255.0"></label>
<label>Gateway<input name="gateway" required placeholder="192.168.0.1"></label>
<label>DNS (opcional)<input name="dns" placeholder="em branco = o gateway"></label>
</div>
<label>Grupo do intertravamento<input name="grupo" type="number" min="1" max="99" required></label>
<div class="dica">Só mude o grupo se houver mais de um intertravamento na mesma rede. As 3 placas de um conjunto precisam do mesmo grupo.</div>
<button>Salvar e reiniciar</button>
</form>
</div>
</section>

<section data-pagina="sistema" hidden>
<div class="cabeca"><div><h1>Sistema</h1><p>Placas do conjunto, firmware e manutenção.</p></div>
<div class="acoes"><button class="sec" id="btnReiniciar">Reiniciar esta placa</button></div></div>
<div class="pilha">
<div class="card"><h3>Placas do sistema</h3><div class="rolagem"><table class="tabela">
<thead><tr><th>Placa</th><th>Situação</th><th>IP</th><th>Sinal</th><th>Firmware</th><th>Ligada há</th></tr></thead>
<tbody id="pares"></tbody></table></div></div>
<div class="grade topo">
<div class="card"><h3>Esta placa</h3><div id="dadosPlaca"></div></div>
<form class="card so-admin" id="formFirmware"><h3>Firmware</h3>
<label>Arquivo do firmware (firmware.bin)<input type="file" name="firmware" accept=".bin" required></label>
<div class="dica">Na pasta <span class="mono">.pio/build/<span id="envNome"></span></span> do projeto.</div>
<progress id="progresso" max="100" value="0" hidden></progress>
<button>Enviar firmware</button>
</form>
</div>
</div>
</section>
</main>
</div>
</div>
<div class="veu" id="veu"></div>
<div class="toast" id="toast" role="status"></div>
)HTML";

static const char PAGINA_SCRIPT[] = "<script>\n";

static const char JS_COMUM[] = R"JS(
'use strict';
const $=s=>document.querySelector(s);
const $$=s=>[...document.querySelectorAll(s)];
const esc=t=>String(t==null?'':t).replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
let E=null,falhas=0,redePreenchida=false,esperando=false;

const ICONES={
painel:'<rect x="3" y="3" width="7" height="7" rx="1"/><rect x="14" y="3" width="7" height="7" rx="1"/><rect x="14" y="14" width="7" height="7" rx="1"/><rect x="3" y="14" width="7" height="7" rx="1"/>',
porta:'<path d="M13 4h3a2 2 0 0 1 2 2v14M2 20h3M13 20h9M10 12v.01"/><path d="M13 4.6v16.1a1 1 0 0 1-1.2 1L5 20V5.6a2 2 0 0 1 1.5-2l4-1A2 2 0 0 1 13 4.6Z"/>',
lista:'<path d="M8 6h13M8 12h13M8 18h13M3 6h.01M3 12h.01M3 18h.01"/>',
contas:'<path d="M16 21v-2a4 4 0 0 0-4-4H6a4 4 0 0 0-4 4v2"/><circle cx="9" cy="7" r="4"/><path d="M22 21v-2a4 4 0 0 0-3-3.87M16 3.13a4 4 0 0 1 0 7.75"/>',
wifi:'<path d="M2 8.8a15 15 0 0 1 20 0M5 12.9a10 10 0 0 1 14 0M8.5 16.4a5 5 0 0 1 7 0M12 20h.01"/>',
ajustes:'<path d="M4 21v-7M4 10V3M12 21v-9M12 8V3M20 21v-5M20 12V3M1 14h6M9 8h6M17 16h6"/>',
sol:'<circle cx="12" cy="12" r="4"/><path d="M12 2v2M12 20v2M4.9 4.9l1.4 1.4M17.7 17.7l1.4 1.4M2 12h2M20 12h2M6.3 17.7l-1.4 1.4M19.1 4.9l-1.4 1.4"/>',
lua:'<path d="M12 3a6 6 0 0 0 9 9 9 9 0 1 1-9-9Z"/>',
sair:'<path d="M9 21H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h4"/><path d="m16 17 5-5-5-5M21 12H9"/>',
menu:'<path d="M4 6h16M4 12h16M4 18h16"/>',
recolher:'<rect x="3" y="3" width="18" height="18" rx="2"/><path d="M9 3v18"/>',
olho:'<path d="M2 12s3.5-7 10-7 10 7 10 7-3.5 7-10 7S2 12 2 12z"/><circle cx="12" cy="12" r="3"/>',
placa:'<rect x="7" y="7" width="10" height="10" rx="1.5"/><path d="M9.5 3v4M14.5 3v4M9.5 17v4M14.5 17v4M3 9.5h4M3 14.5h4M17 9.5h4M17 14.5h4"/>',
cadeado:'<rect x="3" y="11" width="18" height="11" rx="2"/><path d="M7 11V7a5 5 0 0 1 9.9-1"/>',
sino:'<path d="M6 8a6 6 0 0 1 12 0c0 7 3 9 3 9H3s3-2 3-9"/><path d="M10.3 21a2 2 0 0 0 3.4 0"/>'};
const ic=n=>'<svg class="ic" viewBox="0 0 24 24" aria-hidden="true">'+(ICONES[n]||'')+'</svg>';

function tempo(s){s=Math.max(0,Math.round(s));if(s<120)return s+' s';if(s<7200)return Math.round(s/60)+' min';if(s<172800)return Math.round(s/3600)+' h';return Math.round(s/86400)+' dias'}
function linha(rotulo,valor){return '<div class="linha"><span>'+esc(rotulo)+'</span><span>'+valor+'</span></div>'}
function pill(texto,classe){return '<span class="pill '+(classe||'')+'">'+esc(texto)+'</span>'}
function bloco(rotulo,valor,detalhe,classe,icone){return '<div class="bloco '+(classe||'')+'"><span>'+esc(rotulo)+'</span><b>'+esc(valor)+'</b><small>'+esc(detalhe)+'</small><div class="caixa-icone">'+ic(icone)+'</div></div>'}
function aviso(texto,erro){const t=$('#toast');t.textContent=texto;t.className='toast mostra '+(erro?'erro':'ok');clearTimeout(aviso.t);aviso.t=setTimeout(()=>t.classList.remove('mostra'),erro?7000:4000)}

async function api(url,dados){
  const r=await fetch(url,{method:'POST',body:new URLSearchParams(dados||{})});
  let j={};try{j=await r.json()}catch(e){}
  if(r.status===401&&url!=='/api/entrar')mostrarLogin();
  if(!r.ok||j.ok===false)throw new Error(j.erro||('A placa respondeu '+r.status));
  return j}

// Uma seção por página, escolhida pelo endereço (#painel, #rede...).
function mostrarPagina(){
  const s=$$('section[data-pagina]'),h=location.hash.slice(1);
  const p=s.some(x=>x.dataset.pagina===h)?h:'painel';
  s.forEach(x=>x.hidden=x.dataset.pagina!==p);
  $$('#menu a').forEach(a=>a.classList.toggle('ativo',a.getAttribute('href')==='#'+p));
  document.body.classList.remove('menu-aberto');
  window.scrollTo(0,0)}
window.addEventListener('hashchange',mostrarPagina);

function quando(ev){
  if(ev.hora)return new Date(ev.hora*1000).toLocaleString('pt-BR',{day:'2-digit',month:'2-digit',hour:'2-digit',minute:'2-digit',second:'2-digit'});
  return 'há '+tempo(ev.ha)}

// Linhas de entradas/saídas: [{nome,pino,ativa,textoAtiva,textoInativa,ha,cont?,travada?}]
function listaES(itens){
  return itens.map(x=>linha(x.nome+' (GPIO'+x.pino+')',
    (x.travada?'<b class="vermelho">'+esc(x.textoAtiva)+' há '+tempo(x.ha)+': fio em curto ou contato preso?</b>':esc(x.ativa?x.textoAtiva:x.textoInativa))+
    (x.cont!=null?' · '+x.cont+'×':''))).join('')}

// Quadro grande de uma porta. Na portaria, a porta pode estar sem comunicação.
function mostrarSituacao(el,p){
  const [c,t]=p.comunicando===false?['n-mudo','SEM COMUNICAÇÃO']:
    p.alarme?['n-perigo pisca','ABERTA HÁ '+tempo(p.abertaHa).toUpperCase()]:
    p.aberta?['n-laranja','ABERTA']:
    p.liberada?['n-aviso','LIBERADA · '+Math.ceil(p.restante/1000)+' s']:['n-info','FECHADA'];
  el.className='estado '+c;el.textContent=t}
function linhasPorta(p){
  return linha('Eletroímã',p.liberada?'solto · '+esc(p.origem)+(p.comBypass?' · bypass':''):'travando')+
    linha('Sensor',p.aberta?'aberta há '+tempo(p.abertaHa):'fechada')}
// Último pedido de abertura: {liberou,motivo,origem,ha, aguardando? (portaria), decidiu? (porta)}
function mostrarResultado(el,r){
  el.className='res'+(r&&!r.aguardando?(r.liberou?' ok':' erro'):'');
  el.textContent=!r?'':r.aguardando?'Liberada, esperando a porta confirmar...':
    [r.liberou?'Liberada':'Negada: '+r.motivo,r.origem,r.decidiu,'há '+tempo(r.ha)].filter(Boolean).join(' · ')}
// Botão que manda um comando: mostra a resposta e já consulta a placa de novo.
async function acao(url,dados){
  try{const j=await api(url,dados);aviso(j.msg);return j}
  catch(e){aviso(e.message,true)}
  finally{ciclo()}}

// Blocos do painel iguais nas 3 placas.
function blocoWifi(e){
  const w=e.wifi;
  return w.conectado?bloco('Wi-Fi','Conectado',w.ssid+' · '+w.rssi+' dBm','ok','wifi'):
    bloco('Wi-Fi','Sem Wi-Fi',e.ap.ligado?'rede própria '+e.ap.nome:'tentando conectar','perigo','wifi')}

function desenharComum(e){
  document.title=e.nome+' · Interlock';
  document.body.classList.add('logado');
  document.body.classList.toggle('admin',e.conta.admin);
  const ini=e.conta.nome.replace(/[^a-z0-9]/gi,'').slice(0,2).toUpperCase();
  $('#avatar').textContent=ini;$('#avatarCelular').textContent=ini;
  $('#quem').innerHTML='<b>'+esc(e.conta.nome)+'</b><span>'+esc(e.nome)+'</span>';
  $('#subPainel').textContent=[e.nome,e.wifi.conectado?e.wifi.ip:'',e.ap.ligado?'rede própria ligada':''].filter(Boolean).join(' · ');
  let f='';
  if(e.conta.admin&&e.senhaPadrao)f+='<div class="faixa perigo">A senha da rede própria e a chave entre as placas ainda são as de exemplo. Crie include/segredos.h com valores próprios e grave de novo as 3 placas.</div>';
  if(e.conta.senhaDeFabrica)f+='<div class="faixa aviso">A conta admin ainda usa a senha de fábrica. Troque em '+(e.papel==='PORTEIRO'?'<a href="#contas">Contas</a> → Minha senha':'Contas, na página da portaria')+'.</div>';
  if(e.conflito)f+='<div class="faixa perigo">A placa '+esc(e.conflito)+' também foi gravada como '+esc(e.nome)+'. Cada placa precisa de um papel diferente.</div>';
  if(!e.cfgRede.ssid)f+='<div class="faixa aviso">Wi-Fi não configurado'+(e.conta.admin?': preencha em <a href="#rede">Rede</a>.':'.')+'</div>';
  else if(!e.wifi.conectado)f+='<div class="faixa aviso">Sem conexão com o Wi-Fi "'+esc(e.cfgRede.ssid)+'". A placa continua tentando sozinha.</div>';
  $('#faixas').innerHTML=f;

  $('#pares').innerHTML=e.pares.map(x=>{
    const ok=x.eu||x.online;
    const ip=!x.ip?'-':x.eu?esc(x.ip):'<a href="http://'+esc(x.ip)+'/" target="_blank" rel="noopener">'+esc(x.ip)+'</a>';
    const sit=ok?pill('comunicando','ok'):pill(x.conhecido?'sem comunicação':'não encontrada','perigo');
    return '<tr><td>'+esc(x.nome)+(x.eu?' <span class="mudo">(esta)</span>':'')+'</td><td>'+sit+'</td><td>'+ip+'</td><td>'+(ok&&x.rssi?x.rssi+' dBm':'-')+
      '</td><td>'+esc(x.fw||'-')+'</td><td>'+(ok?tempo(x.up):'-')+'</td></tr>'}).join('');

  $('#listaRegistro').innerHTML=e.registro.length?e.registro.map(ev=>'<div><time>'+esc(quando(ev))+'</time>'+esc(ev.m)+'</div>').join(''):'<div>Nada registrado ainda.</div>';

  const w=e.wifi,c=e.cfgRede;
  $('#redeAtual').innerHTML=
    linha('Wi-Fi',w.conectado?esc(w.ssid)+' · '+w.rssi+' dBm · canal '+w.canal:'desconectado')+
    linha('IP',w.conectado?esc(w.ip)+(c.dhcp?' (automático)':' (fixo)'):'-')+
    linha('Máscara',w.conectado?esc(w.mascara):'-')+
    linha('Gateway',w.conectado?esc(w.gateway):'-')+
    linha('DNS',w.conectado?esc(w.dns):'-')+
    linha('Nome na rede',esc(w.host)+'.local')+
    linha('MAC',esc(w.mac))+
    linha('Rede própria',e.ap.ligado?esc(e.ap.nome)+' · '+esc(e.ap.ip)+' · '+e.ap.clientes+' conectado(s)':'desligada')+
    linha('Grupo',esc(c.grupo));
  if(!redePreenchida&&e.conta.admin)preencherRede(e);

  $('#dadosPlaca').innerHTML=
    linha('Placa',esc(e.nome)+' ('+esc(e.papel)+')')+
    linha('Firmware',esc(e.fw)+' · '+esc(e.compilado))+
    linha('Ligada há',tempo(e.up))+
    linha('Último reinício',esc(e.reinicio))+
    linha('Memória livre',Math.round(e.heap/1024)+' KB')+
    linha('Mensagens recusadas',e.rejeitadas?'<b class="vermelho">'+e.rejeitadas+' (CHAVE_REDE diferente em alguma placa?)</b>':'0');
  $('#envNome').textContent=e.env}

function modoIp(){const f=$('#formRede'),d=f.dhcp.checked;f.querySelectorAll('#ipFixo input').forEach(i=>i.disabled=d)}

// No modo automático, os campos de IP fixo já vêm com o IP atual, para facilitar fixar a placa nele.
function preencherRede(e){
  const f=$('#formRede'),c=e.cfgRede,w=e.wifi,atual=c.dhcp&&w.conectado;
  f.ssid.value=c.ssid;f.dhcp.checked=c.dhcp;
  f.ip.value=atual?w.ip:c.ip;f.mascara.value=atual?w.mascara:c.mascara;f.gateway.value=atual?w.gateway:c.gateway;
  f.dns.value=c.dns;f.grupo.value=c.grupo;
  modoIp();redePreenchida=true}

function aguardarReinicio(novoIp){
  esperando=true;
  const o=$('#offline');o.hidden=false;
  if(novoIp&&novoIp!==location.hostname){
    o.innerHTML='Reiniciando a placa. Ela vai voltar em <a href="http://'+esc(novoIp)+'/">http://'+esc(novoIp)+'/</a>.';
    return}
  o.textContent='Reiniciando a placa. A página recarrega sozinha quando ela voltar.';
  // Depois de reiniciar a sessão acabou: a placa responde 401 e a página volta para o login.
  const tentar=()=>fetch('/api/estado',{cache:'no-store'}).then(r=>{if(r.ok||r.status===401)location.reload();else setTimeout(tentar,2000)}).catch(()=>setTimeout(tentar,2000));
  setTimeout(tentar,5000)}

function mostrarLogin(){
  esperando=false;clearTimeout(timer);
  document.body.classList.remove('logado','admin');
  if(!$('#login').hidden)return;
  $('#login').hidden=false;
  setTimeout(()=>$('#formLogin').usuario.focus(),50)}

// Consulta a placa a cada segundo (300 ms enquanto espera uma resposta). Chamada fora de hora
// (depois de um botão), consulta já: se uma consulta estiver em andamento, faz outra logo depois.
let timer=null,buscando=false,deNovo=false;
async function ciclo(){
  if(esperando)return;
  if(buscando){deNovo=true;return}
  clearTimeout(timer);buscando=true;
  try{
    const r=await fetch('/api/estado',{cache:'no-store'});
    if(r.status===401){buscando=false;deNovo=false;mostrarLogin();return}
    if(!r.ok)throw new Error();
    E=await r.json();falhas=0;$('#offline').hidden=true;$('#login').hidden=true;
    desenharComum(E);desenhar(E)}
  catch(e){if(++falhas>=3)$('#offline').hidden=false}
  buscando=false;
  timer=setTimeout(ciclo,deNovo?0:rapido()?300:1000);deNovo=false}

// Botões fixos
$$('#menu a[data-icone]').forEach(a=>a.insertAdjacentHTML('afterbegin',ic(a.dataset.icone)));
$('#btnSair').innerHTML=ic('sair');$('#btnRecolher').innerHTML=ic('recolher');$('#btnMenu').innerHTML=ic('menu');$('#btnVerSenha').innerHTML=ic('olho');
const iconeTema=()=>{$('#btnTema').innerHTML=ic(document.documentElement.dataset.tema==='claro'?'lua':'sol')};
iconeTema();
$('#btnTema').onclick=()=>{
  const tema=document.documentElement.dataset.tema==='claro'?'escuro':'claro';
  document.documentElement.dataset.tema=tema;
  try{localStorage.setItem('tema',tema)}catch(e){}
  iconeTema()};
try{$('#app').classList.toggle('recolhido',localStorage.getItem('menuRecolhido')==='1')}catch(e){}
$('#btnRecolher').onclick=()=>{const r=$('#app').classList.toggle('recolhido');try{localStorage.setItem('menuRecolhido',r?'1':'0')}catch(e){}};
$('#btnMenu').onclick=()=>document.body.classList.add('menu-aberto');
$('#veu').onclick=()=>document.body.classList.remove('menu-aberto');
$('#btnVerSenha').onclick=()=>{const s=$('#formLogin').senha;s.type=s.type==='password'?'text':'password';s.focus()};

$('#formLogin').onsubmit=async ev=>{
  ev.preventDefault();
  const f=ev.target,erro=$('#loginErro');erro.textContent='';
  try{await api('/api/entrar',new FormData(f));f.senha.value='';redePreenchida=false;opPreenchido=false;ciclo()}
  catch(e){erro.textContent=e.message;f.senha.select()}};
$('#btnSair').onclick=async()=>{try{await api('/api/sair')}catch(e){}location.reload()};
$('#btnReiniciar').onclick=async()=>{
  if(!E||!confirm('Reiniciar '+E.nome+' agora? Durante o reinício (uns 10 s) a porta fica travada.'))return;
  try{const j=await api('/api/reiniciar');aviso(j.msg);aguardarReinicio()}catch(e){aviso(e.message,true)}};

$('#formRede').dhcp.onchange=modoIp;
$('#formRede').onsubmit=async ev=>{
  ev.preventDefault();
  if(!E||!confirm('Salvar a rede e reiniciar '+E.nome+'? Se o Wi-Fi não conectar, a rede própria da placa ('+E.ap.nome+') volta sozinha em 30 s. Se o IP fixo estiver errado, segure o botão BOOT da placa por 10 s e solte.'))return;
  try{const j=await api('/api/rede',new FormData(ev.target));aviso(j.msg);aguardarReinicio(j.novoIp)}
  catch(e){aviso(e.message,true)}};

$('#btnProcurar').onclick=async()=>{
  const b=$('#btnProcurar'),l=$('#listaRedes');
  b.disabled=true;b.textContent='Procurando (a comunicação para por uns 2 s)...';l.innerHTML='';
  try{
    let url='/api/redes?novo=1';
    for(let i=0;i<15;i++){
      const j=await (await fetch(url,{cache:'no-store'})).json();url='/api/redes';
      if(j.redes){
        l.innerHTML=j.redes.length?j.redes.map(x=>'<button type="button" data-ssid="'+esc(x.ssid)+'">'+esc(x.ssid)+' <small>'+x.rssi+' dBm'+(x.aberta?' · sem senha':'')+'</small></button>').join(''):'<div class="dica">Nenhuma rede encontrada.</div>';
        return}
      await new Promise(ok=>setTimeout(ok,1000))}
    aviso('A procura não terminou. Tente de novo.',true)}
  catch(e){aviso('Falha ao procurar redes',true)}
  finally{b.disabled=false;b.textContent='Procurar redes'}};
$('#listaRedes').onclick=ev=>{const b=ev.target.closest('button[data-ssid]');if(!b)return;const f=$('#formRede');f.ssid.value=b.dataset.ssid;f.senha.focus()};

$('#formFirmware').onsubmit=ev=>{
  ev.preventDefault();
  const arq=ev.target.firmware.files[0];
  if(!arq||!E||!confirm('Gravar "'+arq.name+'" em '+E.nome+'? Durante a gravação a placa fica parada (porta travada, buzzers desligados) e no fim reinicia.'))return;
  const x=new XMLHttpRequest(),fd=new FormData(),p=$('#progresso');
  fd.append('firmware',arq,arq.name);p.hidden=false;p.value=0;
  x.upload.onprogress=e=>{if(e.lengthComputable)p.value=100*e.loaded/e.total};
  x.onload=()=>{let j={};try{j=JSON.parse(x.responseText)}catch(e){}
    if(x.status===200&&j.ok){aviso(j.msg);aguardarReinicio()}else{p.hidden=true;aviso(j.erro||('Falhou ('+x.status+')'),true)}};
  x.onerror=()=>{p.hidden=true;aviso('A conexão caiu durante o envio.',true)};
  x.open('POST','/api/atualizar');x.send(fd)};

// Formulário "Funcionamento" (cada página preenche os campos dela em desenhar()).
let opPreenchido=false;
$('#formOp').onsubmit=async ev=>{ev.preventDefault();if(await acao('/api/operacao',new FormData(ev.target)))opPreenchido=false};
mostrarPagina();
)JS";

static const char PAGINA_FIM[] = "\n</script></body></html>\n";
