# esp32-devkit-4ch: ESP32 DevKit com módulo de 4 relés (bancada da v7)

Perfil: [`config/boards/esp32-devkit-4ch/perfil.h`](../../config/boards/esp32-devkit-4ch/perfil.h).
Ambientes: `esp32-devkit-4ch` (cabo, COM11 na bancada) e `esp32-devkit-4ch-ota` (rede).

## Identificação

- ESP32 DevKit NodeMCU-32S (ESP32-WROOM-32, 4 MB de flash), numa placa de expansão com bornes.
- Módulo de 4 relés com jumper de gatilho H/L, alimentado em 5 V. Na bancada o jumper está em **L**:
  o relé liga com o pino em LOW (`RELE_ATIVO_EM LOW`).
- LED azul no GPIO 2 e botão BOOT no GPIO 0.
- Gravação e monitor pelo USB do DevKit.

## Pinos

| GPIO | Porta (A ou B) | Portaria |
|---|---|---|
| 32 | sensor da porta | botão "abrir A" |
| 33 | leitor facial | botão "abrir B" |
| 25 | botão de abertura | chave do bypass |
| 26 | relé 1: eletroímã (contato NF), liga em LOW | livre |
| 27 | relé 2: sinaleira, liga em LOW | livre |
| 18 | livre | buzzer da porta A, liga em HIGH |
| 19 | livre | buzzer da porta B, liga em HIGH |
| 2 | LED de estado | LED de estado |
| 0 | botão BOOT | botão BOOT |

Os relés 3 e 4 ficam livres. Entradas, sensor e eletroímã seguem as mesmas regras da
[placa nova](esp32-32e-2ch.md#pinos): contato seco para o GND, porta fechada = LOW e ímã no contato NF.

**Na v8 os buzzers saíram dos GPIO 26 e 27 para os 18 e 19.** Na v7 eles dividiam os pinos com os relés,
com níveis opostos (relé em LOW, buzzer em HIGH): uma porta com o papel de portaria gravado por engano
deixaria os pinos em LOW e destravaria a porta em repouso. **Na portaria desta placa, passe os dois fios
dos buzzers do 26 e 27 para o 18 e 19.** As saídas continuam só sendo configuradas depois que o papel é
lido da NVS (`logica.cpp`); até lá, e numa placa sem papel, os pinos ficam como entrada.

## Restrições elétricas

- Lógica de 3,3 V; os GPIO 6 a 11 (flash), 1 e 3 (serial) e os de strapping não acionam carga
  (conferido na compilação). O GPIO 2 é de strapping, mas só acende o LED, que não segura o nível do boot.
- Módulo com gatilho em LOW alimentado em 5 V: o HIGH de 3,3 V do ESP32 às vezes não desliga o relé
  por completo (relé zumbindo, ou LED do relé aceso fraco em repouso). Se acontecer, ponha o jumper em
  **H** e `RELE_ATIVO_EM HIGH` no perfil.
- Fonte de 5 V / 2 A por placa, com um capacitor de 100 a 470 µF entre 5 V e GND perto do ESP32: a
  bobina dos relés puxa picos de corrente. "Queda de tensão (brownout)" como último reinício na página
  quer dizer fonte fraca.
- Buzzer ativo direto no pino, até uns 20 mA; para mais, um transistor.

## O que foi validado

| Item | Situação |
|---|---|
| Relés com jumper em L: porta travada em repouso | Validado na v7.1.1 |
| Buzzers ativos direto nos GPIO 18 e 19, em HIGH | Falta (na v7.1.1, validado no 26 e 27) |
| Firmware v8 nesta placa | Falta. Compilado e rodando no simulador com este perfil (`PERFIL=PERFIL_ESP32_DEVKIT_4CH`) |
| Nenhum relé ou buzzer pulsa ao ligar, inclusive numa placa sem papel | Falta |
| Itens do [checklist de bancada](../../README.md#checklist-de-bancada) | Falta |
