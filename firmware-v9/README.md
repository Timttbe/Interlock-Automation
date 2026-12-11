# Interlock Automation v9

A v9 começou em 10/12/2026 como cópia da v8 8.0.3, para deixar o sistema mais robusto (placa ou roteador
caindo, Wi-Fi ruim, falta de energia). A v8, que está nas placas, continua na pasta `firmware-v8`. O que
mudou está no changelog (9.0.0). O resto deste README vale para as duas.

Firmware das 3 placas ESP32 do intertravamento de duas portas (portaria, porta A e porta B), refeito
seguindo o guia de padrões para projetos ESP32 (`PADROES-PROJETOS-ESP32.md`). A v7 continua na raiz
do repositório. Esta pasta é independente dela.

O funcionamento das portas é o mesmo da v7 (ver o README da raiz, "System architecture"): a portaria
decide quem abre, as portas conferem uma à outra, e sem notícia de uma placa vale a regra "sem
comunicação" (liberar ou bloquear). Ela é uma só: fica na página da portaria e as portas copiam.
O padrão é bloquear.

## O que mudou da v7

- **Um firmware por modelo de placa, não por papel.** O papel (portaria, porta A ou porta B) é escolhido
  na página, no primeiro acesso, e fica na NVS. São dois modelos: `esp32-32e-2ch`, a placa de 2 relés com
  fonte de 90-250 V AC, e `esp32-devkit-4ch`, a bancada da v7. Pinos e níveis ficam só no perfil da placa.
- **Nenhum segredo no código.** Sai o `include/segredos.h`. A placa vem com a senha de fábrica
  `interlock123`, e o primeiro acesso obriga a trocar a senha do admin e a da rede própria. A chave do
  grupo, que assina as mensagens entre as placas, é posta em cada placa pela página e nunca mais sai: a
  página mostra só uma impressão de 4 caracteres, para conferir que as 3 placas têm a mesma.
- **Partições próprias:** dois slots de 1,875 MiB para o OTA, com volta automática ao firmware anterior se o
  novo não ficar estável, e 128 KiB para o diário de eventos.
- **Diário na flash:** os eventos mais recentes (de 992 a 1024, conforme o ponto da rotação) continuam lá
  depois de reiniciar ou faltar energia. A página mostra 25 por vez.
- **Configuração na NVS com magic, versão e CRC.** Um registro estragado volta ao padrão de fábrica daquele
  grupo, e isso fica no diário. As contas são a exceção: ver "Quando algo dá errado". Toda mudança de configuração fica no diário com quem mudou, o valor de
  antes e o novo.
- **Recuperação:** watchdog de 15 s, modo seguro depois de 4 reinícios seguidos por falha, reinício
  controlado com a memória fragmentada e botão BOOT para restaurar a rede e a senha.
- **Firmware conferido:** a placa recusa firmware de outro modelo de placa e não aceita atualização com uma
  porta liberada, aberta ou em alarme.
- **Regra "sem comunicação" única**, definida na portaria (só pelo admin) e copiada pelas portas, com o
  padrão **bloquear**: sem rede, uma porta sem notícia da outra não abre. A saída de quem está entre as
  portas fica com uma botoeira de emergência que corta o eletroímã por fora da placa (checklist de bancada).
- **"Abrir" atrasado é recusado.** A porta só aceita o "abrir" da portaria se a portaria decidiu com um
  estado dela de até 2 s atrás. A portaria segura a outra porta até a liberada mostrar, num estado novo, que
  já resolveu aquele "abrir" ou que não o aceita mais, em vez de esperar um tempo fixo.
- **Relé desligado no fim do tempo de abertura mesmo com o programa parado** (temporizador próprio).
- **Cada build gera** `firmware.bin`, `firmware.factory.bin` e `release.txt`, com tamanho, folga e SHA-256.
- **Testes no PC** das regras do intertravamento, dos registros da NVS e do diário. O simulador roda o
  firmware das 3 placas com os dois perfis.

## Gravar pela primeira vez

Placa nova ou vinda da v7: grave pelo cabo e apague a flash antes. A tabela de partições mudou, e o OTA
não muda partições.

```powershell
pio run -e esp32-32e-2ch -t erase
```

```powershell
pio run -e esp32-32e-2ch -t upload
```

No DevKit da bancada, o ambiente é `esp32-devkit-4ch` (a porta COM11 está no `platformio.ini`). Se o
Windows bloquear o `pio.exe`, use o Python do PlatformIO:

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" -m platformio run -e esp32-32e-2ch -t upload
```

Sem o PlatformIO, grave o `firmware.factory.bin` no endereço `0x0` com o esptool ou a Flash Download
Tool da Espressif, depois de apagar a flash.

## Primeiro acesso

Em cada uma das 3 placas:

1. Ligue a placa. Sem Wi-Fi configurado, ela liga a rede própria `Interlock-XXXX` (XXXX é o fim do MAC,
   para diferenciar as placas), com a senha `interlock123`.
2. Conecte o celular ou o notebook nessa rede e abra <http://192.168.4.1>.
3. Entre com `admin` / `interlock123`. A página pede duas senhas novas: a da página (6 a 63 caracteres) e
   a da rede própria (8 a 63, sem acento). Nenhuma pode ser a de fábrica. Até trocar, a placa não aceita
   mais nada.
4. Siga o passo a passo da "Configuração inicial":
   1. **Chave do grupo** (em Sistema). Na primeira placa, clique em "Gerar uma chave", copie e guarde a
      chave antes de salvar: ela não aparece de novo. Nas outras duas, cole a mesma chave. A impressão de
      4 caracteres tem que ser igual nas 3.
   2. **Wi-Fi do prédio** (em Rede). Com IP fixo, fica fácil achar a página depois. As 3 placas precisam
      do mesmo grupo: deixe 1, a não ser que haja mais de um intertravamento na mesma rede.
   3. **Papel da placa** (em Sistema), por último: Portaria, Porta A ou Porta B. A placa reinicia já com a
      página do papel, e a rede própria passa a se chamar `Interlock-Portaria`, `Interlock-PortaA` ou
      `Interlock-PortaB`.
5. Crie as contas na página da portaria, marcando o que cada uma pode: abrir as portas pela página, ligar e
   desligar o bypass, mudar os tempos das portas e reiniciar as placas (dá para mudar depois na lista). Toda
   conta vê o painel e o registro e troca a própria senha; rede, regra "sem comunicação", firmware e contas são
   só do admin. As portas recebem a lista sozinhas, com as permissões, e a partir daí as senhas das portas são
   as da portaria.

Sem papel ou sem chave, a placa não conversa com as outras.

Faça o primeiro acesso logo depois de ligar a placa: enquanto a senha for a de fábrica, qualquer pessoa
perto dela pode entrar na rede própria e fazer o primeiro acesso antes.

## LED e botão BOOT

| LED | Quer dizer |
|---|---|
| aceso | Wi-Fi conectado |
| piscando devagar | sem Wi-Fi |
| piscando rápido | rede própria ligada |
| duas piscadas curtas por segundo | modo seguro |
| piscando muito rápido | BOOT apertado há 10 s: pode soltar |

Na placa `esp32-32e-2ch` o LED ainda não foi encontrado (ver o [documento da placa](docs/hardware/esp32-32e-2ch.md)).

**Botão BOOT:** segure de 10 a 30 s e solte. Volta a rede de fábrica, a senha de fábrica do admin e a da
rede própria, e o primeiro acesso pede de novo a troca. O papel, a chave do grupo, as outras contas e o
diário continuam. Mais de 30 s apertado não faz nada: em algumas placas o monitor serial segura o GPIO0.

**Padrão de fábrica completo:** em Sistema > Manutenção. Apaga papel, Wi-Fi, senhas, chave do grupo e
contas. O diário continua.

## Quando algo dá errado

| Situação | O que acontece |
|---|---|
| Programa travado por 15 s | O watchdog reinicia a placa. Reiniciando, o relé desliga e a porta trava |
| 4 reinícios seguidos por falha (erro no programa, watchdog ou queda de tensão) | Modo seguro: a placa não conversa com as outras, que a veem como sem comunicação e seguem a regra "sem comunicação". A página e o OTA continuam no ar. Sai pela página (Sistema) ou desligando da energia |
| Firmware novo instável | Ele só é confirmado depois de 60 s ligado e com um caminho para um OTA de correção: o Wi-Fi do prédio no ar, ou, com o roteador fora, a rede própria no ar (ela liga depois de 30 s sem Wi-Fi) e outra placa conversando pelo ESP-NOW. Numa placa sem Wi-Fi configurado basta a rede própria. Se a placa reiniciar antes disso, o bootloader volta ao anterior. Se em 5 min não houver nada disso, o próprio firmware volta. Se nem a volta funcionar, ele fica e o diário registra o erro |
| Memória fragmentada (maior bloco livre abaixo de 8 KiB por 1 min) | Reinício controlado, nunca com porta liberada ou buzzer tocando |
| Queda de tensão (brownout) | A placa reinicia, e o motivo aparece em Sistema e no diário. Confira a fonte |
| Registro da NVS estragado | Aquele grupo (rede, funcionamento, papel ou segredos) volta ao padrão de fábrica, e o diário registra |
| Lista de contas estragada | Não volta para a senha de fábrica, porque qualquer um na rede faria o primeiro acesso. A página fica bloqueada até alguém segurar o BOOT na placa. Na porta, a próxima cópia da portaria resolve sozinha |
| Reinício pedido (página, rede nova, firmware novo, memória) com a porta liberada | Espera a porta travar, no máximo 2 min: o reinício não trava a porta no meio de uma passagem |
| Portaria acabou de ligar, ou o Wi-Fi dela acabou de voltar | Ela só decide depois de ouvir a outra porta (até 5 s). Antes disso a porta nega, e a pessoa tenta de novo. Com a portaria no ar, a porta nunca decide sozinha. Na porta vale o mesmo quando ela decide sem a portaria |
| "Abrir" da portaria chega atrasado (rede lenta) | A porta recusa ("o comando chegou atrasado") e a pessoa tenta de novo: a portaria pode já ter liberado a outra porta |
| Programa da porta parado com ela liberada | O temporizador desliga o relé no fim do tempo de abertura mesmo assim; o watchdog reinicia a placa em 15 s |
| Wi-Fi caindo | O registro diz o motivo que o driver deu e o sinal naquela hora ("Wi-Fi caiu: BEACON_TIMEOUT (motivo 200), sinal -45 dBm"), e na volta quanto tempo ficou fora. `BEACON_TIMEOUT`/`NO_AP_FOUND`: a placa parou de ouvir o roteador (antena, fonte, interferência; sinal acima de -30 dBm é perto demais). `ASSOC_LEAVE`: esta placa saiu (troca de rede ou reinício). `AUTH_EXPIRE`, `ASSOC_EXPIRE`, `4WAY_HANDSHAKE_TIMEOUT`, `HANDSHAKE_TIMEOUT`: o roteador derrubou ou não completou a senha (confira WPA3/PMF, 802.11ax e economia de energia do roteador) |
| Página demora uns 5 s para atualizar, ou para de atualizar | Até a 8.0.0, uma conexão que o navegador abre e deixa parada segurava os pedidos da página por até 5 s. Desde a 8.0.1 a placa larga essa conexão em 0,5 s quando outro pedido está esperando, e a página desiste de uma consulta sem resposta em 5 s ("Sem resposta da placa") e tenta de novo. Os atrasos de 1 a 3 s que sobram são pacotes perdidos no Wi-Fi: confira o sinal das placas em Sistema |

## Atualização pela rede (OTA)

- **Pela página:** em Sistema > Firmware, escolha o `firmware.bin` e envie.
- **Pelo PlatformIO:** ambiente `esp32-32e-2ch-ota` (ou `esp32-devkit-4ch-ota`). Troque o `upload_port`
  pelo IP da placa (ou passe `--upload-port <IP>`) e crie a variável de ambiente `INTERLOCK_SENHA` com a
  senha do admin.

A placa recusa o firmware de outro modelo de placa (cada firmware leva a marca do perfil) e a atualização
com uma porta liberada, aberta ou em alarme. Até a 8.0.1, no Wi-Fi ruim, o curl podia acusar erro 56
("Connection was reset") depois dos 100% e mesmo assim a gravação ter dado certo: confira a versão em
Sistema. Mudou a tabela de partições? Então só pelo cabo, com erase.

## Arquivos de cada build

Ficam em `%USERPROFILE%\.pio-build\interlock-v9\<ambiente>\`, fora do projeto: o linker não consegue gravar
o `firmware.map` num caminho com acento, como "Códigos". Os outros projetos da Wires fazem igual.

| Arquivo | Para quê |
|---|---|
| `firmware.bin` | atualização pela rede |
| `firmware.factory.bin` | primeira gravação, no endereço `0x0` (bootloader, partições e firmware) |
| `release.txt` | versão, carimbo, tamanho, uso do slot e SHA-256 |

Na 8.0.3, o `firmware.bin` tem 1.085.584 bytes, 55,2% do slot de 1920 KiB. Acima de 90%, o build avisa.

## Testes

```powershell
pio test -e testes_pc
```

São 49 testes no PC: as regras do intertravamento e a anti-repetição das mensagens (27, inclusive a sessão
velha que já saiu da lista das antigas), os registros da NVS (9: CRC, magic, versão e tamanho errados, bit
trocado, bloco cortado, sem espaço) e o diário (13: volta na partição, setor apagado, gravação interrompida,
registro estragado, texto comprido, falha da flash, gravação que falha no meio).
Precisa de gcc e g++ no PATH (MSYS2/MinGW). O ambiente liga tudo estático (`scripts/testes_pc.py`) para
não depender das DLLs do compilador.

O [simulador](simulador/README.md) roda o firmware inteiro das 3 placas no PC, em 64 cenários, e serve as
páginas para ver sem placa nenhuma.

Antes de gravar nas placas: compile os dois ambientes, rode os testes, rode o simulador com os dois perfis
e confira `git diff --check`.

## Checklist de bancada

O que o PC não prova. Nenhum item foi testado com a v8 ainda. O que cada placa já validou em outros
projetos está no documento dela: [esp32-32e-2ch](docs/hardware/esp32-32e-2ch.md) e
[esp32-devkit-4ch](docs/hardware/esp32-devkit-4ch.md).

- [ ] **Saídas no boot:** com uma lâmpada no contato do relé, ligar a placa (também junto com a fonte do
      eletroímã), apertar EN, restaurar pelo BOOT e atualizar pela rede. O relé não pode dar pulso, e a porta
      fica travada o tempo todo.
- [ ] **Botoeira de emergência:** em cada porta, apertada com a placa ligada e com a placa desligada, solta o
      eletroímã (corta a alimentação dele por fora da placa) e a porta abre.
- [ ] **Polaridade:** em repouso, o eletroímã fica energizado e a sinaleira apagada. Na portaria, os buzzers
      ficam calados.
- [ ] **Queda de energia:** desligar e religar no meio de uma liberação. A porta volta travada, com o papel, o
      Wi-Fi e as contas.
- [ ] **Entradas com o fio real:** sensor (porta fechada = fechado; fio cortado = aberta), facial, botão e chave
      do bypass, com o comprimento de cabo da obra.
- [ ] **Brownout:** os dois relés ligando juntos com a fonte da obra, sem "queda de tensão" no último reinício.
- [ ] **Wi-Fi:** sinal na página com a placa dentro da caixa, no lugar da instalação.
- [ ] **Intertravamento com as 3 placas e o roteador da obra:** facial nas duas portas ao mesmo tempo; roteador
      desligado com cada regra (liberar e bloquear), mudada na portaria e conferida na página das portas;
      portaria desligada.
- [ ] **ESP-NOW sem o roteador (9.0.0):** roteador desligado da tomada: facial na A e logo na B (a B espera a
      A fechar), botões da portaria, buzzer de porta aberta, e a página de cada placa (pela rede própria)
      mostrando o ESP-NOW ativo. Religado, as 3 voltam ao Wi-Fi sozinhas, também com o roteador num canal
      novo, inclusive 12 ou 13. Este é o teste que decide se a v9 vai para campo; senão, fica a 8.0.3.
- [ ] **Busca de redes da página (9.0.0):** com uma porta liberada, "Procurar redes" na página de uma porta não
      deixa a portaria sem notícia dela, e o registro não mostra o ESP-NOW reiniciando.
- [ ] **Wi-Fi fraco (9.0.0):** com a placa a uns -80 dBm, desligar e religar o roteador: ela volta a
      associar (até 3,5 s por tentativa no mesmo canal) e o ESP-NOW segue durante a associação: as outras
      placas não a dão como sumida. Se ela não associar a tempo, anotar quanto tempo o Wi-Fi fraco pede. Depois de 24 h,
      a memória (mínimo e maior bloco) na página continua parecida com a da primeira hora.
- [ ] **Roteador sem DHCP (9.0.0):** com o DHCP do roteador desligado, a placa associa, espera 15 s e procura
      de novo, com o ESP-NOW funcionando entre as placas.
- [ ] **Porta forçada (9.0.0):** com 3 s em "Porta aberta sem liberação" (Funcionamento, página da porta),
      abrir sem liberação, e com a botoeira de emergência, dá o alarme na portaria em 3 s. Abrir até 2 s
      depois do fim de uma liberação não dá. Com 0 (padrão), o alarme vem no tempo de alarme.
- [ ] **Renovação no fim (9.0.0):** facial de novo no último instante da liberação, várias vezes seguidas: a
      porta nunca fica solta depois do tempo (temporizador do relé e laço na mesma seção crítica).
- [ ] **Rede própria com celular conectado (9.0.0):** com um celular na rede própria da placa, o roteador
      muda de canal; a placa continua achando o roteador e o celular volta a abrir a página.
- [ ] **OTA:** pela página e pelo ambiente `*-ota`; firmware de outro modelo é recusado. Com a porta liberada
      no fim do envio, a placa só reinicia depois que ela travar.
- [ ] **Rollback:** um firmware que trava de propósito volta sozinho para o anterior.
- [ ] **Modo seguro:** 4 reinícios seguidos por falha levam a ele, e ele sai pela página.
- [ ] **Botão BOOT:** 10 s restaura a rede e a senha; menos de 10 s ou mais de 30 s não faz nada.
- [ ] **Consumo:** corrente em repouso, com Wi-Fi e com os relés ligados, para dimensionar a fonte.

## Decisões do guia

| Seção do guia | Como ficou |
|---|---|
| Perguntas obrigatórias | OTA sim, com o cabo de reserva; flash de 4 MB; logs persistentes sim |
| Partições | [`config/particoes-4mb-ota.csv`](config/particoes-4mb-ota.csv): NVS de 20 KiB, dois slots de 1,875 MiB e `logs` de 128 KiB. Sem SPIFFS, LittleFS, FATFS, coredump ou factory |
| Logs | `diario.cpp`: partição crua, 1024 registros de 128 bytes, 32 por setor, com sequência, número do boot, hora e CRC. Grava em rotação e apaga o setor antes de entrar nele, então ficam de 992 a 1024 eventos. Registro com CRC errado é ignorado, e a gravação que falha no meio pula aquele lugar. Repetições seguidas viram um registro só, com a contagem. Nenhum segredo no texto |
| NVS | `registro_nvs.cpp`: cada grupo (rede, funcionamento, papel, segredos, contas) é um registro com magic, versão, tamanho e CRC. Só grava quando muda. Valores da página e da NVS conferidos contra faixa e tamanho |
| Memória | Memória livre, mínima e maior bloco no monitor serial a cada 10 min e na página; reinício controlado com a memória fragmentada |
| Build | `-Wall -Wextra` sem avisos; `release.txt` a cada build; aviso acima de 90% do slot |
| OTA | Rollback do bootloader; o firmware novo se confirma só estável e com rede; marca do perfil no arquivo; nada de atualização com porta liberada, aberta ou em alarme, e o reinício do firmware novo espera a porta travar |
| Saídas | O nível de desligado vai para o pino com `gpio_set_level` antes do `pinMode` (`Saida::iniciar`; o `digitalWrite` do Arduino 3.x não escreve num pino antes do `pinMode`); antes de reiniciar, tudo desliga (`colocarEmEstadoSeguro`); no DevKit, as saídas só existem depois de ler o papel |
| Observabilidade | Cada boot registra versão, carimbo, perfil, número do boot, motivo do reinício e MAC. A página mostra tudo em Sistema |
| Estabilidade | Watchdog de 15 s, brownout ligado, modo seguro, botão BOOT e padrão de fábrica pela página |
| Segurança | Ver abaixo |
| Concorrência | Tudo roda no `loop()`, numa tarefa só, sem interrupções. Nada é compartilhado entre tarefas |
| Relógio | Tempos pelo `millis()`, sempre comparando diferenças (seguro contra o estouro aos 49,7 dias; cenário 17 do simulador). Hora real por NTP só para o diário; sem NTP, o diário marca o tempo desde o boot |
| Testes | A lógica sem hardware (`intertravamento`, `sessao`, `diario`, `registro_nvs`, `crc32`) é testada no PC; o simulador roda o resto; o checklist de bancada está acima |
| Perfis | `config/boards/<perfil>/perfil.h`, `static_assert` no `config.h` contra pino proibido ou repetido, um documento por placa em `docs/hardware/` e um `main.cpp` só |
| Versão | `FW_VERSAO` no `platformio.ini`; carimbo do build (`scripts/carimbo.py`) na página e no diário |
| Configuração | Pinos e níveis no perfil; limites e tempos internos no `config.h`; o que muda em campo (papel, Wi-Fi, tempos, contas) na NVS pela página; segredos só na NVS |

**Segurança.** As senhas das contas ficam na NVS como PBKDF2-SHA256 com sal. O login trava 30 s para o IP
que errou a senha 5 vezes em 1 minuto (20 erros de vários IPs travam para todos). A sessão expira depois
de 12 h sem uso e acaba quando a senha da conta muda; cada conta tem no máximo 3 sessões. As mensagens
entre as placas são assinadas com HMAC-SHA256 e a chave do grupo. A proteção contra mensagem repetida usa
sessão, sequência e um desafio que muda a cada sessão nova aceita. O destino vai dentro da parte assinada:
um "abrir" para uma porta nunca é aceito pela outra. A senha de fábrica é a mesma em todas as placas e está
neste README, mas não serve para nada além do primeiro acesso, que obriga a trocar. Com o admin da portaria
na senha de fábrica, a lista de contas não vai para as portas.

**ESP-NOW (9.0.0).** O estado, os pedidos, os comandos e as respostas vão por UDP e também por ESP-NOW
(broadcast direto entre as placas, sem roteador), com os mesmos bytes assinados; a cópia que chega pelo segundo
caminho é descartada pela anti-repetição. Com o roteador fora do ar, as placas continuam se falando e a
portaria continua mandando. A lista de contas, a página e o OTA seguem só pela rede do roteador.
- Use um único ponto de acesso de 2,4 GHz por intertravamento (o ESP-NOW anda no canal dele).
- Sem o roteador, cada placa fica no último canal em que se conectou (gravado na NVS; canal 1 antes da primeira
  conexão) e procura o roteador um canal por vez, cada 0,55 s: 30 ms sem resposta (até 120 ms se ele
  responder). Nesse tempo ela não ouve as outras; os comandos são repetidos e passam. Depois de uma queda, a
  procura começa pelo canal em que estava.
- País do Wi-Fi: Brasil, canais 1 a 13 (antes, sem o roteador, só 1 a 11). Para outro país, mude PAIS_WIFI em
  rede_wifi.cpp.
- Se o roteador voltar em outro canal, cada placa muda quando o encontra. Na troca, podem faltar estados por
  alguns segundos, e vale a regra "sem comunicação".
- Sem o roteador, "Procurar redes" na página fica desligado (digite o nome da rede): as duas procuras se
  atrapalhariam. Durante o corte, a página da portaria abre pela rede própria dela, no mesmo canal (a
  rede própria só é desligada para trocar de canal se tiver alguém conectado).
- Uma placa da 8.0.x junto com placas da 9.0.0 conversa só por UDP (ela não tem ESP-NOW).

**Limites conhecidos.**

- A página e o OTA usam HTTP sem criptografia. Quem estiver na rede do prédio e conseguir escutar o tráfego
  vê senha e cookie. Por isso, as placas devem ficar numa rede só delas.
- A regra "sem comunicação" é uma só, a da portaria, e o padrão é bloquear: sem rede, quem está entre as
  portas sai pela botoeira de emergência. Com "Liberar", as duas portas podem abrir juntas sem rede (desde a
  9.0.0, não nos primeiros 35 s depois de a outra sumir aberta ou destravada, nem nos primeiros 65 s depois de
  ligar sem ter ouvido a outra). Cada porta guarda a última
  regra que recebeu: mudada com uma porta fora do ar, ela só fica sabendo quando voltar. Em modo seguro, a
  placa não avisa o próprio estado às outras e, desde a 9.0.0, não abre pela regra "liberar".
- Um repetidor de Wi-Fi que troca os endereços (modo NAT ou "WISP") faz o IP anunciado no estado ser
  diferente do IP de origem: as placas não aprendem o IP umas das outras e mandam tudo por broadcast.
  Funciona, mas com menos garantia de entrega. Use o repetidor em modo ponte, ou sem repetidor.
- Sem a portaria, as portas decidem cada uma por si. Desde a 9.0.0 elas se ouvem pelo ESP-NOW mesmo com o
  roteador fora, então a regra "bloquear" não as trava: duas pessoas nas duas portas dentro do tempo de uma
  mensagem (dezenas de ms) soltam as duas por um instante, e a B cede e trava. Exclusão estrita sem a portaria
  pediria um aviso de intenção com espera nas duas portas (não feito).
- O eletroímã não é supervisionado: a placa sabe do relé, não se o ímã tem energia. Com a botoeira de
  emergência apertada, ou a fonte do ímã desligada, a página mostra "travando" com a porta solta (desde a
  9.0.0, a porta aberta assim dá o alarme na portaria em 3 s). Um ímã
  com contato de estado, ou um segundo contato na botoeira, ligado numa entrada livre resolveria (não feito).
- As entradas são contato seco para o GND, sem supervisão do fio: o fio do sensor rompido parece porta
  aberta (seguro), mas em curto parece porta fechada, e a chave do bypass em curto liga o bypass.
  Resistores de fim de linha resolveriam (o sensor, no GPIO 32, pode ler isso; o GPIO 25 não, porque o
  ADC2 não funciona com o Wi-Fi ligado).
- Com o programa parado (página com um cliente lento, gravação na flash, OTA), a placa para de avisar o
  estado, e as outras a veem sem comunicação depois de 5 s. O relé desliga no fim do tempo de abertura
  mesmo assim, e o watchdog reinicia a placa em 15 s.
- Sem a portaria, as duas portas decidem cada uma por si. Dois pedidos no mesmo instante podem liberar as
  duas, e uma delas trava de novo em milissegundos (cenários 10 e 18 do simulador). Se a porta já tiver
  sido aberta, ela fica como está.
- A notícia de uma porta vale por 5 s. Se um aviso de "abri" se perder no Wi-Fi, a outra porta pode ser
  liberada com base num estado de até 5 s atrás.
- O firmware novo se confirma com 60 s estável e com a rede no ar (o Wi-Fi do prédio; com o roteador fora, a
  rede própria junto com outra placa conversando; numa placa sem Wi-Fi configurado, só a rede própria). Um defeito que só quebre a comunicação entre as placas não volta
  sozinho, mas a página e o OTA continuam no ar para corrigir.
- Duas placas com o mesmo papel só geram um aviso (página e diário). O sistema não para por isso.

**Secure Boot e criptografia da flash: não ligados na v8.** Os dois queimam eFuses de forma irreversível e
exigem guardar as chaves de assinatura: perdida a chave, a placa não aceita mais firmware nenhum. O risco
que fica: quem abrir a caixa e ligar um cabo na serial consegue ler a NVS (Wi-Fi, senha da rede própria e
chave do grupo) e gravar outro firmware. Com a caixa aberta, porém, já dá para soltar o eletroímã direto.
Mantenha as placas em caixa fechada e reavalie antes de uma produção em série.

### Itens do guia não aplicados

| Item | Motivo |
|---|---|
| Bluetooth desligado no sdkconfig | Mudar o `custom_sdkconfig` recompila as bibliotecas do framework (uns 15 min) e as deixa diferentes das do nexus-alarm-node, que usa a mesma plataforma. O firmware não chama nada de Bluetooth (o código não entra no binário), e o Arduino devolve a memória do controlador no boot |
| Secure Boot e criptografia da flash | Ver acima |
| Uma pasta em `lib/` por responsabilidade | O firmware é pequeno: cada responsabilidade é um par `.cpp`/`.h` em `src/`, com a lista no começo do `main.cpp` |
| `config/environments/` | Os 4 ambientes (2 placas, cabo e rede) cabem no `platformio.ini` |
| Testes com 1, 2, 4 e 32 canais | O número de saídas é fixo em cada papel. Os dois perfis passam pelo simulador |
| Energia e térmica | A placa fica na tomada e sempre conectada; o guia manda não gastar tempo aqui. CPU em 240 MHz, sem sleep |

## Compatibilidade

| Versão | NVS | Partições |
|---|---|---|
| 8.0.0 | Formato novo (registros com magic, versão 1 e CRC). Nada da v7 é aproveitado | Mudaram: grave pelo cabo, com erase |
| 8.0.1 | Igual à 8.0.0 | Iguais: pode ir pela rede (OTA). Protocolo igual: convive com a 8.0.0 |
| 8.0.2 | Igual à 8.0.0 | Iguais: pode ir pela rede (OTA). Protocolo igual: convive com a 8.0.0 |
| 8.0.3 | Igual à 8.0.0 | Iguais: pode ir pela rede (OTA). Protocolo igual: convive com a 8.0.0 |
| 9.0.0 | Igual à 8.0.0 | Iguais: pode ir pela rede (OTA). Protocolo compatível: campos a mais que a 8.0.x ignora (`res` no estado da porta, `ip` no estado de todas) |

Da 8.0.3 para a 9.0.0, atualize a portaria primeiro: uma portaria 8.0.3 mostra "motivo desconhecido" para a
recusa nova (13) de uma porta 9.0.0. No primeiro boot da 9.0.0 a placa ainda não tem o canal salvo e procura o
roteador a partir do canal 1 (alguns segundos a mais, uma vez).

Use a mesma versão nas 3 placas. Misturar só vale por pouco tempo, durante a atualização (uma placa de cada
vez), e só entre versões que a tabela diz que convivem. As mensagens mudaram durante a 8.0.0 (`ref`, `cmd`,
`vel` e `sc`), antes de qualquer placa ir para campo. Uma mudança que uma versão velha entenderia pela metade
pede subir o `ITL1` das mensagens.

Um dado novo para gravar? Ponha numa chave nova e deixe o registro da 8.0.3 como está, como na 9.0.0
(`forcada` ao lado de `oper`, `negadas` ao lado de `lista`): voltar para a 8.0.3, antes ou depois de alguém
salvar, encontra os registros dela e não perde nada. Se precisar mudar um registro, suba a versão dele
(`VERSAO_*` em `configuracao.cpp` e `contas.cpp`), leia também a anterior e anote aqui, ou a placa volta ao
padrão daquele grupo. Nunca suba a versão das contas sem ler a anterior: lista inválida bloqueia o admin.
Na 9.0.0 as permissões das contas ficam em `negadas` (o que cada conta não pode, pelo nome, com a versão da
lista em que foram gravadas); a `lista` segue com nível 0 ou 1, como a 8.0.3 manda às portas. Versões
diferentes (a 8.0.3 mudou a lista, ou a flash falhou entre as duas gravações): a porta pede a cópia da
portaria, a portaria grava uma versão nova, e nenhum usuário pode nada até o admin marcar (falha fechada:
por nome, uma permissão que falhou ao ser dada voltaria depois do reinício). Na cópia para as portas elas vão num campo `p` no fim,
que a 8.0.3 ignora: durante a atualização, uma porta ainda na 8.0.3 deixa todas as contas fazerem tudo, como
antes, e uma portaria que volte para a 8.0.3 manda listas sem `p` (as portas 9.0.0 liberam tudo). Mudou a tabela de partições? Suba o MAJOR e anote que é pelo cabo.

## Changelog

### 9.0.0 (em desenvolvimento, desde 2026-12-10)

Roteador fora do ar:
- ESP-NOW como segundo caminho entre as placas (ver "ESP-NOW" em Decisões). Com o roteador caído, o
  intertravamento, os botões da portaria e o buzzer continuam; antes cada placa ficava isolada e valia a regra
  "sem comunicação". Sem o roteador, cada placa fica no último canal e procura o roteador um canal por vez
  (antes, uma procura em todos os canais a cada tentativa, que deixava o rádio fora por uns 2 s).
- A mensagem de cada tipo (estado, pedido, comando, contas) mais velha que a última aceita é ignorada, e só o
  estado abre uma sessão nova: com dois caminhos, a ordem de chegada pode trocar.
- O IP de cada placa vem só do UDP e é esquecido depois de `SEM_COMUNICACAO_MS` sem UDP (os envios diretos
  passam a broadcast).
- A página mostra o canal e se o ESP-NOW está ativo.

Prevenções (análise de falhas do Kiro, conferida no código e no simulador):
- Porta aberta sem ter sido liberada (forçada, botoeira de emergência, eletroímã sem força, relé colado, ou já
  aberta quando a placa liga) pode dar o alarme na portaria antes do tempo de alarme: campo "Porta aberta sem
  liberação" em Funcionamento, na página da porta. Vem desligado (0: o alarme vem no tempo de alarme, como na
  8.0.3); quem quiser o alarme rápido põe, por exemplo, 3 s. Abrir até 2 s depois de travar ainda conta como a
  mesma passagem (`TOLERANCIA_FIM_LIBERACAO_MS`). O campo fica numa chave própria (`forcada`); o registro
  de funcionamento segue o da 8.0.3, e atualizar ou voltar para ela não perde os tempos nem a regra.
- Buzzer da portaria: uma porta que some em alarme (placa sem energia, rádio cortado) segue tocando; uma que
  some aberta dá um toque curto a cada 2 s. Nos dois casos, até ela voltar a comunicar (reiniciar a portaria
  também cala). Antes o buzzer calava, como se a porta tivesse fechado.
- Regra "liberar": se a outra porta sumiu aberta ou destravada, espera 30 s (`SEGURAR_OCUPADA_MS`, ou o tempo
  que faltava da liberação dela, se for maior) antes de
  soltar esta, porque a placa pode ter caído no meio de uma passagem. Motivo novo: 13.
- Em modo seguro, a porta não abre pela regra "liberar" (ela não fala com ninguém; com as outras duas no ar,
  seria uma porta solta). Quem está entre as portas sai pela outra, que a vê sem comunicação.
- Facial, botão da porta ou botão da portaria acionado por mais de 10 s (fio em curto, leitor travado) vai
  para o registro, e a volta ao normal também. Antes aquele acesso parava de funcionar sem aviso.
- A porta UDP que não abriu ao ligar é tentada de novo a cada 5 s.

Revisão do Kiro (GPT) das correções acima:
- A porta que pediu, ficou sem resposta e decidiu sozinha (a portaria saiu do ar no meio) avisa o resultado
  dessa decisão; antes avisava "a portaria não respondeu", e a portaria registrava que ela não tinha aberto.
- Antes de reiniciar, a fila inteira do registro vai para a flash (antes, só 4 eventos).
- O formulário "Funcionamento" só acompanha uma mudança feita em outra sessão se a pessoa não tiver mexido nele.

Revisão do Codex das correções acima:
- O temporizador de reserva do relé (outro núcleo) e a liberação passam pela mesma seção crítica, e o laço
  não religa mais o relé a cada volta. O religar podia cair logo depois do corte do temporizador e, com o laço
  parado em seguida, deixar a porta solta além do tempo.
- A portaria não manda um segundo "abrir" para a mesma porta enquanto o primeiro espera resposta: a porta
  recusaria o segundo, e essa recusa tirava a reserva do primeiro (a portaria podia soltar a outra porta).
- Toda liberação, inclusive a decidida sem a portaria, conta para recusar um "abrir" atrasado.
- Regra "sem comunicação" que a flash não gravou é gravada de novo no próximo estado da portaria.
- Páginas: resposta cortada não conta como sucesso; o bloco do buzzer mostra junto quem toca e quem está sem
  notícia; o aviso de reiniciar a portaria diz o que acontece com as portas; o passo 2 do primeiro acesso só
  fica pronto conectado na rede salva.

Revisão do Kiro (Opus) do ESP-NOW:
- A cópia UDP que chega depois da do ESP-NOW (o roteador segura broadcast) ensina o IP de novo. Antes, o IP
  sumia em 5 s e todo o UDP, até a lista de contas, ia por broadcast (cenário 35 falha sem).
- Canais 12 e 13 sem o roteador (país BR); canal salvo só de 1 a 13; a busca recomeça pelo canal do roteador.
- Sem confirmação de envio em 250 ms, o ESP-NOW reinicia na hora (antes, 5,75 s parado).
- Associada sem IP por 15 s: desconecta e procura de novo, como na 8.0.3.
- Registro: perdas do ESP-NOW, falha de canal e mensagem com outra chave (outro Interlock no alcance) avisam
  no máximo uma vez por hora ou por sequência, em vez de a cada minuto: o registro guarda uns 1000 eventos.

Revisão do Kiro (GPT) das prevenções:
- Uma liberação depois de a porta abrir forçada não apaga o alarme rápido (só fechar apaga).
- Os 2 s de tolerância depois de travar valem só no fim normal da passagem (tempo acabou ou abriu e
  fechou): a porta que cede num conflito ou com o bypass desligado e abre logo depois é forçada.
- Regra "liberar", a outra porta ocupada por 35 s também quando: um "abrir" para ela ficou sem resposta
  nem estado novo (ela pode ter aberto antes de sumir); a placa acabou de ligar sem nunca ter ouvido a
  outra (65 s desde a revisão do Kiro mais abaixo); ou só a porta sabia que a outra sumiu aberta (agora
  ela recusa o "abrir" da portaria também).
- A página compara o aviso de "liberar" com o valor atual da placa, mesmo com o formulário mexido.

Revisão do Codex do ESP-NOW:
- A recusa de um "abrir" não tira mais a reserva da porta na portaria; quem tira é o estado dela, que vem
  logo atrás. Com o primeiro "abrir" sem resposta, um segundo era recusado como atrasado e a recusa soltava
  a outra porta, com as duas destravadas (cenário 41 falha sem).
- Porta em alarme que reinicia ainda aberta: o buzzer da portaria segue até ela fechar (antes, parava uns
  segundos).
- WiFi.begin recusado na hora não segura mais o ESP-NOW por 3 s.

Revisão do Kiro (Opus) das correções da noite:
- O alarme que a portaria segura para a porta reiniciada aberta não vale com a porta liberada: perdido o
  estado "fechada" depois de um alarme, a passagem seguinte tocava o buzzer até a porta fechar (cenário 43).
- A cópia UDP repetida de uma mensagem só preenche um IP vazio ou confirma o mesmo. Antes, alguém na rede
  que reenviasse por UDP o que viu pelo ESP-NOW passava a receber os pedidos dirigidos (cenário 44).
- Regra "sem comunicação" que a flash não gravou: a porta tenta de novo uma vez por minuto, não a cada
  estado da portaria (cenário 45). Cada tentativa que falha pode segurar o laço.
- Os 15 s de espera pelo DHCP contam do fim da associação, não do começo da busca.
- A busca de redes da página também segura os envios do ESP-NOW (antes ele reiniciava várias vezes nela).
- WiFi.begin recusado fica no registro, uma vez por sequência de recusas.
- Simulador: 5 cenários novos propostos pelo Kiro (GPT), que já passavam: porta que reinicia liberada e aberta,
  portaria que reinicia no meio de um pedido, roteador voltando em outro canal no meio de uma passagem, cada
  caminho (UDP ou ESP-NOW) sozinho, placa que liga com o facial acionado. O 45 também reinicia a porta
  isolada e confere que a regra gravada vale.

Revisão do Codex das correções da noite:
- O estado leva, assinado, o IP de quem mandou. Uma cópia UDP de outro IP não ensina o IP nem com ele vazio
  (antes, logo depois de ligar, quem reenviasse o que viu pelo ESP-NOW passava a receber os envios
  dirigidos), e uma cópia do IP certo troca um IP velho na hora (DHCP mudou o IP; antes esperava 5 s).
- Regra "liberar": a espera pela outra porta que sumiu liberada cobre o tempo que faltava da liberação dela
  (até 60 s), não só 30 s; com um "abrir" sem resposta, cobre o maior tempo de abertura (60 s; ver a auditoria
  do Kiro GPT mais abaixo).
  Antes, com 60 s de abertura e a A sem rádio, a B abria aos 35 s com a A ainda solta (cenários 51 a 53).
- "Procurar redes" é recusado com uma porta liberada, aberta ou em alarme, e fica 120 ms por canal (eram
  300): menos tempo com o rádio fora do canal das outras placas.
- Texto do motivo 13: "pode estar aberta ou destravada".

Revisão do Kiro (Opus) contra a 8.0.3, com o roteador no ar:
- O "abrir" do porteiro que chega com a porta já liberada pelo pedido dela (os dois juntos) renova a
  liberação, como na 8.0.3; antes voltava "o comando chegou atrasado" com a porta aberta (cenário 54). Com a
  porta já travada de novo, segue recusado.
- Associação no mesmo canal: o ESP-NOW segue funcionando (antes ficava parado) e o prazo vai a 4 s (eram
  3 s; a 8.0.3 dava 15 s; 3,5 s desde a revisão seguinte). Num canal novo continuam 3 s com o ESP-NOW parado.
- Quadros ESP-NOW de outros aparelhos (sem "ITL1|") nem entram na fila; o aviso de perdas do ESP-NOW só
  aparece a partir de 100.

Revisão do Kiro (Opus) dessas duas revisões:
- Regra "liberar": a placa que liga sem nunca ter ouvido a outra porta espera 65 s (o maior tempo de
  abertura, 60 s, mais 5 s), não 35 s. Ela não sabe se a outra foi liberada logo antes, com 60 s de
  abertura. Antes, a portaria ou a porta que reiniciasse no meio dessa liberação soltava a outra aos 35 s
  (cenários 55 e 56).
- Depois de uma placa mandar o IP assinado na sessão, só o estado dela ensina o IP: um pedido ou uma resposta
  reenviados por outro IP não ensinam mais, nem com o IP vazio (cenário 44).
- Associação no mesmo canal: 3,5 s, não 10 s. Se o driver não achar o roteador no canal e procurar nos
  outros, as outras placas não chegam a dar esta como sumida (5 s, contando 1 s desde o último estado; um
  static_assert confere a conta). O OTA só é recusado na associação num canal novo.
- Uma mensagem grande demais para o ESP-NOW vai para o registro (uma vez). O estado da porta tem 226 bytes
  mais a versão no pior caso, de 250: uma versão (`FW_VERSAO`) com mais de 15 caracteres não compila.
- A porta que acabou de ligar sem ouvir a outra não segura o "liberar" que a portaria aprovou: ela não tem
  memória da outra, e a portaria tem (e segura pela dela). Antes, com a B morta, a A que reiniciava recusava
  tudo por 65 s mesmo com a portaria sabendo que a B não estava ocupada (cenário 57). Sozinha, sem a portaria,
  a porta segue esperando os 65 s.

Auditoria final do Kiro (GPT), todos os caminhos que soltam um relé:
- Regra "liberar": com um "abrir" sem resposta nem estado novo, a portaria segura a outra porta pelo maior
  tempo de abertura (65 s), não pelo último que a porta anunciou: ele pode ter mudado na página da porta e o
  estado novo se perdido (cenário 58). O campo `tab`, que só servia para isso, saiu do estado. O cenário 38
  passa a esperar 65 s.
- Revisto e mantido: a regra "liberar" deixa as duas portas abrirem sem comunicação (é a escolha dela, ver
  Limites conhecidos); o bypass que desliga com as duas portas abertas não corta os relés (o ímã não segura
  porta aberta e cada uma trava ao fechar; cortar daria alarme de porta forçada); um "abrir" atrasado da
  portaria de antes de ela reiniciar só soltaria a A dentro de uns 50 ms depois de a B abrir, e as portas se
  resolvem em milissegundos como no limite dos dois pedidos no mesmo instante.

Revisão do Codex da lógica do intertravamento:
- Um estado da porta preso na rede, de antes de um "abrir" da portaria, não apaga mais esse "abrir" quando ele
  ficou sem resposta. Antes, se os estados da A se perdessem por mais de 5 s e um velho chegasse depois, a
  portaria achava a A travada e soltava a B, até com a regra "bloquear" (cenário 59). Agora a reserva só acaba
  com um estado que prove que o "abrir" foi resolvido (`cmd` ou `vel`), como a reserva normal.

Achados de uma revisão da 8.0.3 (Codex, Kiro, simulador), conferidos no código:
- Bypass desligado volta a valer na hora, também para as portas liberadas com ele: com as duas liberadas e
  fechadas, a B cede; com uma aberta, a outra trava. Um "abrir" com bypass que chega depois de ele desligar
  (ou com a portaria sem notícia) vale como abertura normal e passa pelo intertravamento. Antes as duas
  seguiam liberadas até o tempo acabar.
- Um "abrir" da portaria preso na rede enquanto a porta abria por pedido próprio (facial) podia chegar
  depois que a portaria já tinha soltado a outra porta e liberar as duas (o simulador reproduziu). Agora a
  porta recusa um "abrir" decidido antes da última vez que ela resolveu um pedido ou comando.
- A portaria mostra quando a porta não abriu um pedido que ela tinha liberado (a porta viu a outra antes,
  ou a resposta chegou tarde). Antes mostrava "Liberada".
- Nenhuma conta aceita a senha de fábrica (antes o admin podia pôr a de fábrica em qualquer conta, inclusive
  na dele, e a placa voltava ao primeiro acesso).
- A regra "sem comunicação" só aceita 0 ou 1 (um pedido sem o campo virava "liberar").
- O reinício (página, OTA, rede, papel) espera a porta fechar e travar, no máximo 2 min; antes esperava só
  travar. Os eventos dos últimos instantes são gravados na flash antes de reiniciar. O padrão de fábrica
  apaga de novo na hora de reiniciar (algo podia gravar a regra ou as contas nos 5 s de espera).
- O temporizador de reserva do relé não deixa mais uma renovação sem relé (o laço religa). Sem o
  temporizador, a placa avisa no registro. A porta registra quando liga com o sensor aberto.
- Página da porta: "já tem um pedido esperando a portaria" em vez de "pedido enviado" repetido; o bypass só
  aparece ligado com a portaria comunicando.
- Páginas: erros de rede em português; o aviso "Reiniciando" não some mais com uma consulta em andamento;
  confirmação ao mudar a regra para "liberar"; o formulário de funcionamento acompanha uma mudança feita em
  outra sessão; "Minha senha" pede a senha nova duas vezes; o bloco do buzzer diz "sem notícia da Porta X"
  quando uma porta some; textos de confirmação do reinício e da rede.
- Página: a aba Registro desiste de uma consulta sem resposta em 5 s, como a do estado (com o Wi-Fi caindo no
  meio, ela parava de atualizar), e não marca como lidos eventos que chegaram durante a consulta.
- Permissões por conta: ao criar uma conta (e depois, na lista), o admin marca o que ela pode fazer na página:
  abrir as portas, ligar e desligar o bypass, mudar os tempos das portas e reiniciar as placas. As portas
  recebem com a cópia das contas e recusam o pedido sem a permissão ("Sua conta não tem permissão"); a página
  esconde os botões. As contas que já existiam seguem podendo tudo. A troca vai para o registro.
  Ficam numa chave própria, e a lista de contas segue a da 8.0.3 (voltando o firmware, as portas aceitam).
  A cópia das contas é recusada se outra conta além do admin vier com nível de admin (nenhum firmware manda).
  Permissões e lista de versões diferentes (porta atualizada da 8.0.3 depois de o admin mudar as permissões,
  portaria que voltou para a 8.0.3 e mudou a lista, flash que falhou no meio) se acertam sozinhas: a porta
  pede a cópia, a portaria grava versão nova, e nenhum usuário pode nada até o admin marcar.
- Intertravamento (vinha da 8.0.3): a portaria guarda separadas a reserva do pedido da própria porta e a do
  "abrir" do porteiro. Antes, o porteiro apertar o botão A junto com o facial da A punha uma no lugar da outra:
  a A recusar o botão soltava a reserva, e a B podia ser liberada com a resposta do pedido da A ainda a
  caminho (as duas soltas por uns 30 ms, até a B travar sozinha). Cada reserva só acaba com a prova dela
  (cenários 25, 65 e 66): com um "abrir" do porteiro preso na rede, a outra porta espera uns 2 s a mais.
- A portaria não libera nada nos primeiros 2 s depois de ligar: um "abrir" mandado antes de ela reiniciar ainda
  vale numa porta que não trocou para a sessão nova, e a portaria nova não sabe dele (cenário 68).
- Salvar Funcionamento com a flash falhando no meio não deixa mais a regra "sem comunicação" ou os tempos
  novos para depois do reinício (a página tinha dito "nada mudou"): o alarme de porta forçada grava primeiro.
- Botão BOOT com a flash falhando: o registro diz o erro e a placa não reinicia (antes dizia "restauradas",
  reiniciava e voltava a senha de antes). A senha de fábrica do admin vale até reiniciar; a rede segue a de
  agora; dá para tentar de novo.
- O firmware novo de um OTA também é confirmado com o roteador fora ou caindo: com a rede própria no ar (para
  um OTA de correção) e outra placa conversando pelo ESP-NOW. Antes, só com o Wi-Fi no ar; em 5 min sem Wi-Fi
  ele voltava para o anterior.
- O registro diz por que o Wi-Fi caiu (motivo do driver e sinal), quantas quedas houve desde que a placa ligou
  e, na volta, quanto tempo ficou fora. Antes dizia só "Wi-Fi caiu".
- Simulador: cenários novos (bypass desligando com as duas liberadas; "abrir" preso durante um pedido
  próprio; resposta da portaria perdida; 59 a 67, dos achados de 11/12). Servidor de teste das páginas com as validações do firmware.

### 8.0.3 (2026-12-10)

- Bypass: a chave e o botão da página mandam no mesmo bypass, e vale o último comando. A página desliga o
  bypass mesmo com a chave ligada, e mexer na chave liga ou desliga de novo. O botão da página mostra o
  estado do bypass, venha de onde vier. Antes eram dois bypass somados: com a chave ligada, a página não
  conseguia desligar. Ao ligar, a portaria segue a posição da chave.

### 8.0.2 (2026-12-10)

- A placa espera 5 s, em vez de 1,5 s, antes de reiniciar. No Wi-Fi ruim, a resposta do OTA se perdia
  no reinício, e a gravação parecia ter falhado mesmo tendo dado certo.
- Depois de pedir um reinício, a página só recarrega quando a placa já reiniciou (a sessão some). Antes
  podia recarregar com a placa ainda no ar, prestes a reiniciar.
- Build: o carimbo de data e hora só recompila `main.cpp` e `web.cpp`. Antes recompilava o firmware
  inteiro a cada minuto, uns 100 s por build e por placa no OTA.

### 8.0.1 (2026-12-10)

- A página não espera mais até 5 s quando o navegador deixa uma conexão aberta sem pedido: a placa larga
  essa conexão em 0,5 s se outro pedido estiver esperando.
- A página desiste de uma consulta sem resposta em 5 s e tenta de novo, em vez de parar de atualizar.

### 8.0.0 (2026-12-10)

- O mesmo firmware serve para as 3 placas do mesmo modelo; o papel é escolhido na página.
- Primeiro acesso obriga a trocar a senha de fábrica do admin e a da rede própria.
- A chave do grupo é posta pela página, em cada placa, e nunca aparece de novo.
- Diário de eventos na flash: os eventos mais recentes (até 1024) continuam depois de faltar energia.
- Toda mudança de configuração fica no diário com quem mudou, o valor de antes e o novo.
- Firmware novo volta sozinho ao anterior se não ficar estável, e o reinício dele espera a porta travar.
- Mensagens entre as placas com o destino dentro da parte assinada e com um desafio contra repetição.
- Login travado por IP; a sessão acaba quando a senha da conta muda.
- Modo seguro depois de 4 reinícios seguidos por falha.
- A placa recusa firmware de outro modelo de placa.
- Regra "sem comunicação" única, na portaria e só pelo admin, com o padrão bloquear; botoeira de emergência
  no checklist.
- A porta recusa o "abrir" atrasado da portaria, e a portaria solta a outra porta pelo estado novo da
  liberada, não por um tempo fixo.
- Relé desligado por um temporizador no fim do tempo de abertura, mesmo com o programa parado.
- No perfil `esp32-devkit-4ch`, os buzzers da portaria passam para os GPIO 18 e 19.
- Suporte à placa de 2 relés com fonte de 90-250 V AC.

## Estrutura

```text
config/boards/<perfil>/perfil.h   pinos e níveis de cada modelo de placa
config/particoes-4mb-ota.csv      tabela de partições
include/config.h                  limites e tempos do firmware, conferência do perfil
src/                              o firmware (lista dos módulos no começo do main.cpp)
scripts/                          carimbo do build, páginas comprimidas, release.txt, link dos testes
test/                             testes no PC (pio test -e testes_pc)
simulador/                        as 3 placas no PC e o servidor das páginas
docs/hardware/                    um documento por placa
ferramentas/                      geração da logo das páginas
```
