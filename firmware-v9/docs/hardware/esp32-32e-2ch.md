# esp32-32e-2ch: placa ESP32 de 2 relés com fonte 90-250 V AC

Perfil: [`config/boards/esp32-32e-2ch/perfil.h`](../../config/boards/esp32-32e-2ch/perfil.h).
Ambientes: `esp32-32e-2ch` (cabo) e `esp32-32e-2ch-ota` (rede).

## Identificação

- Placa GXTH/LC de 74,3 x 48,1 mm, versão AC: fonte de 90-250 V AC na própria placa (transformador
  amarelo, borne de 2 vias da rede embaixo à direita, relés em cima à direita). A versão DC 5-60 V tem
  outro desenho e não usa este perfil.
- Módulo ESP32-WROOM-32E com 4 MB de flash (`board = esp32dev`).
- 2 relés SRD-05VDC-SL-C nos GPIO 16 e 17, que ligam em HIGH.
- Botões IO0 (BOOT) e EN na borda esquerda, ao lado da barra de pinos de 2 x 10.
- É a mesma placa do nexus-alarm-node (`docs/hardware/esp32-32e-2ch.md` daquele projeto).

## Pinos

| GPIO | Porta (A ou B) | Portaria | Onde liga |
|---|---|---|---|
| 32 | sensor da porta | botão "abrir A" | barra esquerda; borne 32 da placa de bornes |
| 33 | leitor facial | botão "abrir B" | borne 33 |
| 25 | botão de abertura | chave do bypass | borne 25 |
| 26 | livre | buzzer da porta A | borne 26 |
| 27 | livre | buzzer da porta B | borne 27 |
| 16 | relé 1: eletroímã (contato NF) | livre | bornes do relé 1 |
| 17 | relé 2: sinaleira puxe/empurre | livre | bornes do relé 2 |
| 0 | botão BOOT: restaurar a rede | igual | botão IO0 |

- **Entradas:** contato seco entre o pino e o GND, com o pull-up interno. A
  [placa de bornes](../../../placa-bornes/README.md) acrescenta, em cada entrada, um pull-up de 10 k,
  um resistor de 1 k em série e 100 nF para o GND, para os fios compridos.
- **Sensor da porta:** magnético NA, fechado pelo ímã: porta fechada = LOW. Fio rompido aparece como
  porta aberta, que é o lado seguro, porque bloqueia a outra porta.
- **Eletroímã no contato NF do relé 1:** relé desligado = ímã energizado = porta travada. Com a placa
  sem energia, reiniciando ou travada, o relé desliga e a porta trava.
- **LED de estado:** não foi encontrado nesta placa (`PINO_LED -1`). O anúncio fala em um LED
  programável, e o nexus-alarm-node e o ESPHome citam o GPIO23. Achando, é só pôr o pino no perfil.
  Sem LED, não há como ver o estado da rede nem o aviso de "pode soltar" do botão BOOT.

## Restrições elétricas

- A lógica é de 3,3 V. Nunca ligue 5 V, 12 V ou 24 V num GPIO: as entradas são só contato seco para o GND.
- Os GPIO 6 a 11 são da flash, 1 e 3 são a serial (gravação e monitor) e 0, 2, 4, 5, 12 e 15 são de
  strapping. Nenhum deles aciona carga, e o `config.h` recusa isso na compilação (`static_assert`).
- Os GPIO 34 a 39 não têm pull-up interno e não servem para as entradas (também conferido na compilação).
- Buzzer direto no pino: buzzer **ativo**, até uns 20 mA em 3,3 V (+ no pino, − no GND). Para um
  buzzer de 5 V ou 12 V, use um transistor (por exemplo BC547 com 1 kΩ na base) ou um dos relés, que
  ficam livres na portaria (nesse caso, troque `PINO_BUZZER_A/B` para 16 e 17 no perfil).
- O relé aguenta 10 A no contato, pelo datasheet do SRD-05VDC-SL-C. A trilha e os bornes da placa não
  foram medidos, mas o eletroímã e a sinaleira (centenas de mA) ficam bem abaixo disso.
- Eletroímã de corrente contínua sem diodo interno: ponha um 1N4007 em paralelo com a bobina (catodo no
  +). Sem ele, o pico de tensão ao desligar gasta o contato do relé e pode reiniciar o ESP32.
- A placa é ligada direto na rede elétrica. Desligue da tomada antes de mexer nos bornes ou de ligar o
  cabo de gravação. O isolamento entre a fonte da placa e a parte de 3,3 V não foi conferido.

## O que foi validado

Nada foi testado com a v8 nesta placa. O firmware foi compilado e rodou no simulador com este perfil
(`PERFIL=PERFIL_ESP32_32E_2CH`, o padrão de `simulador/rodar.sh`).

| Item | Situação |
|---|---|
| Relés nos GPIO 16 e 17, ligando em HIGH | Validado em bancada no nexus-alarm-node, com a mesma placa |
| Pinagem da barra esquerda (2 x 10) | Falta. Veio das fotos do anúncio e de um desenho de terceiros: confira antes de pedir a placa de bornes ([lista](../../../placa-bornes/README.md#antes-de-pedir-a-placa)) |
| Como gravar: ponte USB-serial na placa ou adaptador na barra | Falta |
| LED de estado | Falta (ver acima) |
| Itens do [checklist de bancada](../../README.md#checklist-de-bancada) | Falta |
