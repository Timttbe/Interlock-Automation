# Simulador

Roda o **firmware real** das 3 placas no PC, numa rede simulada, sem nenhuma placa ligada. Serve
para conferir o intertravamento depois de qualquer mudança no código.

Cada placa é o código de `src/` compilado dentro de um `namespace` próprio (ver `dispositivo.inc`),
com o hardware trocado por versões de mentira (`stubs/`): pinos, relógio, Wi-Fi, UDP e flash
ficam nas mãos do simulador (`sim.cpp`), que aperta botões, abre portas, derruba o Wi-Fi, perde
pacotes, reinicia placas e confere relés e buzzers.

## Rodar

Precisa de um `g++` no PATH (MSYS2/MinGW, ou qualquer MinGW com suporte a C++17). No Git Bash, na
pasta `firmware-v9`:

```bash
sh simulador/rodar.sh
```

`sh simulador/rodar.sh 7 -v` roda só o cenário 7 e mostra o registro de eventos das 3 placas.

O perfil de placa padrão é o da placa nova (`esp32-32e-2ch`). Para o DevKit da bancada:

```bash
PERFIL=PERFIL_ESP32_DEVKIT_4CH sh simulador/rodar.sh
```

Cada placa sai com o papel e a chave do grupo já definidos (`dev_*.cpp`), como se o primeiro acesso já
tivesse sido feito. A NVS e a flash de cada placa ficam fora do `namespace` dela, então sobrevivem quando o
simulador a reinicia (cenários 13, 14 e 20).

## Cenários

| # | O que confere |
|---|---|
| 0 | As placas se acham na rede e começam travadas |
| 1 | Facial na A libera; B bloqueada com A liberada e com A aberta depois do tempo |
| 2 | A porta trava assim que abre e fecha |
| 3 | Alarme: buzzer na portaria depois de 60 s aberta, desliga ao fechar; a placa da porta some no meio do alarme e o buzzer segue até ela voltar |
| 4 | Botões da portaria respeitam o intertravamento |
| 5 | Chave de bypass libera as duas |
| 6, 7 | Facial nas duas quase ao mesmo tempo, 60 vezes, sem e com 25% de perda de pacotes |
| 8 | Portaria desligada: as portas se respeitam sozinhas |
| 9 | Portaria acabou de cair: nega até ela ser dada como fora |
| 10 | Sem portaria, facial nas duas no mesmo instante: uma trava de novo em milissegundos |
| 11, 12 | Rádio sem comunicação em todas (sem Wi-Fi e sem ESP-NOW), regras "liberar" e "bloquear" (mudada só na portaria: as portas copiam) |
| 13 | Portaria reinicia no meio do uso: logo depois de ligar ela só decide se já ouviu a outra porta, e a porta nunca decide sozinha com ela no ar |
| 14 | Ataque: mensagem "abrir" gravada e reenviada, alterada, e depois de a porta reiniciar |
| 15 | Porta forçada (ou fio do sensor rompido), com o alarme de porta forçada em 3 s: alarme na portaria em 3 s; abrir no instante em que a liberação acaba não conta; aberta por 60 s, alarme normal |
| 16 | Wi-Fi ruim (30% de perda) no uso normal |
| 17 | Contador `millis()` estourando (placa ligada há 49,7 dias) |
| 18 | Sem portaria e com 25% de perda, facial nas duas quase juntos |
| 19 | Botão da portaria contra o facial da outra porta, com 10% de perda |
| 20 | Contas criadas e apagadas na portaria chegam às portas, inclusive a que estava fora da rede; com o admin da portaria na senha de fábrica (primeiro acesso, botão BOOT), a lista não vai |
| 21 | Ataque: o "abrir" gravado da porta A e entregue na porta B é descartado (o destino vai na parte assinada) |
| 22 | "Abrir" da portaria preso na rede: a portaria segura a B até a A mostrar que não o aceita mais, e quando ele chega atrasado a A recusa |
| 23 | Regra "liberar" com só os estados da A se perdendo: o pedido da A chega, e a portaria segura a B enquanto a A ainda pode aceitar |
| 24 | Bypass desliga com as duas portas liberadas: a B (fechada) cede na hora; com a A aberta, a B trava e a A termina a passagem |
| 25 | "Abrir" da portaria preso na rede enquanto a A abre por pedido próprio: a portaria segura a B até o estado da A mostrar que ele venceu; ele chega e a A recusa |
| 26 | Resposta da portaria perdida: a A desiste, e a portaria registra que ela não abriu o pedido liberado |
| 27 | Uma placa perde o roteador e depois o roteador sai do ar: estados e comandos seguem pelo ESP-NOW |
| 28 | Roteador cai durante uma passagem: a outra porta segue travada e o buzzer chega na portaria |
| 29 | Roteador volta em outro canal: as placas mudam uma de cada vez e as contas voltam a sincronizar |
| 30 | Um estado novo chega antes do comando; a cópia do comando pelo outro caminho é descartada |
| 31 | Regra "liberar" e a placa da A cai no meio da passagem: a B espera 30 s e a portaria avisa com toques curtos |
| 32 | Facial da A e botão B da portaria presos por mais de 10 s: as placas registram, e a volta ao normal também |
| 33 | A portaria some da A no meio de um pedido (estado e resposta perdidos): a A decide sozinha, e a portaria não registra que ela não abriu |
| 34 | Botão A da portaria duas vezes com as respostas da A se perdendo: a portaria não manda o segundo e segura a B sozinha |
| 35 | ESP-NOW chegando sempre antes do UDP: as cópias UDP repetidas ainda ensinam o IP, e o "abrir" e a resposta seguem por UDP direto |
| 36 | Porta forçada e logo liberada pela portaria: o alarme rápido continua |
| 37 | Bypass desliga, a B cede e alguém empurra logo depois: alarme rápido (não é fim de passagem) |
| 38 | Regra "liberar": a A recebe o "abrir" e cai sem avisar ninguém; a portaria segura a B por 65 s (o maior tempo de abertura) |
| 39 | Regra "liberar": a A abre e cai, e só a B sabia; a B recusa o "abrir" da portaria por 35 s |
| 40 | Regra "liberar": a portaria reinicia com a A fora do ar e só solta a B depois de 65 s (a A pode ter sido liberada logo antes, com 60 s) |
| 41 | "Abrir" da A sem resposta, a portaria manda outro e a A recusa (atrasado): a B espera o estado da A |
| 42 | A em alarme reinicia com a porta ainda aberta: o buzzer da portaria não para até ela fechar |
| 43 | A em alarme fecha, o estado "fechada" se perde, e ela é liberada e aberta: o buzzer não toca na passagem |
| 44 | Alguém reenvia por UDP, de outro IP, o que a A manda por ESP-NOW: a portaria segue com o IP da A, também depois de esquecê-lo (6 s sem UDP), e um pedido reenviado não ensina o IP |
| 45 | A flash da A falha ao gravar a regra: vale na memória, nova tentativa 1 vez por minuto, grava quando volta; reiniciada isolada, a A usa a regra gravada |
| 46 | A reinicia liberada e aberta: volta travada, a B segue bloqueada e o alarme rápido toca |
| 47 | A portaria reinicia no meio de um pedido da A (resposta perdida): a A não abre, e a B abre depois |
| 48 | O roteador volta em outro canal com a A aberta, e as placas mudam uma de cada vez: a B não abre antes |
| 49 | Só o ESP-NOW e depois só o UDP: cada caminho sozinho dá conta do uso normal |
| 50 | A liga com o facial acionado: não abre sozinha (o nível inicial não conta como aperto, e a placa recém-ligada recusa), registra a entrada presa e volta a funcionar |
| 51 | Regra "liberar", A liberada por 60 s e sem rádio (ligada), e a B sem ouvir a A: a portaria segura a B até o fim do tempo da A |
| 52 | O mesmo sem a portaria: a B sozinha espera o tempo da A |
| 53 | Regra "liberar": a A, com 60 s de abertura, recebe o "abrir" e fica sem rádio; a portaria segura a B por 65 s |
| 54 | A abre pelo facial e o porteiro aperta A antes de saber: o "abrir" renova a liberação, não volta como atrasado |
| 55 | Regra "liberar": a portaria reinicia com a A liberada por 60 s e sem rádio; a B espera 65 s desde a portaria ligar |
| 56 | O mesmo do lado das portas, sem a portaria: a A reinicia com a B liberada por 60 s e sem rádio, e espera 65 s |
| 57 | Regra "liberar": a B morreu travada há tempo e a A reinicia; vale o que a portaria sabe e a A abre logo |
| 58 | Regra "liberar": a A muda para 60 s de abertura e o estado novo se perde; com o "abrir" sem resposta, a portaria segura a B 65 s |
| 59 | "Abrir" sem resposta e um estado da A de antes dele chega atrasado: a portaria não solta a B (regra "bloquear"); quando a A volta travada, solta |
| 60 | Atualização da 8.0.3: o registro de funcionamento dela é lido (abertura de 20 s fica); com o alarme de porta forçada no padrão (0), a porta forçada só dá alarme no tempo de alarme; depois de salvar na 9.0.0, o registro continua legível pela 8.0.3 |
| 61 | Firmware novo (OTA) com o roteador fora: confirmado com a rede própria no ar (para um OTA de correção) e as outras placas conversando pelo ESP-NOW |
| 62 | Firmware novo sem roteador e sem as outras placas: não confirma, e em 5 min tenta voltar ao anterior |
| 63 | Permissões por conta: escolhidas na portaria, copiadas para as portas, mantidas na troca de senha e no reinício; lista sem o campo `p` (portaria 8.0.3) aceita com tudo liberado; `p` com tamanho errado recusa a lista; a lista gravada só tem nível 0 ou 1, como a 8.0.3 espera |
| 64 | Permissões e a 8.0.3: uma porta atualizada da 8.0.3 depois da mudança pede a cópia da portaria; uma portaria que voltou para a 8.0.3 (que mudou a lista) grava versão nova ao atualizar de novo, e, fora de passo, nenhum usuário pode nada até o admin marcar |
| 65 | Pedido da A e botão A da portaria juntos: a A recusa o botão (vê a B aberta), mas a resposta do pedido ainda pode chegar; a portaria segura a B até ela |
| 66 | Pedido da A resolvido antes do botão A, com o "abrir" preso na rede: o estado com o pedido não encerra a reserva do botão, e a B espera |
| 67 | Botão BOOT com a flash falhando: registra o erro e não reinicia (a senha de fábrica do admin vale até reiniciar) |
| 68 | Portaria reinicia com um "abrir" para a A preso na rede: nos primeiros 2 s depois de ligar ela não libera nada (a A pode aceitar o "abrir" antigo antes de trocar para a sessão nova) |

O ESP-NOW fica ligado em todos os cenários, como no firmware, com fila, atraso e perda próprios (só os
cenários 11 e 12 desligam os dois caminhos). Um quadro de ESP-NOW acima de 250 bytes conta como falha. A troca
de canal é comandada pelo cenário: o simulador não roda o driver do Wi-Fi nem a procura pelo roteador.

A assinatura das mensagens no simulador é um hash simples (`stubs/mbedtls/md.h`), não o HMAC-SHA256
da placa: o que se testa é que mensagem alterada ou repetida é recusada.

## Ver e demonstrar as páginas sem placa

```bash
node simulador/paginas/servidor.js
```

Monta as páginas a partir dos `.h` e sobe 4 placas:

| Endereço | Placa | Contas de teste |
|---|---|---|
| <http://localhost:8471> | portaria | `admin` / `teste123` (admin) e `joao` / `123456` (usuário) |
| <http://localhost:8472> | porta A | as mesmas da portaria |
| <http://localhost:8473> | porta B | as mesmas da portaria |
| <http://localhost:8474> | placa nova, sem papel | `admin` / `interlock123`, a senha de fábrica |

A placa nova mostra o primeiro acesso (troca obrigatória das senhas) e o passo a passo da configuração
inicial. Nela dá para gerar a chave do grupo e voltar ao padrão de fábrica para ver tudo de novo; o papel
não muda, para o primeiro acesso continuar à mão. Nas 3 placas configuradas, o papel e o padrão de fábrica
ficam fixos.

Para subir em outras portas (por exemplo, com o servidor da v7 rodando nas de cima):
`node simulador/paginas/servidor.js 8481` sobe a portaria na 8481 e as outras nas seguintes.

O servidor responde como o firmware, com as mesmas regras do intertravamento: as portas começam
fechadas, liberam, contam o tempo, travam de novo e bloqueiam a outra enquanto isso. Valem os tempos
salvos em Funcionamento de cada porta e a regra "sem comunicação" da portaria. O que na vida real é físico fica no quadro **Simulação**, no menu
lateral, que só existe neste servidor:

| Botão | O que simula |
|---|---|
| Pessoa na porta | O sensor: empurrar abre a porta e fechar faz ela travar, como na placa |
| Leitor facial | O facial da porta pedindo a abertura |
| Placa desligada | A porta para de comunicar e a página dela para de responder |
| Chave do bypass | A chave física na portaria |

Porta aberta além do tempo do alarme liga o buzzer (para ver mais rápido, use 5 s em Funcionamento,
na página da porta). O Registro mostra o diário como o da placa, 25 eventos por vez. Tudo fica na memória:
reiniciar o servidor volta as portas, as contas e o diário ao começo.

`node simulador/paginas/montar.js` só monta as páginas e confere o JavaScript.
