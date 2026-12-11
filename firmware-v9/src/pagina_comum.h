#pragma once
// Partes da página comuns às 3 placas, no padrão visual dos sites da Wires (o mesmo do Wires Task
// Manager e do Wires-Elevator): menu lateral, as cores e a fonte deles, nos dois temas.
//
// Sem bibliotecas. A fonte Plus Jakarta Sans vem da internet quando o navegador tem internet; sem
// ela (ex.: na rede própria da placa) a página usa a fonte do sistema, sem travar.
//
// Montagem (scripts/paginas.py, na compilação; o servidor de teste monta igual):
//   PAGINA_INICIO + CSS_COMUM + PAGINA_CABECALHO + corpo do papel + SECOES_COMUNS
//   + PAGINA_SCRIPT + JS_COMUM + script do papel + PAGINA_FIM
// São 3 páginas: portaria (pagina_porteiro.h), porta (pagina_porta.h) e configuração inicial
// (pagina_inicial.h, da placa ainda sem papel). O corpo do papel traz a seção painel (e, na
// portaria e nas portas, funcionamento e contas); as outras são comuns. Cada seção é um
// <section data-pagina="..."> e aparece conforme o endereço (#painel, #rede...).
// O script do papel define desenhar(e) e rapido(), e chama ciclo() no fim.
//
// Sem login, a página mostra a tela de login (os dados vêm de /api/estado, que pede login). Com a
// senha de fábrica, mostra só a troca de senha (primeiro acesso): a placa recusa o resto.
// Elementos com a classe "so-admin" só aparecem para o admin (as rotas também conferem).

#include "config.h"

static const char PAGINA_INICIO[] = R"HTML(<!DOCTYPE html>
<html lang="pt-BR"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Interlock</title>
<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Plus+Jakarta+Sans:wght@400;500;600;700&display=swap" media="print" onload="this.media='all'">
<script>try{document.documentElement.dataset.tema=localStorage.getItem('tema')||(matchMedia('(prefers-color-scheme: light)').matches?'claro':'escuro')}catch(e){document.documentElement.dataset.tema='escuro'}</script>
<style>)HTML";

// Blocos do painel: o valor (.bloco b) divide a linha com o ícone, e "Conectado" é o mais largo. O
// tamanho segue a largura do bloco (@container), não a da tela, porque ela muda com o menu, a barra
// de rolagem e o número de colunas. A consulta mede o conteúdo do bloco, 34 px menor que a caixa.
// Até 860 px vale o @media no fim do CSS, que vem depois e tem prioridade.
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
body:not(.admin) .so-admin,body:not(.pode-abrir) .so-abrir,body:not(.pode-bypass) .so-bypass,
body:not(.pode-tempos) .so-tempos,body:not(.pode-reiniciar) .so-reiniciar,body.pode-tempos .so-sem-tempos{display:none!important}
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
.permissoes{display:flex;flex-wrap:wrap;gap:2px 14px}.permissoes label.check{margin-top:6px;font-size:13px}
.faixa{padding:10px 14px;border-radius:10px;margin-bottom:8px;font-size:14px;border:1px solid}
.faixa.aviso{background:var(--ouroFundo);color:var(--ouroTexto);border-color:var(--ouroBorda)}
.faixa.perigo{background:var(--perigoFundo);color:var(--perigo);border-color:var(--perigoBorda)}
.faixa a{color:inherit}
.blocos{display:grid;gap:12px;grid-template-columns:repeat(auto-fit,minmax(170px,1fr));margin-bottom:14px}
.bloco{background:var(--card);border:1px solid var(--borda);border-radius:14px;padding:14px 16px;box-shadow:var(--elev1);min-width:0;position:relative;container-type:inline-size}
.bloco span{display:block;font-size:11px;font-weight:600;letter-spacing:.6px;text-transform:uppercase;color:var(--mudo);padding-right:40px}
.bloco b{display:block;font-size:26px;line-height:34px;font-weight:600;overflow-wrap:anywhere}
.bloco small{display:block;font-size:12px;color:var(--mudo);overflow-wrap:anywhere}
.bloco .caixa-icone{position:absolute;top:12px;right:12px;width:34px;height:34px;border:1px solid var(--borda);border-radius:8px;display:flex;align-items:center;justify-content:center;color:var(--mudo)}
.bloco.ok b{color:var(--ok)}.bloco.perigo b{color:var(--perigo)}.bloco.aviso b{color:var(--ouroTexto)}
@container (max-width:182px){.bloco b{font-size:20px;line-height:28px}}
@container (max-width:150px){.bloco b{font-size:18px}}
.tabela{width:100%;border-collapse:collapse;font-size:13px}
.tabela th{text-align:left;color:var(--mudo);font-weight:500;padding:10px 12px;border-bottom:1px solid var(--borda);white-space:nowrap}
.tabela td{padding:10px 12px;border-bottom:1px solid var(--linha);vertical-align:middle;white-space:nowrap}
.tabela tr:last-child td{border-bottom:0}
.rolagem{overflow-x:auto}
.mono{font-family:ui-monospace,Consolas,monospace;font-size:12.5px}
.registro{font-family:ui-monospace,Consolas,monospace;font-size:12.5px;max-height:560px;overflow:auto}
.registro div{padding:4px 0;border-bottom:1px solid var(--linha)}
.registro time{color:var(--mudo);margin-right:8px}
.chave-impressao{font-family:ui-monospace,Consolas,monospace;letter-spacing:2px}
.login .texto{font-size:13px;color:var(--mudo);margin:0 0 4px;text-align:center}
#primeiro form{max-width:360px}
#primeiro .acoes button{flex:1}
.passo{display:flex;align-items:center;justify-content:space-between;gap:12px;padding:12px 0;border-bottom:1px solid var(--linha)}
.passo:last-child{border-bottom:0}
.passo>div{flex:1;min-width:0}
.passo small{display:block;color:var(--mudo);margin-top:2px;font-size:13px}
.passo button{margin:0}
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

<div id="primeiro" class="login" hidden>
<form class="card" id="formPrimeiro" autocomplete="off">
<img class="logo logo-claro" src="/logo-claro.png?v=)HTML" FW_VERSAO R"HTML(" alt="Wires">
<img class="logo logo-escuro" src="/logo-escuro.png?v=)HTML" FW_VERSAO R"HTML(" alt="Wires">
<h3>Primeiro acesso</h3>
<p class="texto">Esta placa ainda usa a senha de fábrica. Escolha senhas novas para continuar.</p>
<label id="campoAtual">Senha atual (a de fábrica)<input name="atual" type="password" autocomplete="current-password"></label>
<label>Nova senha da página<input name="nova" type="password" minlength="6" maxlength="63" required autocomplete="new-password"></label>
<label>Repita a nova senha<input name="nova2" type="password" minlength="6" maxlength="63" required autocomplete="new-password"></label>
<div id="campoAp">
<label>Nova senha da rede própria<input name="redePropria" type="password" minlength="8" maxlength="63" autocomplete="new-password"></label>
<div class="dica">A rede Wi-Fi que a placa cria quando fica sem o Wi-Fi do prédio (de 8 a 63 caracteres, sem acentos).</div>
</div>
<div class="acoes"><button type="button" class="sec" id="btnSairPrimeiro">Sair</button><button>Salvar senhas</button></div>
<div class="res erro" id="primeiroErro"></div>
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
<div class="cabeca"><div><h1>Registro</h1><p id="subRegistro">Eventos desta placa.</p></div>
<div class="acoes so-admin"><button class="perigo" id="btnLimparRegistro">Apagar o diário</button></div></div>
<div class="card registro" id="listaRegistro"></div>
<div class="acoes"><button class="sec" id="btnMaisRegistro" hidden>Mostrar mais antigos</button></div>
</section>

<section data-pagina="rede" hidden>
<div class="cabeca"><div><h1>Rede</h1><p>Wi-Fi do prédio. A página abre no IP que o roteador der (DHCP) ou no IP fixo salvo aqui.</p></div></div>
<div class="grade topo">
<div class="pilha">
<div class="card"><h3>Agora</h3><div id="redeAtual"></div></div>
<form class="card so-admin" id="formRedePropria" autocomplete="off"><h3>Rede própria da placa</h3>
<div id="redePropriaInfo"></div>
<label>Sua senha (da conta)<input name="atual" type="password" required autocomplete="current-password"></label>
<label>Nova senha da rede própria<input name="senha" type="password" minlength="8" maxlength="63" required autocomplete="new-password"></label>
<div class="dica">A placa liga a rede própria quando fica sem o Wi-Fi do prédio. A senha nova vale na próxima vez que ela ligar.</div>
<button>Trocar a senha</button>
</form>
</div>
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
<div class="acoes"><button class="sec so-reiniciar" id="btnReiniciar">Reiniciar esta placa</button></div></div>
<div class="pilha">
<div class="card"><h3>Placas do sistema</h3><div class="rolagem"><table class="tabela">
<thead><tr><th>Placa</th><th>Situação</th><th>IP</th><th>Sinal</th><th>Firmware</th><th>Ligada há</th></tr></thead>
<tbody id="pares"></tbody></table></div></div>
<div class="grade topo">
<div class="card"><h3>Esta placa</h3><div id="dadosPlaca"></div></div>
<form class="card so-admin" id="formFirmware"><h3>Firmware</h3>
<label>Arquivo do firmware (firmware.bin)<input type="file" name="firmware" accept=".bin" required></label>
<div class="dica">No PC onde o firmware foi compilado, na pasta <span class="mono">%USERPROFILE%\.pio-build\interlock-v9\<span id="envNome"></span></span>.</div>
<progress id="progresso" max="100" value="0" hidden></progress>
<button>Enviar firmware</button>
</form>
</div>
<div class="grade topo so-admin">
<form class="card" id="formPapel"><h3>Papel desta placa</h3>
<label>Esta placa é a<select name="papel" required>
<option value="">Escolha...</option>
<option value="P">Portaria</option>
<option value="A">Porta A</option>
<option value="B">Porta B</option>
</select></label>
<div class="dica">Cada placa do conjunto tem um papel diferente. Ao salvar, a placa reinicia.</div>
<button>Salvar e reiniciar</button>
</form>
<form class="card" id="formChave" autocomplete="off"><h3>Chave do grupo</h3>
<div id="chaveInfo"></div>
<label>Chave nova<input name="chave" type="password" minlength="16" maxlength="64" required autocomplete="off" autocapitalize="none" spellcheck="false"></label>
<div class="dica">A mesma nas 3 placas (de 16 a 64 caracteres, sem espaços nem acentos). Depois de salva, ela não aparece mais: compare a impressão, que tem que ser igual nas 3.</div>
<div class="acoes"><button type="button" class="sec" id="btnGerarChave">Gerar uma chave</button><button>Salvar a chave</button></div>
</form>
<div class="card"><h3>Manutenção</h3>
<div class="dica" style="margin-top:0">O padrão de fábrica apaga o papel, o Wi-Fi, as senhas, a chave do grupo e as contas desta placa. O diário de eventos continua.</div>
<div class="acoes"><button class="sec" id="btnSairModoSeguro" hidden>Sair do modo seguro</button><button class="perigo" id="btnFabrica">Restaurar o padrão de fábrica</button></div>
</div>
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
let E=null,falhas=0,redePreenchida=false,esperando=false,papelPreenchido=false;
let senhaDoLogin='';  // só no primeiro acesso, até trocar a senha: evita pedir a mesma senha duas vezes
let hist=[],histFim=false,histProximo=-1,histCarregando=false;  // diário da flash (seção Registro)
const CODIGO_PAPEL={PORTEIRO:'P',PORTA_A:'A',PORTA_B:'B'};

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
  let r;
  // Sem resposta (Wi-Fi ruim, placa reiniciando): o comando pode ter valido ou não.
  try{r=await fetch(url,{method:'POST',body:new URLSearchParams(dados||{})})}
  catch(e){throw new Error('Sem resposta da placa: confira se o comando valeu antes de repetir.')}
  let j={};try{j=await r.json()}catch(e){}
  if(r.status===401&&url!=='/api/entrar')mostrarLogin();
  if(!r.ok||j.ok!==true)throw new Error(j.erro||(r.ok?'Resposta incompleta da placa: confira se o comando valeu.':'A placa respondeu '+r.status));
  return j}

// Uma seção por página, escolhida pelo endereço (#painel, #rede...).
function mostrarPagina(){
  const s=$$('section[data-pagina]'),h=location.hash.slice(1);
  const p=s.some(x=>x.dataset.pagina===h)?h:'painel';
  s.forEach(x=>x.hidden=x.dataset.pagina!==p);
  $$('#menu a').forEach(a=>a.classList.toggle('ativo',a.getAttribute('href')==='#'+p));
  document.body.classList.remove('menu-aberto');
  if(p==='registro'&&E&&!E.conta.trocarSenha)desenharRegistro(E);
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
  for(const k in e.conta.permissoes)document.body.classList.toggle('pode-'+k,e.conta.permissoes[k]);
  const ini=e.conta.nome.replace(/[^a-z0-9]/gi,'').slice(0,2).toUpperCase();
  $('#avatar').textContent=ini;$('#avatarCelular').textContent=ini;
  $('#quem').innerHTML='<b>'+esc(e.conta.nome)+'</b><span>'+esc(e.nome)+'</span>';
  $('#subPainel').textContent=[e.nome,e.wifi.conectado?e.wifi.ip:'',e.ap.ligado?'rede própria ligada':''].filter(Boolean).join(' · ');
  const s=e.sistema,d=e.diario;
  let f='';
  if(s.modoSeguro)f+='<div class="faixa perigo">Modo seguro: a placa reiniciou com erro '+s.bootsSeguidos+' vezes seguidas. A comunicação com as outras placas está desligada; a página e a gravação de firmware continuam. Veja o <a href="#registro">Registro</a> e, depois de corrigir, saia do modo seguro em <a href="#sistema">Sistema</a>.</div>';
  if(e.papelDefinido&&!e.chave.definida)f+='<div class="faixa perigo">Sem a chave do grupo: esta placa não conversa com as outras. '+(e.conta.admin?'Defina em <a href="#sistema">Sistema</a>.':'Peça ao admin para definir.')+'</div>';
  if(e.conta.admin&&e.ap.senhaDeFabrica)f+='<div class="faixa aviso">A rede própria da placa ainda usa a senha de fábrica. Troque em <a href="#rede">Rede</a>.</div>';
  if(s.firmwarePendente)f+='<div class="faixa aviso">Firmware novo em teste: ele é confirmado depois de 1 minuto funcionando, conversando com outra placa ou com a rede no ar. Se a placa reiniciar antes, ou ficar 5 minutos sem nenhum dos dois, ela volta sozinha para o firmware anterior.</div>';
  if(e.conflito)f+='<div class="faixa perigo">A placa '+esc(e.conflito)+' também está configurada como '+esc(e.nome)+'. Cada placa precisa de um papel diferente.</div>';
  if(!e.cfgRede.ssid)f+='<div class="faixa aviso">Wi-Fi não configurado'+(e.conta.admin?': preencha em <a href="#rede">Rede</a>.':'.')+'</div>';
  else if(!e.wifi.conectado)f+='<div class="faixa aviso">Sem conexão com o Wi-Fi "'+esc(e.cfgRede.ssid)+'". A placa continua tentando sozinha.</div>';
  $('#faixas').innerHTML=f;

  $('#pares').innerHTML=e.pares.map(x=>{
    const ok=x.eu||x.online;
    const ip=!x.ip?'-':x.eu?esc(x.ip):'<a href="http://'+esc(x.ip)+'/" target="_blank" rel="noopener">'+esc(x.ip)+'</a>';
    const sit=ok?pill('comunicando','ok'):pill(x.conhecido?'sem comunicação':'não encontrada','perigo');
    return '<tr><td>'+esc(x.nome)+(x.eu?' <span class="mudo">(esta)</span>':'')+'</td><td>'+sit+'</td><td>'+ip+'</td><td>'+(ok&&x.rssi?x.rssi+' dBm':'-')+
      '</td><td>'+esc(x.fw||'-')+'</td><td>'+(ok?tempo(x.up):'-')+'</td></tr>'}).join('');

  desenharRegistro(e);

  const w=e.wifi,c=e.cfgRede;
  $('#redeAtual').innerHTML=
    linha('Wi-Fi',w.conectado?esc(w.ssid)+' · '+w.rssi+' dBm · canal '+w.canal:'desconectado')+
    linha('ESP-NOW',w.espNow?'ativo · canal '+w.canal:'inativo')+
    linha('IP',w.conectado?esc(w.ip)+(c.dhcp?' (automático)':' (fixo)'):'-')+
    linha('Máscara',w.conectado?esc(w.mascara):'-')+
    linha('Gateway',w.conectado?esc(w.gateway):'-')+
    linha('DNS',w.conectado?esc(w.dns):'-')+
    linha('Nome na rede',esc(w.host)+'.local')+
    linha('MAC',esc(w.mac))+
    linha('Rede própria',e.ap.ligado?esc(e.ap.nome)+' · '+esc(e.ap.ip)+' · '+e.ap.clientes+' conectado(s)':'desligada')+
    linha('Grupo',esc(c.grupo));
  if(!redePreenchida&&e.conta.admin)preencherRede(e);
  $('#redePropriaInfo').innerHTML=linha('Nome',esc(e.ap.nome))+linha('Senha',e.ap.senhaDeFabrica?'<b class="vermelho">a de fábrica</b>':'própria');

  const kb=n=>Math.round(n/1024)+' KB';
  $('#dadosPlaca').innerHTML=
    linha('Placa',esc(e.nome)+(e.papel?' ('+esc(e.papel)+')':''))+
    linha('Modelo',esc(e.placa))+
    linha('Firmware',esc(e.fw)+' · '+esc(e.carimbo))+
    linha('Ligada há',tempo(e.up)+' · boot nº '+e.boot)+
    linha('Último reinício',esc(e.reinicio)+(s.bootsSeguidos?' · <b class="vermelho">'+s.bootsSeguidos+' com erro seguidos</b>':''))+
    linha('Memória livre',kb(s.heapLivre)+' · mínimo '+kb(s.heapMinimo)+' · maior bloco '+kb(s.maiorBloco))+
    linha('Diário na flash',d.pronto?'guarda os últimos '+d.capacidade+' eventos'+(d.perdidos?' · <b class="vermelho">'+d.perdidos+' perdidos</b>':''):'<b class="vermelho">indisponível</b>')+
    linha('Chave do grupo',e.chave.definida?'impressão <span class="chave-impressao">'+esc(e.chave.impressao)+'</span>':'<b class="vermelho">não definida</b>')+
    linha('Mensagens recusadas',e.rejeitadas?'<b class="vermelho">'+e.rejeitadas+' (chave do grupo diferente em alguma placa?)</b>':'0');
  $('#envNome').textContent=e.perfil;
  $('#chaveInfo').innerHTML=linha('Agora',e.chave.definida?'impressão <span class="chave-impressao">'+esc(e.chave.impressao)+'</span>':'<b class="vermelho">não definida</b>');
  if(!papelPreenchido&&e.conta.admin){$('#formPapel').papel.value=e.papelDefinido?CODIGO_PAPEL[e.papel]:'';papelPreenchido=true}
  $('#btnSairModoSeguro').hidden=!s.modoSeguro}

// Registro: o diário da flash, que continua depois de reiniciar. Sem ele, os eventos da memória.
const vezes=ev=>ev.rep>0?' <span class="mudo">('+(ev.rep+1)+'×)</span>':'';
function quandoHist(ev){
  if(ev.horaReal)return new Date(ev.t*1000).toLocaleString('pt-BR',{day:'2-digit',month:'2-digit',hour:'2-digit',minute:'2-digit',second:'2-digit'});
  return 'boot '+ev.boot+', '+tempo(ev.t)+' após ligar'}
function desenharRegistro(e){
  const d=e.diario;
  $('#subRegistro').textContent=d.pronto?'Eventos guardados na flash: continuam depois de reiniciar ou faltar energia.'+(d.falhou?' A última gravação falhou; a placa tenta de novo em 1 minuto.':''):
    'O diário da flash não está funcionando: estes são os eventos da memória, que somem ao reiniciar.';
  $('#btnLimparRegistro').hidden=!d.pronto;
  if(!d.pronto){
    $('#btnMaisRegistro').hidden=true;
    $('#listaRegistro').innerHTML=e.registro.length?e.registro.map(ev=>'<div><time>'+esc(quando(ev))+'</time>'+esc(ev.m)+vezes(ev)+'</div>').join(''):'<div>Nada registrado ainda.</div>';
    return}
  if(!$('section[data-pagina="registro"]').hidden&&d.proximo!==histProximo&&!histCarregando)carregarHistorico(false)}
// Sem "mais": busca os 25 mais novos e junta com os antigos já carregados.
// Como a consulta do estado: desiste em 5 s (uma conexão presa pararia o Registro de vez). O "próximo" é o de
// quando o pedido saiu: um estado que chegue no meio não marca como lidos eventos que esta lista não trouxe.
async function carregarHistorico(mais){
  histCarregando=true;
  const proximo=E?E.diario.proximo:-1;
  const ac=window.AbortController?new AbortController():null,prazo=ac?setTimeout(()=>ac.abort(),5000):0;
  try{
    const antes=mais&&hist.length?hist[hist.length-1].seq:0;
    const r=await fetch('/api/registro'+(antes?'?antes='+antes:''),{cache:'no-store',signal:ac?ac.signal:undefined});
    if(r.status===401){mostrarLogin();return}
    if(!r.ok)throw new Error();
    const ev=(await r.json()).eventos||[];
    if(mais){hist=hist.concat(ev);histFim=ev.length<25}
    else{
      const menor=ev.length?ev[ev.length-1].seq:0,velhos=hist.filter(x=>x.seq<menor);
      if(!velhos.length)histFim=ev.length<25;
      hist=ev.concat(velhos);histProximo=proximo}
    $('#listaRegistro').innerHTML=hist.length?hist.map(x=>'<div><time>'+esc(quandoHist(x))+'</time>'+esc(x.m)+vezes(x)+'</div>').join(''):'<div>Nada registrado ainda.</div>';
    $('#btnMaisRegistro').hidden=histFim}
  catch(e){}
  finally{clearTimeout(prazo);histCarregando=false}}

// Primeiro acesso: o admin com a senha de fábrica só vê esta tela até trocar.
function mostrarPrimeiro(e){
  document.body.classList.remove('logado','admin');
  const p=$('#primeiro'),f=$('#formPrimeiro');
  $('#campoAtual').hidden=!!senhaDoLogin;f.atual.required=!senhaDoLogin;
  $('#campoAp').hidden=!e.ap.senhaDeFabrica;f.redePropria.required=e.ap.senhaDeFabrica;
  if(!p.hidden)return;
  p.hidden=false;
  setTimeout(()=>(senhaDoLogin?f.nova:f.atual).focus(),50)}

function modoIp(){const f=$('#formRede'),d=f.dhcp.checked;f.querySelectorAll('#ipFixo input').forEach(i=>i.disabled=d)}

// No modo automático, os campos de IP fixo já vêm com o IP atual, para facilitar fixar a placa nele.
function preencherRede(e){
  const f=$('#formRede'),c=e.cfgRede,w=e.wifi,atual=c.dhcp&&w.conectado;
  f.ssid.value=c.ssid;f.dhcp.checked=c.dhcp;
  f.ip.value=atual?w.ip:c.ip;f.mascara.value=atual?w.mascara:c.mascara;f.gateway.value=atual?w.gateway:c.gateway;
  f.dns.value=c.dns;f.grupo.value=c.grupo;
  modoIp();redePreenchida=true}

// Estado da placa. Sem resposta em 5 s, desiste: sem limite, uma consulta perdida (a placa reiniciou,
// o Wi-Fi caiu no meio) pararia a página de vez. Navegador sem AbortController (antes de 2018) espera.
function consultar(){
  const ac=window.AbortController?new AbortController():null;
  if(ac)setTimeout(()=>ac.abort(),5000);
  return fetch('/api/estado',{cache:'no-store',signal:ac?ac.signal:undefined})}

function aguardarReinicio(novoIp){
  esperando=true;
  const o=$('#offline');o.hidden=false;
  if(novoIp&&novoIp!==location.hostname){
    o.innerHTML='Reiniciando a placa. Ela vai voltar em <a href="http://'+esc(novoIp)+'/">http://'+esc(novoIp)+'/</a>.';
    return}
  o.textContent='Reiniciando a placa. A página recarrega sozinha quando ela voltar.';
  // Depois de reiniciar a sessão acabou: a placa responde 401 e a página volta para o login. Enquanto
  // responde com a sessão, ainda não reiniciou (espera ESPERA_REINICIO_MS, ou a porta travar).
  const tentar=()=>consultar().then(r=>{if(r.status===401)location.reload();else setTimeout(tentar,2000)}).catch(()=>setTimeout(tentar,2000));
  setTimeout(tentar,5000)}

function mostrarLogin(){
  esperando=false;clearTimeout(timer);senhaDoLogin='';
  $('#primeiro').hidden=true;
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
    const r=await consultar();
    if(esperando){buscando=false;return}  // um reinício começou enquanto esta consulta andava
    if(r.status===401){buscando=false;deNovo=false;mostrarLogin();return}
    if(!r.ok)throw new Error();
    const novo=await r.json();
    if(esperando){buscando=false;return}
    E=novo;falhas=0;$('#offline').hidden=true;$('#login').hidden=true;
    if(E.conta.trocarSenha){buscando=false;deNovo=false;mostrarPrimeiro(E);return}
    $('#primeiro').hidden=true;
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
  try{
    const j=await api('/api/entrar',new FormData(f));
    senhaDoLogin=j.trocarSenha?f.senha.value:'';f.senha.value='';
    redePreenchida=false;opPreenchido=false;opSujo=false;papelPreenchido=false;ciclo()}
  catch(e){erro.textContent=e.message;f.senha.select()}};
$('#btnSair').onclick=async()=>{try{await api('/api/sair')}catch(e){}location.reload()};
$('#btnReiniciar').onclick=async()=>{
  if(!E||!confirm('Reiniciar '+E.nome+' agora? Leva uns 20 s, e nesse tempo ela fica sem comunicação: '+(E.papel==='PORTEIRO'?'as portas decidem entre elas, sem os botões e a página da portaria.':'esta porta fica travada e, com a regra "bloquear", a outra também não abre. Com a porta aberta, o reinício espera ela fechar.')))return;
  try{const j=await api('/api/reiniciar');aviso(j.msg);aguardarReinicio()}catch(e){aviso(e.message,true)}};

$('#formRede').dhcp.onchange=modoIp;
$('#formRede').onsubmit=async ev=>{
  ev.preventDefault();
  if(!E||!confirm('Salvar a rede e reiniciar '+E.nome+'? Se o Wi-Fi não conectar, a rede própria da placa ('+E.ap.nome+') volta sozinha em 30 s. Se o IP fixo estiver errado, segure o botão BOOT da placa por 10 s e solte. Com IP automático, o endereço pode mudar: procure a placa na lista do roteador.'))return;
  try{const j=await api('/api/rede',new FormData(ev.target));aviso(j.msg);aguardarReinicio(j.novoIp)}
  catch(e){aviso(e.message,true)}};

$('#btnProcurar').onclick=async()=>{
  const b=$('#btnProcurar'),l=$('#listaRedes');
  b.disabled=true;b.textContent='Procurando (a comunicação para por uns 2 s)...';l.innerHTML='';
  try{
    let url='/api/redes?novo=1';
    for(let i=0;i<15;i++){
      const r=await fetch(url,{cache:'no-store'});
      if(r.status===401){mostrarLogin();return}
      const j=await r.json();url='/api/redes';
      if(j.erro){aviso(j.erro,true);return}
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
  if(!arq||!E||!confirm('Gravar "'+arq.name+'" em '+E.nome+'? A placa continua funcionando durante a gravação e reinicia no fim, com a porta travada.'))return;
  const x=new XMLHttpRequest(),fd=new FormData(),p=$('#progresso');
  fd.append('firmware',arq,arq.name);p.hidden=false;p.value=0;
  x.upload.onprogress=e=>{if(e.lengthComputable)p.value=100*e.loaded/e.total};
  x.onload=()=>{let j={};try{j=JSON.parse(x.responseText)}catch(e){}
    if(x.status===200&&j.ok){aviso(j.msg);aguardarReinicio()}else{p.hidden=true;aviso(j.erro||('Falhou ('+x.status+')'),true)}};
  x.onerror=()=>{p.hidden=true;aviso('A conexão caiu durante o envio.',true)};
  x.open('POST','/api/atualizar');x.send(fd)};

$('#formPrimeiro').onsubmit=async ev=>{
  ev.preventDefault();
  const f=ev.target,erro=$('#primeiroErro');erro.textContent='';
  if(f.nova.value!==f.nova2.value){erro.textContent='As duas senhas novas não são iguais.';f.nova2.select();return}
  const dados={atual:senhaDoLogin||f.atual.value,nova:f.nova.value};
  if(!$('#campoAp').hidden)dados.redePropria=f.redePropria.value;
  try{const j=await api('/api/minha-senha',dados);senhaDoLogin='';f.reset();$('#primeiro').hidden=true;aviso(j.msg);ciclo()}
  catch(e){erro.textContent=e.message}};
$('#btnSairPrimeiro').onclick=$('#btnSair').onclick;

$('#formRedePropria').onsubmit=async ev=>{ev.preventDefault();if(await acao('/api/rede-propria',new FormData(ev.target)))ev.target.reset()};

$('#formPapel').onsubmit=async ev=>{
  ev.preventDefault();
  const f=ev.target,nome=f.papel.options[f.papel.selectedIndex].text;
  if(!E)return;
  if(E.papelDefinido&&CODIGO_PAPEL[E.papel]===f.papel.value)return aviso('Esta placa já é a '+nome+'.');
  if(!confirm('Esta placa vai virar a '+nome+' e reiniciar. Nenhuma outra placa do conjunto pode ser a '+nome+'. Continuar?'))return;
  try{const j=await api('/api/papel',new FormData(f));aviso(j.msg);aguardarReinicio()}catch(e){aviso(e.message,true)}};

// A chave gerada aparece no campo para copiar e usar nas outras placas.
$('#btnGerarChave').onclick=()=>{
  const b=new Uint8Array(16),c=$('#formChave').chave;crypto.getRandomValues(b);
  c.value=[...b].map(x=>x.toString(16).padStart(2,'0')).join('');c.type='text';c.select();
  aviso('Chave gerada. Copie e use a mesma nas outras 2 placas.')};
$('#formChave').onsubmit=async ev=>{
  ev.preventDefault();
  const f=ev.target;
  if(!E||!confirm(E.papelDefinido?'Salvar a chave e reiniciar '+E.nome+'? Até as 3 placas terem a mesma chave, elas não conversam entre si.':'Salvar a chave do grupo?'))return;
  try{const j=await api('/api/chave',new FormData(f));aviso(j.msg);f.reset();f.chave.type='password';if(E.papelDefinido)aguardarReinicio();else ciclo()}
  catch(e){aviso(e.message,true)}};

$('#btnSairModoSeguro').onclick=async()=>{
  try{const j=await api('/api/modo-seguro/sair');aviso(j.msg);aguardarReinicio()}catch(e){aviso(e.message,true)}};
$('#btnFabrica').onclick=async()=>{
  if(!E||!confirm('Restaurar o padrão de fábrica de '+E.nome+'? Apaga o papel, o Wi-Fi, as senhas, a chave do grupo e as contas desta placa.'))return;
  if(!confirm('Tem certeza? Depois disso, a página só abre pela rede própria da placa, com a senha de fábrica.'))return;
  try{
    const j=await api('/api/fabrica');aviso(j.msg);
    esperando=true;clearTimeout(timer);
    const o=$('#offline');o.hidden=false;
    o.textContent='A placa está reiniciando como nova. Conecte-se à rede Wi-Fi "Interlock-'+E.wifi.mac.split(':').slice(4).join('').toUpperCase()+'" (senha de fábrica) e abra http://192.168.4.1/.'}
  catch(e){aviso(e.message,true)}};

$('#btnLimparRegistro').onclick=async()=>{
  if(!confirm('Apagar todos os eventos guardados no diário desta placa?'))return;
  if(await acao('/api/registro/limpar')){hist=[];histProximo=-1;histFim=false}};
$('#btnMaisRegistro').onclick=()=>carregarHistorico(true);

// Formulário "Funcionamento" (cada página preenche os campos dela em desenhar()). A página da
// placa sem papel não tem.
// opVisto: o último valor visto na placa; se ele mudar (outra sessão), preenche de novo,
// a não ser que a pessoa já tenha mexido nele (opSujo): aí vale o que ela salvar.
let opPreenchido=false,opVisto='',opSujo=false;
if($('#formOp')){
  $('#formOp').oninput=()=>{opSujo=true};
  $('#formOp').onsubmit=async ev=>{
    ev.preventDefault();
    const sc=ev.target.semComunicacao;
    if(sc&&sc.value==='1'&&opVisto==='0'&&!confirm('Com "liberar", uma porta sem comunicação deixa de segurar a outra: as duas podem abrir juntas. Continuar?'))return;
    if(await acao('/api/operacao',new FormData(ev.target))){opPreenchido=false;opSujo=false}}}
mostrarPagina();
)JS";

static const char PAGINA_FIM[] = "\n</script></body></html>\n";
