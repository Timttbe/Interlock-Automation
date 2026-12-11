// Servidor de teste das páginas, para ver e demonstrar o sistema sem nenhuma placa:
//   8471 = portaria, 8472 = porta A, 8473 = porta B, 8474 = placa nova (sem papel, 1º acesso)
// As páginas são as montadas por montar.js a partir dos .h do firmware. A API responde como o
// firmware, com as mesmas regras do intertravamento: as portas liberam, contam o tempo e travam.
// O que na vida real é físico (alguém abrir a porta, o facial, a chave do bypass, uma placa
// desligada) vem do quadro "Simulação" no menu lateral, que só existe neste servidor.
// Contas de teste nas 3 placas: admin / teste123 (admin) e joao / 123456 (usuário). Na placa nova:
// admin / interlock123 (a senha de fábrica), que a página obriga a trocar.
// Uso (na pasta do projeto):  node simulador/paginas/servidor.js [porta da portaria]
const http = require('http');
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
require('./montar.js');  // páginas sempre iguais aos .h do firmware

const RAIZ = path.join(__dirname, '..', '..');
const FW = fs.readFileSync(path.join(RAIZ, 'platformio.ini'), 'utf8').match(/FW_VERSAO=\\"([^\\"]+)\\"/)[1];
const SENHA_FABRICA = 'interlock123';
// Como erroNaSenha (contas.cpp): tamanho e nunca a senha de fábrica.
const erroNaSenha = s => (s.length < 6 || s.length > 63 ? 'A senha precisa ter de 6 a 63 caracteres.'
  : s === SENHA_FABRICA ? 'Escolha uma senha diferente da de fábrica.' : '');
// A portaria; as outras placas ficam nas seguintes. Outra porta: node servidor.js 8481 (ou PORT=8481).
const BASE = Number(process.argv[2] || process.env.PORT) || 8471;
const inicio = Date.now();
const seg = () => Math.floor((Date.now() - inicio) / 1000);
const d0 = new Date(), dois = n => String(n).padStart(2, '0');  // carimbo como o de scripts/carimbo.py (hora local)
const CARIMBO = `${d0.getFullYear()}-${dois(d0.getMonth() + 1)}-${dois(d0.getDate())} ${dois(d0.getHours())}:${dois(d0.getMinutes())}`;

// Registro: os últimos 40 na "RAM" e o diário da "flash", com número de sequência.
const registro = [];
const diario = [];
let proximoSeq = 1;
const BOOT = 12;
const reg = m => {
  registro.unshift({hora: Math.floor(Date.now() / 1000), m, t: Date.now()});
  registro.length = Math.min(registro.length, 40);
  diario.unshift({seq: proximoSeq++, boot: BOOT, horaReal: true, t: Math.floor(Date.now() / 1000), rep: 0, m});
  diario.length = Math.min(diario.length, 1024);
};

// ===== As placas =====

const impressao = chave => crypto.createHash('sha256').update(chave).digest('hex').slice(0, 4);
const rede = ssid => ({ssid, dhcp: true, ip: '', mascara: '', gateway: '', dns: '', grupo: 1});
const CHAVE_DEMO = 'chave-de-demonstracao-do-grupo';
const PLACAS = {
  portaria: {papel: 'PORTEIRO', nome: 'Portaria', ip: '192.168.0.50', host: 'interlock-portaria',
             ap: 'Interlock-Portaria', mac: '24:6F:28:AA:BB:01', rssi: -58, portaHttp: BASE, cfgRede: rede('Condominio'),
             chave: impressao(CHAVE_DEMO), apFabrica: false},
  A: {papel: 'PORTA_A', nome: 'Porta A', ip: '192.168.0.51', host: 'interlock-porta-a',
      ap: 'Interlock-PortaA', mac: '24:6F:28:AA:BB:02', rssi: -61, portaHttp: BASE + 1, cfgRede: rede('Condominio'),
      chave: impressao(CHAVE_DEMO), apFabrica: false},
  B: {papel: 'PORTA_B', nome: 'Porta B', ip: '192.168.0.52', host: 'interlock-porta-b',
      ap: 'Interlock-PortaB', mac: '24:6F:28:AA:BB:03', rssi: -64, portaHttp: BASE + 2, cfgRede: rede('Condominio'),
      chave: impressao(CHAVE_DEMO), apFabrica: false},
};
// A placa nova (sem papel): a página do primeiro acesso. Não aparece na lista das 3 placas.
const nova = {papel: '', nome: 'Placa nova', ip: '', host: 'interlock-bb04', ap: 'Interlock-BB04',
              mac: '24:6F:28:AA:BB:04', rssi: 0, portaHttp: BASE + 3};
function novaDeFabrica() {
  Object.assign(nova, {cfgRede: rede(''), chave: '', apFabrica: true,
                       contas: {admin: {senha: SENHA_FABRICA, admin: true}}});
}
novaDeFabrica();

const novaPorta = () => ({
  comunicando: true, liberadaAte: 0, comBypass: false, origem: 'facial', abriuNaLiberacao: false,
  aberta: false, sensorEm: Date.now(), contSensor: 0, facialEm: Date.now(), contFacial: 0,
  alarme: false, pedidoAte: 0, resultado: null,
  cfg: {tempoAbertura: 5, tempoAlarme: 60, alarmeForcada: 0},
});
const portas = {A: novaPorta(), B: novaPorta()};
// A regra "sem comunicação" é uma só, a da portaria; as portas copiam (porta.cpp, adotarRegra).
// Como a portaria: chave e página mandam no mesmo bypass, vale o último comando.
const portaria = {chave: false, chaveEm: Date.now(), contChave: 0, bypass: false, pelaChave: true, liberarSemComunicacao: false};
const bypass = () => portaria.bypass;

// As contas da portaria, que as portas copiam (aqui, as 3 placas usam a mesma lista).
// Permissões de uma conta de usuário, como em contas.h (o admin pode tudo).
const PERMISSOES = ['abrir', 'bypass', 'tempos', 'reiniciar'];
const todas = () => Object.fromEntries(PERMISSOES.map(k => [k, true]));
const textoPermissoes = p => PERMISSOES.filter(k => p[k]).join(', ') || 'nenhuma';
const permissoesDoPedido = a => Object.fromEntries(PERMISSOES.map(k => [k, a.get(k) === '1']));
const contas = {admin: {senha: 'teste123', admin: true}, joao: {senha: '123456', admin: false, permissoes: todas()}};
const contasDa = placa => (placa === nova ? nova.contas : contas);
const sessoes = {};  // token -> {nome, placa}
function contaDoPedido(req, placa) {
  const m = /(?:^|;\s*)sessao=([0-9a-f]+)/.exec(req.headers.cookie || '');
  const s = m && sessoes[m[1]];
  const lista = contasDa(placa);
  if (!s || s.placa !== placa || !lista[s.nome]) return null;
  const admin = lista[s.nome].admin;
  return {nome: s.nome, admin, trocarSenha: admin && lista[s.nome].senha === SENHA_FABRICA,
          permissoes: admin ? todas() : {...lista[s.nome].permissoes}};
}

// Logo: os mesmos PNG embutidos no firmware (src/logo.h)
const logoH = fs.readFileSync(path.join(RAIZ, 'src', 'logo.h'), 'utf8');
const logo = nome => Buffer.from(logoH.match(new RegExp(nome + '\\[\\] = \\{([^}]*)\\}'))[1].split(',').map(s => s.trim()).filter(Boolean).map(s => parseInt(s, 16)));
const LOGOS = {'/logo-claro.png': logo('LOGO_CLARO'), '/logo-escuro.png': logo('LOGO_ESCURO')};

reg(`Portaria ligou: ligou na energia. Firmware ${FW} (${CARIMBO}), placa esp32-32e-2ch, boot ${BOOT}`);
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
    Object.assign(portaria, {bypass: portaria.chave, pelaChave: true});
    reg('Bypass ' + (portaria.chave ? 'LIGADO' : 'desligado') + ' pela chave');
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
  const lista = Object.entries(contasDa(placa)).map(([n, c]) => ({nome: n, admin: c.admin, permissoes: c.admin ? todas() : c.permissoes}));
  const ligada = k => !portas[k] || portas[k].comunicando;
  const definida = placa !== nova;
  const conectado = !!placa.cfgRede.ssid && definida;
  return {
    conta: {nome: conta.nome, admin: conta.admin, trocarSenha: conta.trocarSenha, permissoes: conta.permissoes},
    contas: placa.papel === 'PORTA_A' || placa.papel === 'PORTA_B'
      ? {daPortaria: true, total: lista.length, max: 10, atualizada: true, portariaConhecida: true, ...(conta.admin ? {lista} : {})}
      : {daPortaria: false, total: lista.length, max: 10, ...(conta.admin ? {lista} : {})},
    papelDefinido: definida, papel: placa.papel, nome: placa.nome,
    perfil: 'esp32-32e-2ch', placa: 'ESP32 2 relés, fonte 90-250 V AC', fw: FW, carimbo: CARIMBO,
    up: seg() + 3600, reinicio: 'ligou na energia', boot: BOOT, heap: 182000, conflito: '', rejeitadas: 0,
    chave: {definida: !!placa.chave, impressao: placa.chave || '----'},
    sistema: {modoSeguro: false, bootsSeguidos: 0, estavel: true, firmwarePendente: false,
              heapLivre: 182000, heapMinimo: 161000, maiorBloco: 98000},
    diario: {pronto: true, falhou: false, capacidade: 1024, proximo: proximoSeq, boot: BOOT, perdidos: 0},
    wifi: {conectado, ssid: conectado ? placa.cfgRede.ssid : '', ip: conectado ? placa.ip : '',
           mascara: conectado ? '255.255.255.0' : '', gateway: conectado ? '192.168.0.1' : '',
           dns: conectado ? '192.168.0.1' : '', rssi: conectado ? placa.rssi : 0, canal: definida ? 6 : 1,
           espNow: definida && !!placa.chave,
           mac: placa.mac, host: placa.host},
    ap: {ligado: !conectado, nome: placa.ap, ip: '192.168.4.1', clientes: conectado ? 0 : 1, senhaDeFabrica: placa.apFabrica},
    cfgRede: placa.cfgRede,
    pares: Object.entries(PLACAS).map(([k, x]) => ({
      nome: x.nome, eu: x === placa, online: definida && ligada(k), conhecido: definida, ip: definida ? x.ip : '',
      rssi: definida && ligada(k) ? x.rssi : 0, fw: definida ? FW : '', up: definida && ligada(k) ? seg() + 3600 : 0})),
    registro: registro.map(e => ({ha: haS(e.t), hora: e.hora, rep: 0, m: e.m})),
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
    bypass: bypass(), chave: portaria.chave, pelaChave: portaria.pelaChave, portas: lista,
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
      saida('Relé do eletroímã', 16, s.liberada, 'ligado (ímã solto)', 'desligado (ímã travando)'),
      saida('Relé da sinaleira', 17, s.liberada, 'ligado (acesa)', 'desligado (apagada)'),
    ],
    cfg: {...p.cfg, liberarSemComunicacao: portaria.liberarSemComunicacao},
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

const visivel = s => /^[\x21-\x7e]+$/.test(s);  // ASCII sem espaço nem acento
const ascii = s => /^[\x20-\x7e]*$/.test(s);

// qual: 'portaria', 'A', 'B' ou 'nova'
function servir(qual, pagina, json) {
  const placa = qual === 'nova' ? nova : PLACAS[qual];
  const L = qual === 'A' || qual === 'B' ? qual : null;  // a porta desta página
  http.createServer(async (req, res) => {
    const url = req.url.split('?')[0];
    const params = new URLSearchParams(req.url.split('?')[1] || '');
    const enviar = (codigo, obj) => {
      res.writeHead(codigo, {'Content-Type': 'application/json', 'Cache-Control': 'no-store'});
      res.end(JSON.stringify(obj));
    };
    // Como a placa: reinicia uns segundos depois (ESPERA_REINICIO_MS, config.h) e perde as sessões.
    const reinicia = (msg, extra) => {
      enviar(200, {ok: true, msg, ...extra});
      setTimeout(() => {
        for (const t of Object.keys(sessoes)) if (sessoes[t].placa === placa) delete sessoes[t];
        // Como o firmware: o bypass não fica salvo; ao ligar, a portaria segue a chave.
        if (qual === 'portaria') Object.assign(portaria, {bypass: portaria.chave, pelaChave: true});
      }, 5000);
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
      const todas = [...Object.values(PLACAS), nova];
      return enviar(200, {
        aberta: {A: portas.A.aberta, B: portas.B.aberta}, comunicando: {A: portas.A.comunicando, B: portas.B.comunicando},
        chave: portaria.chave, paginas: todas.map(x => ({nome: x.nome, porta: x.portaHttp})),
        ips: Object.fromEntries(Object.values(PLACAS).map(x => [x.ip, x.portaHttp])),
      });
    }
    if (L && !portas[L].comunicando && url.startsWith('/api/')) return res.destroy();  // placa desligada não responde
    const lista = contasDa(placa);
    if (url === '/api/entrar') {
      const a = await corpo(req);
      const nome = (a.get('usuario') || '').trim().toLowerCase();
      if (!lista[nome] || lista[nome].senha !== a.get('senha')) return enviar(401, {ok: false, erro: 'Usuário ou senha errados.'});
      const token = crypto.randomBytes(16).toString('hex');
      sessoes[token] = {nome, placa};
      reg('Entrou na página: ' + nome);
      res.setHeader('Set-Cookie', `sessao=${token}; Path=/; HttpOnly; SameSite=Strict`);
      return enviar(200, {ok: true, msg: 'Olá, ' + nome + '!', trocarSenha: lista[nome].admin && lista[nome].senha === SENHA_FABRICA});
    }
    if (url === '/api/sair') {
      res.setHeader('Set-Cookie', 'sessao=; Path=/; Max-Age=0');
      return enviar(200, {ok: true, msg: 'Até logo.'});
    }
    const conta = contaDoPedido(req, placa);
    if (url.startsWith('/api/') && !conta) return enviar(401, {ok: false, erro: 'Entre com seu usuário e senha.'});
    // Primeiro acesso: com a senha de fábrica, só o estado, a troca de senha e sair.
    if (conta && conta.trocarSenha && url.startsWith('/api/') && !['/api/estado', '/api/minha-senha'].includes(url)) {
      return enviar(403, {ok: false, erro: 'Troque a senha de fábrica antes de usar a página.'});
    }
    const soAdmin = ['/api/rede', '/api/redes', '/api/atualizar', '/api/contas/criar', '/api/contas/apagar', '/api/contas/senha', '/api/contas/permissoes',
                     '/api/rede-propria', '/api/papel', '/api/chave', '/api/registro/limpar', '/api/fabrica', '/api/modo-seguro/sair'];
    if (soAdmin.includes(url) && !conta.admin) return enviar(403, {ok: false, erro: 'Só o admin pode fazer isso.'});
    // Como exigirPermissao (acesso.cpp): o tempo da porta é "tempos"; a regra da portaria é do admin (abaixo).
    const precisa = {'/api/abrir': 'abrir', '/api/bypass': 'bypass', '/api/reiniciar': 'reiniciar', '/api/operacao': L ? 'tempos' : null}[url];
    if (precisa && !conta.permissoes[precisa]) return enviar(403, {ok: false, erro: 'Sua conta não tem permissão para isso. Peça ao admin.'});
    if (url === '/api/estado') {
      enviar(200, json(conta));
    } else if (url === '/api/registro') {
      const antes = Number(params.get('antes')) || 0;
      enviar(200, {eventos: diario.filter(e => !antes || e.seq < antes).slice(0, 25)});
    } else if (url === '/api/registro/limpar') {
      diario.length = 0;
      enviar(200, {ok: true, msg: 'Diário apagado.'});
      reg(`Diário de eventos apagado pela página (${conta.nome})`);
    } else if (url === '/api/abrir' && placa !== nova) {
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
    } else if (url === '/api/bypass' && placa !== nova) {
      const a = await corpo(req);
      const ligar = a.get('ligar') === '1';
      if (ligar !== portaria.bypass) {
        reg(`Bypass ${ligar ? 'LIGADO' : 'desligado'} pela página (${conta.nome})`);
        Object.assign(portaria, {bypass: ligar, pelaChave: false});
      }
      enviar(200, {ok: true, msg: ligar ? 'Bypass ligado' : 'Bypass desligado'});
    } else if (url === '/api/operacao' && placa !== nova) {
      const a = await corpo(req);
      // Como o firmware: uma linha por campo que mudou, com o valor de antes e o novo.
      const mudanca = (oque, antes, depois) => antes !== depois && reg(`Funcionamento (${conta.nome}): ${oque} ${antes} → ${depois}`);
      if (L) {
        const abertura = Number(a.get('tempoAbertura')), alarme = Number(a.get('tempoAlarme'));
        if (!(abertura >= 1 && abertura <= 60)) return enviar(400, {ok: false, erro: 'Tempo de abertura: de 1 a 60 segundos.'});
        if (!(alarme >= 5 && alarme <= 3600)) return enviar(400, {ok: false, erro: 'Tempo do alarme: de 5 a 3600 segundos.'});
        const forcada = a.has('alarmeForcada') ? Number(a.get('alarmeForcada')) : NaN;
        if (!(Number.isInteger(forcada) && forcada >= 0 && forcada <= 3600)) return enviar(400, {ok: false, erro: 'Alarme de porta forçada: de 0 (desligado) a 3600 segundos.'});
        const c = portas[L].cfg, tf = s => (s ? `${s} s` : 'desligado');
        mudanca('abertura', `${c.tempoAbertura} s`, `${abertura} s`);
        mudanca('alarme', `${c.tempoAlarme} s`, `${alarme} s`);
        mudanca('alarme de porta forçada', tf(c.alarmeForcada), tf(forcada));
        Object.assign(c, {tempoAbertura: abertura, tempoAlarme: alarme, alarmeForcada: forcada});
      } else {
        if (!conta.admin) return enviar(403, {ok: false, erro: 'Só o admin pode fazer isso.'});
        if (!['0', '1'].includes(a.get('semComunicacao'))) return enviar(400, {ok: false, erro: 'Regra inválida: use 0 (bloquear) ou 1 (liberar).'});
        const regra = a.get('semComunicacao') === '1', t = r => (r ? 'libera' : 'bloqueia');
        mudanca('sem comunicação', t(portaria.liberarSemComunicacao), t(regra));
        portaria.liberarSemComunicacao = regra;
      }
      enviar(200, {ok: true, msg: 'Salvo. Já está valendo.'});
    } else if (url === '/api/contas/criar' && qual === 'portaria') {
      const a = await corpo(req);
      const nome = (a.get('nome') || '').trim().toLowerCase();
      if (!/^[a-z0-9._-]{1,20}$/.test(nome)) return enviar(400, {ok: false, erro: 'Use no nome só letras minúsculas sem acento, números, ponto, hífen ou sublinhado (até 20).'});
      if (contas[nome]) return enviar(400, {ok: false, erro: 'Já existe uma conta com esse nome.'});
      const erroSenha = erroNaSenha(a.get('senha') || '');
      if (erroSenha) return enviar(400, {ok: false, erro: erroSenha});
      contas[nome] = {senha: a.get('senha'), admin: false, permissoes: permissoesDoPedido(a)};
      reg(`Conta criada (${conta.nome}): ${nome}, pode: ${textoPermissoes(contas[nome].permissoes)}`);
      enviar(200, {ok: true, msg: `Conta "${nome}" criada.`});
    } else if (url === '/api/contas/permissoes' && qual === 'portaria') {
      const a = await corpo(req), c = contas[a.get('nome')];
      if (!c) return enviar(400, {ok: false, erro: 'Conta não encontrada.'});
      if (c.admin) return enviar(400, {ok: false, erro: 'O admin pode tudo: as permissões dele não mudam.'});
      const novas = permissoesDoPedido(a), antes = textoPermissoes(c.permissoes), depois = textoPermissoes(novas);
      if (antes !== depois) reg(`Permissões de ${a.get('nome')} (${conta.nome}): ${antes} → ${depois}`);
      c.permissoes = novas;
      enviar(200, {ok: true, msg: `Permissões de "${a.get('nome')}" salvas.`});
    } else if (url === '/api/contas/apagar' && qual === 'portaria') {
      const a = await corpo(req);
      if (!contas[a.get('nome')]) return enviar(400, {ok: false, erro: 'Conta não encontrada.'});
      if (contas[a.get('nome')].admin) return enviar(400, {ok: false, erro: 'A conta admin não pode ser apagada.'});
      delete contas[a.get('nome')];
      enviar(200, {ok: true, msg: `Conta "${a.get('nome')}" apagada.`});
    } else if (url === '/api/contas/senha' && qual === 'portaria') {
      const a = await corpo(req);
      if (!contas[a.get('nome')]) return enviar(400, {ok: false, erro: 'Conta não encontrada.'});
      const erroSenha = erroNaSenha(a.get('senha') || '');
      if (erroSenha) return enviar(400, {ok: false, erro: erroSenha});
      contas[a.get('nome')].senha = a.get('senha');
      enviar(200, {ok: true, msg: `Senha de "${a.get('nome')}" trocada.`});
    } else if (url === '/api/minha-senha') {
      const a = await corpo(req);
      if (L && !conta.trocarSenha) return enviar(400, {ok: false, erro: 'Troque a senha na página da portaria.'});
      if (lista[conta.nome].senha !== a.get('atual')) return enviar(400, {ok: false, erro: 'A senha atual não confere.'});
      const novaSenha = a.get('nova') || '';
      if (novaSenha === SENHA_FABRICA) return enviar(400, {ok: false, erro: 'Escolha uma senha diferente da de fábrica.'});
      if (novaSenha.length < 6 || novaSenha.length > 63) return enviar(400, {ok: false, erro: 'A senha precisa ter de 6 a 63 caracteres.'});
      const ap = a.get('redePropria') || '';
      if (conta.admin && (ap || placa.apFabrica)) {
        if (ap === SENHA_FABRICA) return enviar(400, {ok: false, erro: 'Escolha uma senha da rede própria diferente da de fábrica.'});
        if (ap.length < 8 || ap.length > 63 || !ascii(ap)) return enviar(400, {ok: false, erro: 'A senha da rede própria precisa ter de 8 a 63 caracteres, sem acentos.'});
        placa.apFabrica = false;
      }
      lista[conta.nome].senha = novaSenha;
      reg(`Senha trocada: ${conta.nome}`);
      enviar(200, {ok: true, msg: conta.trocarSenha ? 'Senhas trocadas. A rede própria da placa usa a senha nova na próxima vez que ligar.' : 'Sua senha foi trocada.'});
    } else if (url === '/api/rede-propria') {
      const a = await corpo(req);
      if (lista[conta.nome].senha !== a.get('atual')) return enviar(400, {ok: false, erro: 'A senha da sua conta não confere.'});
      const s = a.get('senha') || '';
      if (s === SENHA_FABRICA) return enviar(400, {ok: false, erro: 'Escolha uma senha diferente da de fábrica.'});
      if (s.length < 8 || s.length > 63 || !ascii(s)) return enviar(400, {ok: false, erro: 'A senha da rede própria precisa ter de 8 a 63 caracteres, sem acentos.'});
      placa.apFabrica = false;
      reg(`Senha da rede própria trocada (${conta.nome})`);
      enviar(200, {ok: true, msg: 'Senha da rede própria trocada. Vale na próxima vez que ela ligar (ou depois de reiniciar a placa).'});
    } else if (url === '/api/papel') {
      const a = await corpo(req);
      if (!['P', 'A', 'B'].includes(a.get('papel'))) return enviar(400, {ok: false, erro: 'Papel inválido.'});
      if (placa !== nova) return enviar(400, {ok: false, erro: 'No servidor de teste, o papel das 3 placas é fixo.'});
      reinicia('Servidor de teste: a placa nova continua sem papel, para dar para ver o primeiro acesso de novo.');
    } else if (url === '/api/chave') {
      const a = await corpo(req);
      const chave = a.get('chave') || '';
      if (chave.length < 16 || chave.length > 64 || !visivel(chave)) {
        return enviar(400, {ok: false, erro: 'A chave do grupo precisa ter de 16 a 64 caracteres, sem espaços nem acentos.'});
      }
      const antes = placa.chave || '----';
      placa.chave = impressao(chave);
      reg(`Chave do grupo definida (${conta.nome}): impressão ${antes} → ${placa.chave}`);
      if (placa === nova) return enviar(200, {ok: true, msg: `Chave salva (impressão ${placa.chave}).`});
      reinicia(`Chave salva (impressão ${placa.chave}). A placa vai reiniciar para usar a chave.`);
    } else if (url === '/api/fabrica') {
      if (placa !== nova) return enviar(400, {ok: false, erro: 'No servidor de teste, só a placa nova volta ao padrão de fábrica.'});
      novaDeFabrica();
      for (const t of Object.keys(sessoes)) if (sessoes[t].placa === nova) delete sessoes[t];
      reinicia('Tudo apagado. A placa vai reiniciar como nova (o diário de eventos continua).');
    } else if (url === '/api/modo-seguro/sair') {
      reinicia('A placa vai reiniciar normal.');
    } else if (url === '/api/reiniciar') {
      reg(`Reiniciando: pedido pela página (${conta.nome})`);
      reinicia('A placa vai reiniciar.');
    } else if (url === '/api/redes') {
      // Como o firmware: sem o roteador, a placa já procura por ele canal a canal.
      if (placa.papel && placa.chave && !placa.cfgRede.ssid) return enviar(409, {ok: false, erro: 'Sem o roteador, a placa já procura por ele sozinha: digite o nome da rede.'});
      enviar(200, {redes: [{ssid: 'Condominio', rssi: -55, aberta: false}, {ssid: 'Visitantes', rssi: -71, aberta: true}]});
    } else if (url === '/api/rede') {
      const a = await corpo(req);
      const dhcp = a.has('dhcp'), antes = {...placa.cfgRede};
      Object.assign(placa.cfgRede, {ssid: a.get('ssid'), dhcp, grupo: Number(a.get('grupo')) || 1});
      if (!dhcp) Object.assign(placa.cfgRede, {ip: a.get('ip'), mascara: a.get('mascara'), gateway: a.get('gateway'), dns: a.get('dns') || ''});
      const m = (oque, x, y) => x !== y && reg(`Rede (${conta.nome}): ${oque} ${x} → ${y}`);
      const ipTxt = c => (c.dhcp ? 'automático' : `${c.ip} gw ${c.gateway}`);
      m('Wi-Fi', antes.ssid ? `"${antes.ssid}"` : 'nenhum', `"${placa.cfgRede.ssid}"`);
      if (a.get('senha')) reg(`Rede (${conta.nome}): senha do Wi-Fi trocada`);
      m('IP', ipTxt(antes), ipTxt(placa.cfgRede));
      m('grupo', String(antes.grupo), String(placa.cfgRede.grupo));
      reinicia('Rede salva. A placa vai reiniciar.', dhcp ? {} : {novoIp: a.get('ip')});
    } else if (url === '/api/atualizar') {
      req.resume();
      req.on('end', () => {
        reg('Firmware novo gravado; será confirmado depois de reiniciar e ficar estável');
        reinicia('Firmware gravado. A placa vai reiniciar com a versão nova.');
      });
    } else {
      res.writeHead(204);
      res.end();
    }
  }).listen(qual === 'nova' ? nova.portaHttp : placa.portaHttp);
}

function jsonNova(conta) {
  return comum(nova, conta);
}

servir('portaria', 'portaria.html', jsonPortaria);
servir('A', 'porta.html', conta => jsonPorta(conta, 'A'));
servir('B', 'porta.html', conta => jsonPorta(conta, 'B'));
servir('nova', 'inicial.html', jsonNova);
console.log(`Páginas de teste: http://localhost:${BASE} (portaria), http://localhost:${BASE + 1} (porta A), ` +
            `http://localhost:${BASE + 2} (porta B), http://localhost:${BASE + 3} (placa nova, primeiro acesso)`);
console.log('Contas de teste: admin / teste123 e joao / 123456; na placa nova, admin / interlock123. Ctrl+C para parar.');
