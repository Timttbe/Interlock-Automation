#pragma once
// Perfil: placa ESP32 de 2 relés com fonte 90-250 V AC (GXTH/LC, 74,3 x 48,1 mm).
// ESP32-WROOM-32E, 4 MB de flash, relés SRD-05VDC-SL-C nos GPIO 16 e 17.
// Documento da placa: docs/hardware/esp32-32e-2ch.md
//
// As entradas e os buzzers usam os pinos da barra esquerda (2 x 10), onde encaixa a placa de
// bornes do projeto (placa-bornes/). Nada de pino ou polaridade fora deste arquivo.

#define PERFIL_NOME "esp32-32e-2ch"
#define PERFIL_DESCRICAO "ESP32 2 relés, fonte 90-250 V AC"

// ---------- Porta (PORTA_A / PORTA_B) ----------
#define PINO_SENSOR 32     // borne 32 da placa de bornes: sensor magnético da porta
#define PINO_FACIAL 33     // borne 33: contato seco do leitor facial
#define PINO_BOTAO 25      // borne 25: botão de abertura
#define PINO_IMA 16        // relé 1 da placa: eletroímã (contato NF)
#define PINO_SINALEIRA 17  // relé 2 da placa: sinaleira puxe/empurre
// Relés da placa: ligam em HIGH. Validado em bancada no nexus-alarm-node (mesma placa, GPIO 16 e 17).
#define RELE_ATIVO_EM HIGH

// ---------- Portaria (PORTEIRO) ----------
#define PINO_BOTAO_A 32       // borne 32: botão que abre a porta A
#define PINO_BOTAO_B 33       // borne 33: botão que abre a porta B
#define PINO_CHAVE_BYPASS 25  // borne 25: chave do bypass (contato fechado = bypass ligado)
#define PINO_BUZZER_A 26      // borne 26: buzzer da porta A, direto no pino (até 20 mA)
#define PINO_BUZZER_B 27      // borne 27: buzzer da porta B, direto no pino
#define BUZZER_ATIVO_EM HIGH

// ---------- Comum ----------
// O anúncio fala em "1 LED programável", mas o pino não foi confirmado nesta placa: -1 desliga.
// Se achar o LED, ponha o GPIO aqui (no nexus-alarm-node e no ESPHome aparece o GPIO23).
#define PINO_LED -1
#define LED_ATIVO_EM HIGH
#define PINO_BOOT 0  // botão IO0 da placa
// Sensor magnético NA (fecha com o ímã): porta fechada = LOW, aberta = HIGH. Fio rompido aparece
// como porta aberta, que é o lado seguro (bloqueia a outra porta).
#define SENSOR_ABERTO_EM HIGH
