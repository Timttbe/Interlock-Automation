// Servidor de teste das páginas, para ver e demonstrar o sistema sem nenhuma placa:
//   8471 = portaria, 8472 = porta A, 8473 = porta B
// As páginas são as montadas por montar.js a partir dos .h do firmware. A API responde como o
// firmware, com as mesmas regras do intertravamento: as portas liberam, contam o tempo e travam.
// O que na vida real é físico (alguém abrir a porta, o facial, a chave do bypass, uma placa
// desligada) vem do quadro "Simulação" no menu lateral, que só existe neste servidor.
// Contas de teste: admin / interlock123 (admin) e joao / 123456 (usuário).
// Uso (na pasta do projeto):  node simulador/paginas/servidor.js
const http = require('http');
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
require('./montar.js');  // páginas sempre iguais aos .h do firmware

const FW = fs.readFileSync(path.join(__dirname, '..', '..', 'include', 'config.h'), 'utf8').match(/#define FW_VERSAO "([^"]+)"/)[1];
const BASE = Number(process.env.PORT) || 8471;  // a portaria; as portas ficam nas duas seguintes
const inicio = Date.now();
const seg = () => Math.floor((Date.now() - inicio) / 1000);

const registro = [];
const reg = m => {
  registro.unshift({hora: Math.floor(Date.now() / 1000), m, t: Date.now()});
  registro.length = Math.min(registro.length, 40);
};

// ===== As 3 placas =====

const rede = () => ({ssid: 'Condominio', dhcp: true, ip: '', mascara: '', gateway: '', dns: '', grupo: 1});
const PLACAS = {
  portaria: {papel: 'PORTEIRO', nome: 'Portaria', env: 'porteiro', ip: '192.168.0.50', host: 'interlock-portaria',
             ap: 'Interlock-Portaria', mac: '24:6F:28:AA:BB:01', rssi: -58, portaHttp: BASE, cfgRede: rede()},
  A: {papel: 'PORTA_A', nome: 'Porta A', env: 'porta_a', ip: '192.168.0.51', host: 'interlock-porta-a',
      ap: 'Interlock-PortaA', mac: '24:6F:28:AA:BB:02', rssi: -61, portaHttp: BASE + 1, cfgRede: rede()},
  B: {papel: 'PORTA_B', nome: 'Porta B', env: 'porta_b', ip: '192.168.0.52', host: 'interlock-porta-b',
      ap: 'Interlock-PortaB', mac: '24:6F:28:AA:BB:03', rssi: -64, portaHttp: BASE + 2, cfgRede: rede()},
};

const novaPorta = () => ({
  comunicando: true, liberadaAte: 0, comBypass: false, origem: 'facial', abriuNaLiberacao: false,
  aberta: false, sensorEm: Date.now(), contSensor: 0, facialEm: Date.now(), contFacial: 0,
  alarme: false, pedidoAte: 0, resultado: null,
  cfg: {tempoAbertura: 5, tempoAlarme: 60, liberarSemComunicacao: true},
});
const portas = {A: novaPorta(), B: novaPorta()};
const portaria = {chave: false, chaveEm: Date.now(), contChave: 0, virtual: false, liberarSemComunicacao: true};
const bypass = () => portaria.chave || portaria.virtual;

const contas = {admin: {senha: 'interlock123', admin: true}, joao: {senha: '123456', admin: false}};
const sessoes = {};  // token -> nome
function contaDoPedido(req) {
  const m = /(?:^|;\s*)sessao=([0-9a-f]+)/.exec(req.headers.cookie || '');
  const nome = m && sessoes[m[1]];
  return nome && contas[nome] ? {nome, admin: contas[nome].admin} : null;
}

// Logo: os mesmos PNG embutidos no firmware (src/logo.h)
const logoH = fs.readFileSync(path.join(__dirname, '..', '..', 'src', 'logo.h'), 'utf8');
const logo = nome => Buffer.from(logoH.match(new RegExp(nome + '\\[\\] = \\{([^}]*)\\}'))[1].split(',').map(s => s.trim()).filter(Boolean).map(s => parseInt(s, 16)));
const LOGOS = {'/logo-claro.png': logo('LOGO_CLARO'), '/logo-escuro.png': logo('LOGO_ESCURO')};

reg(`Portaria ligou. Firmware ${FW}. Último reinício: ligou na energia`);
reg('Porta A encontrada na rede (192.168.0.51)');
reg('Porta B encontrada na rede (192.168.0.52)');

// ===== As regras do firmware =====

// Mesma ordem de avaliar() em porteiro.cpp e de decidirAbertura() em intertravamento.cpp.
function avaliar(L) {
  if (!portas[L].comunicando) return {ok: false, motivo: 'a porta está sem comunicação'};
  const outra = portas[L === 'A' ? 'B' : 'A'];
  if (bypass()) return {ok: true, motivo: 'liberada pelo bypass', permissao: 'pode abrir (bypass)', comBypass: true};
  if (!outra.comunicando) {
    return portaria.liberarSemComunicacao
      ? {ok: true, motivo: 'liberada sem notícia da outra porta', permissao: 'pode abrir (outra porta sem comunicação)'}
      : {ok: false, motivo: 'sem notícia da outra porta (regra: bloquear)'};
  }
  if (outra.liberadaAte) return {ok: false, motivo: 'a outra porta está destravada'};
  if (outra.aberta) return {ok: false, motivo: 'a outra porta está aberta'};
  return {ok: true, motivo: 'liberada', permissao: 'pode abrir'};
}

function travar(L, motivo) {
  portas[L].liberadaAte = 0;
  reg(`Porta ${L} travada: ${motivo}`);
}

function abrir(L, origem) {
  const p = portas[L], a = avaliar(L);
  const r = {liberou: a.ok, aguardando: a.ok, motivo: a.motivo, origem, t: Date.now()};
  p.resultado = r;
  if (!a.ok) {
    reg(`Porta ${L}: abertura negada (${origem}): ${a.motivo}`);
    return a;
  }
  const renovacao = p.liberadaAte > 0;
  p.liberadaAte = Date.now() + p.cfg.tempoAbertura * 1000;
  p.comBypass = !!a.comBypass;
  p.origem = origem;
  p.abriuNaLiberacao = p.aberta;  // se já estava aberta, trava assim que fechar
  reg(`Porta ${L} ${renovacao ? 'teve a liberação renovada' : 'liberada'} (${origem}${a.comBypass ? ', bypass' : ''})`);
  setTimeout(() => (r.aguardando = false), 150);  // a porta confirma
  return a;
}

// O sensor da porta: alguém abriu ou fechou.
function moverPorta(L) {
  const p = portas[L];
  p.aberta = !p.aberta;
  p.sensorEm = Date.now();
  p.contSensor++;
  if (p.aberta) {
    if (p.liberadaAte) p.abriuNaLiberacao = true;
    else reg(`Porta ${L} abriu sem estar liberada (forçada, ou eletroímã sem força?)`);
  } else if (p.liberadaAte && p.abriuNaLiberacao) {
    travar(L, 'a porta abriu e fechou');  // TRAVAR_AO_FECHAR
  }
}

function acaoSimulada(acao, L) {
  const p = portas[L];
  if (acao === 'chave') {
    portaria.chave = !portaria.chave;
    portaria.chaveEm = Date.now();
    portaria.contChave++;
    reg('Chave do bypass ' + (portaria.chave ? 'LIGADA' : 'desligada'));
  } else if (!p) {
    return;
  } else if (acao === 'placa') {
    p.comunicando = !p.comunicando;
    if (p.comunicando) {
      reg(`Porta ${L} voltou a comunicar (${PLACAS[L].ip})`);
    } else {
      p.liberadaAte = 0;  // placa desligada: o relé desliga e a porta trava
      reg(`Porta ${L} sem comunicação`);
    }
  } else if (!p.comunicando) {
    return;  // placa desligada: nem sensor nem facial chegam a lugar nenhum
  } else if (acao === 'sensor') {
    moverPorta(L);
  } else if (acao === 'facial') {
    p.facialEm = Date.now();
    p.contFacial++;
    abrir(L, 'facial');
  }
}

// O que acontece com o tempo: fim da liberação, alarme de porta aberta.
setInterval(() => {
  const agora = Date.now();
  for (const L of ['A', 'B']) {
    const p = portas[L];
    if (p.liberadaAte && agora >= p.liberadaAte) travar(L, 'tempo de abertura acabou');
    const alarme = p.aberta && agora - p.sensorEm >= p.cfg.tempoAlarme * 1000;
    if (alarme && !p.alarme) reg(`ALARME: Porta ${L} aberta há muito tempo (buzzer ligado)`);
    if (!alarme && p.alarme) reg(`Porta ${L} fechada: alarme encerrado`);
    p.alarme = alarme;
  }
}, 100);

// ===== O JSON de /api/estado =====

const haS = t => Math.floor((Date.now() - t) / 1000);
const entrada = (nome, pino, ativa, textoAtiva, textoInativa, desde, cont) =>
  ({nome, pino, ativa, textoAtiva, textoInativa, ha: haS(desde), cont, travada: false});
const saida = (nome, pino, ativa, textoAtiva, textoInativa) => ({nome, pino, ativa, textoAtiva, textoInativa});

function comum(placa, conta) {
  const lista = Object.entries(contas).map(([n, c]) => ({nome: n, admin: c.admin}));
  const ligada = k => !portas[k] || portas[k].comunicando;
  return {
    conta: {nome: conta.nome, admin: conta.admin, senhaDeFabrica: false},
    contas: placa.papel === 'PORTEIRO'
      ? {daPortaria: false, total: lista.length, max: 10, ...(conta.admin ? {lista} : {})}
      : {daPortaria: true, total: lista.length, max: 10, atualizada: true, portariaConhecida: true, ...(conta.admin ? {lista} : {})},
    papel: placa.papel, nome: placa.nome, env: placa.env, fw: FW, compilado: 'Nov 04 2026 20:14:00', up: seg() + 3600,
    reinicio: 'ligou na energia', heap: 210000, senhaPadrao: false, conflito: '', rejeitadas: 0,
    wifi: {conectado: true, ssid: placa.cfgRede.ssid, ip: placa.ip, mascara: '255.255.255.0', gateway: '192.168.0.1',
           dns: '192.168.0.1', rssi: placa.rssi, canal: 6, mac: placa.mac, host: placa.host},
    ap: {ligado: false, nome: placa.ap, ip: '192.168.4.1', clientes: 0},
    cfgRede: placa.cfgRede,
    pares: Object.entries(PLACAS).map(([k, x]) => ({
      nome: x.nome, eu: x === placa, online: ligada(k), conhecido: true, ip: x.ip,
      rssi: ligada(k) ? x.rssi : 0, fw: FW, up: ligada(k) ? seg() + 3600 : 0})),
    registro: registro.map(e => ({ha: haS(e.t), hora: e.hora, m: e.m})),
  };
}

function estadoPorta(L) {
  const p = portas[L], agora = Date.now();
  return {liberada: p.liberadaAte > agora, restante: Math.max(0, p.liberadaAte - agora), aberta: p.aberta,
          abertaHa: p.aberta ? haS(p.sensorEm) : 0, alarme: p.alarme, origem: p.origem, comBypass: p.comBypass};
}

function jsonPortaria(conta) {
  const e = comum(PLACAS.portaria, conta);
  const lista = ['A', 'B'].map(L => {
    const p = portas[L], a = avaliar(L), r = p.resultado;
    return {letra: L, nome: PLACAS[L].nome, comunicando: p.comunicando, ...estadoPorta(L), modo: 'C',
            buzzer: p.comunicando && p.alarme, podeAbrir: a.ok, permissao: a.ok ? a.permissao : a.motivo,
            resultado: r ? {aguardando: r.aguardando, liberou: r.liberou, motivo: r.motivo, origem: r.origem, ha: haS(r.t)} : null};
  });
  e.portaria = {
    bypass: bypass(), chave: portaria.chave, virtual: portaria.virtual, portas: lista,
    entradas: [
      entrada('Botão da porta A', 32, false, 'apertado', 'solto', inicio, 0),
      entrada('Botão da porta B', 33, false, 'apertado', 'solto', inicio, 0),
      entrada('Chave do bypass', 25, portaria.chave, 'ligada', 'desligada', portaria.chaveEm, portaria.contChave),
    ],
    saidas: [
      saida('Buzzer da porta A', 26, lista[0].buzzer, 'tocando', 'desligado'),
      saida('Buzzer da porta B', 27, lista[1].buzzer, 'tocando', 'desligado'),
    ],
    cfg: {liberarSemComunicacao: portaria.liberarSemComunicacao},
  };
  return e;
}

function jsonPorta(conta, L) {
  const O = L === 'A' ? 'B' : 'A', p = portas[L], s = estadoPorta(L), o = estadoPorta(O), r = p.resultado;
  const e = comum(PLACAS[L], conta);
  e.porta = {
    ...s, sinaleira: s.liberada, modo: 'C', pedido: p.pedidoAte > Date.now(), portaria: true, bypass: bypass(),
    outra: {nome: PLACAS[O].nome, comunicando: portas[O].comunicando, liberada: o.liberada, aberta: o.aberta},
    resultado: r ? {liberou: r.liberou, motivo: r.motivo, origem: r.origem, decidiu: 'pela portaria', ha: haS(r.t)} : null,
    entradas: [
      entrada('Sensor da porta', 32, p.aberta, 'aberta', 'fechada', p.sensorEm, p.contSensor),
      entrada('Facial', 33, false, 'acionado', 'em repouso', p.facialEm, p.contFacial),
      entrada('Botão', 25, false, 'apertado', 'solto', inicio, 0),
    ],
    saidas: [
      saida('Relé do eletroímã', 26, s.liberada, 'ligado (ímã solto)', 'desligado (ímã travando)'),
      saida('Relé da sinaleira', 27, s.liberada, 'ligado (acesa)', 'desligado (apagada)'),
    ],
    cfg: p.cfg,
  };
  return e;
}

// ===== O quadro "Simulação" (entra só nas páginas deste servidor, no menu lateral) =====

const PAINEL = `
<style>
#sim{margin:auto 0 0;padding:10px;border:1px dashed var(--ouroBorda);border-radius:12px;font-size:12px}
#sim+.lateral-pe{margin-top:0}
#sim strong{display:block;color:var(--ouroTexto);font-size:11px;font-weight:600;letter-spacing:.6px;text-transform:uppercase}
#sim p{margin:8px 0 4px;color:var(--mudo)}
#sim .par{display:grid;grid-template-columns:1fr 1fr;gap:6px}
#sim button{margin:0;width:100%;height:28px;padding:0 6px;font-size:12px}
#sim button[aria-pressed=true]{background:var(--ativo);border-color:var(--ouroBorda);color:var(--ouroTexto)}
#sim .uma{grid-column:1/3}
#sim nav{display:flex;flex-wrap:wrap;gap:4px 10px}
@media (min-width:861px){.app.recolhido #sim{display:none}}
</style>
<script>
(()=>{
const par=(acao)=>'<div class="par"><button class="sec" data-acao="'+acao+'" data-alvo="A">Porta A</button><button class="sec" data-acao="'+acao+'" data-alvo="B">Porta B</button></div>';
document.querySelector('.lateral-pe').insertAdjacentHTML('beforebegin','<div id="sim"><strong>Simulação</strong>'+
  '<p>Pessoa na porta</p>'+par('sensor')+'<p>Leitor facial</p>'+par('facial')+'<p>Placa desligada</p>'+par('placa')+
  '<p>Chave do bypass</p><div class="par"><button class="sec uma" data-acao="chave">Ligar a chave</button></div>'+
  '<p>Ver a página de</p><nav id="simPaginas"></nav></div>');
const sim=document.querySelector('#sim'),botao=(a,L)=>sim.querySelector('[data-acao='+a+'][data-alvo='+L+']');
let ips={};
async function atualizar(){
  try{
    const s=await (await fetch('/sim',{cache:'no-store'})).json();
    ips=s.ips;
    for(const L of ['A','B']){
      botao('sensor',L).setAttribute('aria-pressed',s.aberta[L]);
      botao('sensor',L).textContent=(s.aberta[L]?'Fechar ':'Empurrar ')+L;
      botao('placa',L).setAttribute('aria-pressed',!s.comunicando[L]);
      botao('placa',L).textContent=(s.comunicando[L]?'Desligar ':'Ligar ')+L}
    const c=sim.querySelector('[data-acao=chave]');
    c.setAttribute('aria-pressed',s.chave);c.textContent=s.chave?'Desligar a chave':'Ligar a chave';
    const nav=sim.querySelector('#simPaginas');
    if(!nav.children.length)nav.innerHTML=s.paginas.map(x=>'<a href="http://'+location.hostname+':'+x.porta+'/">'+x.nome+'</a>').join('')}
  catch(e){}}
sim.onclick=async ev=>{
  const b=ev.target.closest('button');if(!b)return;
  await fetch('/sim',{method:'POST',body:new URLSearchParams({acao:b.dataset.acao,porta:b.dataset.alvo||''})});
  atualizar();ciclo()};
// Os IPs da lista de placas são os das placas de verdade: aqui, levam às páginas deste servidor.
document.querySelector('#pares').addEventListener('click',ev=>{
  const a=ev.target.closest('a');if(!a||!ips[a.textContent])return;
  ev.preventDefault();window.open('http://'+location.hostname+':'+ips[a.textContent]+'/','_blank')});
setInterval(atualizar,1000);atualizar();
})();
</script>
`;

// ===== O servidor =====

function corpo(req) {
  return new Promise(ok => {
    let d = '';
    req.on('data', c => (d += c));
    req.on('end', () => ok(new URLSearchParams(d)));
  });
}

// L: a porta desta página (null = portaria).
function servir(portaHttp, pagina, json, L) {
  const placa = PLACAS[L || 'portaria'];
  http.createServer(async (req, res) => {
    const url = req.url.split('?')[0];
    const enviar = (codigo, obj) => {
      res.writeHead(codigo, {'Content-Type': 'application/json', 'Cache-Control': 'no-store'});
      res.end(JSON.stringify(obj));
    };
    if (url === '/') {
      res.writeHead(200, {'Content-Type': 'text/html; charset=utf-8', 'Cache-Control': 'no-store'});
      return res.end(fs.readFileSync(path.join(__dirname, pagina), 'utf8').replace('</body>', () => PAINEL + '</body>'));
    }
    if (LOGOS[url]) {
      res.writeHead(200, {'Content-Type': 'image/png'});
      return res.end(LOGOS[url]);
    }
    if (url === '/sim') {
      if (req.method === 'POST') {
        const a = await corpo(req);
        acaoSimulada(a.get('acao'), a.get('porta'));
      }
      return enviar(200, {
        aberta: {A: portas.A.aberta, B: portas.B.aberta}, comunicando: {A: portas.A.comunicando, B: portas.B.comunicando},
        chave: portaria.chave, paginas: Object.values(PLACAS).map(x => ({nome: x.nome, porta: x.portaHttp})),
        ips: Object.fromEntries(Object.values(PLACAS).map(x => [x.ip, x.portaHttp])),
      });
    }
    if (L && !portas[L].comunicando && url.startsWith('/api/')) return res.destroy();  // placa desligada não responde
    if (url === '/api/entrar') {
      const a = await corpo(req);
      const nome = (a.get('usuario') || '').trim().toLowerCase();
      if (!contas[nome] || contas[nome].senha !== a.get('senha')) return enviar(401, {ok: false, erro: 'Usuário ou senha errados.'});
      const token = crypto.randomBytes(16).toString('hex');
      sessoes[token] = nome;
      reg('Entrou na página: ' + nome);
      res.setHeader('Set-Cookie', `sessao=${token}; Path=/; HttpOnly; SameSite=Strict`);
      return enviar(200, {ok: true, msg: 'Olá, ' + nome + '!'});
    }
    if (url === '/api/sair') {
      res.setHeader('Set-Cookie', 'sessao=; Path=/; Max-Age=0');
      return enviar(200, {ok: true, msg: 'Até logo.'});
    }
    const conta = contaDoPedido(req);
    if (url.startsWith('/api/') && !conta) return enviar(401, {ok: false, erro: 'Entre com seu usuário e senha.'});
    const soAdmin = ['/api/rede', '/api/redes', '/api/atualizar', '/api/contas/criar', '/api/contas/apagar', '/api/contas/senha'];
    if (soAdmin.includes(url) && !conta.admin) return enviar(403, {ok: false, erro: 'Só o admin pode fazer isso.'});
    if (url === '/api/estado') {
      enviar(200, json(conta));
    } else if (url === '/api/abrir') {
      const a = await corpo(req);
      if (L) {
        reg(`${conta.nome} pediu pela página para abrir a Porta ${L}`);
        portas[L].pedidoAte = Date.now() + 300;
        setTimeout(() => {
          portas[L].pedidoAte = 0;
          abrir(L, 'página da porta');
        }, 300);
        return enviar(200, {ok: true, msg: 'Pedido enviado à portaria'});
      }
      const alvo = a.get('porta');
      if (alvo !== 'A' && alvo !== 'B') return enviar(400, {ok: false, erro: 'Porta inválida.'});
      reg(`${conta.nome} pediu pela página para abrir a Porta ${alvo}`);
      const r = abrir(alvo, 'página da portaria');
      return r.ok ? enviar(200, {ok: true, msg: `Porta ${alvo}: ${r.motivo}, esperando a porta confirmar`})
                  : enviar(400, {ok: false, erro: `Porta ${alvo}: abertura negada, ${r.motivo}`});
    } else if (url === '/api/bypass') {
      const a = await corpo(req);
      const ligar = a.get('ligar') === '1';
      if (ligar !== portaria.virtual) reg(`Bypass pela página ${ligar ? 'LIGADO' : 'desligado'} (${conta.nome})`);
      portaria.virtual = ligar;
      enviar(200, {ok: true, msg: ligar ? 'Bypass da página ligado' : 'Bypass da página desligado'});
    } else if (url === '/api/operacao') {
      const a = await corpo(req);
      const regra = a.get('semComunicacao') !== '0';
      if (L) {
        const abertura = Number(a.get('tempoAbertura')), alarme = Number(a.get('tempoAlarme'));
        if (!(abertura >= 1 && abertura <= 60)) return enviar(400, {ok: false, erro: 'Tempo de abertura: de 1 a 60 segundos.'});
        if (!(alarme >= 5 && alarme <= 3600)) return enviar(400, {ok: false, erro: 'Tempo do alarme: de 5 a 3600 segundos.'});
        Object.assign(portas[L].cfg, {tempoAbertura: abertura, tempoAlarme: alarme, liberarSemComunicacao: regra});
        reg(`Funcionamento alterado (${conta.nome}): abertura ${abertura} s, alarme ${alarme} s, sem comunicação: ${regra ? 'libera' : 'bloqueia'}`);
      } else {
        portaria.liberarSemComunicacao = regra;
        reg(`Funcionamento alterado (${conta.nome}): porta sem comunicação ${regra ? 'libera' : 'bloqueia'} a outra`);
      }
      enviar(200, {ok: true, msg: 'Salvo. Já está valendo.'});
    } else if (url === '/api/contas/criar') {
      const a = await corpo(req);
      const nome = (a.get('nome') || '').trim().toLowerCase();
      if (contas[nome]) return enviar(400, {ok: false, erro: 'Já existe uma conta com esse nome.'});
      if ((a.get('senha') || '').length < 6) return enviar(400, {ok: false, erro: 'A senha precisa ter de 6 a 63 caracteres.'});
      contas[nome] = {senha: a.get('senha'), admin: false};
      reg('Conta criada: ' + nome);
      enviar(200, {ok: true, msg: `Conta "${nome}" criada.`});
    } else if (url === '/api/contas/apagar') {
      const a = await corpo(req);
      delete contas[a.get('nome')];
      enviar(200, {ok: true, msg: `Conta "${a.get('nome')}" apagada.`});
    } else if (url === '/api/contas/senha') {
      const a = await corpo(req);
      contas[a.get('nome')].senha = a.get('senha');
      enviar(200, {ok: true, msg: `Senha de "${a.get('nome')}" trocada.`});
    } else if (url === '/api/minha-senha') {
      const a = await corpo(req);
      if (contas[conta.nome].senha !== a.get('atual')) return enviar(400, {ok: false, erro: 'A senha atual não confere.'});
      contas[conta.nome].senha = a.get('nova');
      enviar(200, {ok: true, msg: 'Sua senha foi trocada.'});
    } else if (url === '/api/reiniciar') {
      reg(`Reiniciando: pedido pela página (${conta.nome})`);
      enviar(200, {ok: true, msg: 'A placa vai reiniciar.'});
    } else if (url === '/api/redes') {
      enviar(200, {redes: [{ssid: 'Condominio', rssi: -55, aberta: false}, {ssid: 'Visitantes', rssi: -71, aberta: true}]});
    } else if (url === '/api/rede') {
      const a = await corpo(req);
      const dhcp = a.has('dhcp');
      Object.assign(placa.cfgRede, {ssid: a.get('ssid'), dhcp, grupo: Number(a.get('grupo')) || 1});
      if (!dhcp) Object.assign(placa.cfgRede, {ip: a.get('ip'), mascara: a.get('mascara'), gateway: a.get('gateway'), dns: a.get('dns') || ''});
      reg(`Rede salva pela página (${conta.nome}): "${placa.cfgRede.ssid}", ${dhcp ? 'IP automático' : 'IP fixo ' + a.get('ip')}, grupo ${placa.cfgRede.grupo}`);
      enviar(200, {ok: true, msg: 'Rede salva. A placa vai reiniciar.'});
    } else if (url === '/api/atualizar') {
      req.resume();
      req.on('end', () => {
        reg('Firmware novo gravado');
        enviar(200, {ok: true, msg: 'Firmware gravado. A placa vai reiniciar com a versão nova.'});
      });
    } else {
      res.writeHead(204);
      res.end();
    }
  }).listen(portaHttp);
}

servir(BASE, 'portaria.html', jsonPortaria, null);
servir(BASE + 1, 'porta.html', conta => jsonPorta(conta, 'A'), 'A');
servir(BASE + 2, 'porta.html', conta => jsonPorta(conta, 'B'), 'B');
console.log(`Páginas de teste: http://localhost:${BASE} (portaria), http://localhost:${BASE + 1} (porta A), http://localhost:${BASE + 2} (porta B)`);
console.log('Contas de teste: admin / interlock123 e joao / 123456. Ctrl+C para parar.');
