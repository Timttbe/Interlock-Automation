#pragma once
// Perfil: ESP32 DevKit (NodeMCU-32S, 4 MB) com placa de expansão de bornes e módulo de 4 relés.
// É a bancada da v7. Documento da placa: docs/hardware/esp32-devkit-4ch.md
//
// Nesta placa os relés da porta e os buzzers da portaria usam os mesmos pinos (26 e 27), com
// níveis diferentes. Por isso as saídas só são configuradas depois de o papel da placa ser lido
// da NVS (logica.cpp): antes disso os pinos ficam como entrada, sem acionar nada.

#define PERFIL_NOME "esp32-devkit-4ch"
#define PERFIL_DESCRICAO "ESP32 DevKit com módulo de 4 relés"

// ---------- Porta (PORTA_A / PORTA_B) ----------
#define PINO_SENSOR 32     // sensor magnético da porta
#define PINO_FACIAL 33     // contato seco do leitor facial
#define PINO_BOTAO 25      // botão de abertura
#define PINO_IMA 26        // relé 1 do módulo: eletroímã (contato NF)
#define PINO_SINALEIRA 27  // relé 2 do módulo: sinaleira puxe/empurre
// Nível que liga o relé: tem que bater com o jumper de gatilho do módulo (H/L). Na bancada o
// jumper está em L (validado na v7.1.1): em repouso o pino fica em HIGH, porta travada.
#define RELE_ATIVO_EM LOW

// ---------- Portaria (PORTEIRO) ----------
#define PINO_BOTAO_A 32       // abre a porta A
#define PINO_BOTAO_B 33       // abre a porta B
#define PINO_CHAVE_BYPASS 25  // chave do bypass (contato fechado = bypass ligado)
#define PINO_BUZZER_A 26      // buzzer da porta A, direto no pino (até 20 mA)
#define PINO_BUZZER_B 27      // buzzer da porta B, direto no pino
#define BUZZER_ATIVO_EM HIGH  // buzzer ativo direto no pino (validado na v7.1.1)

// ---------- Comum ----------
// LED azul do DevKit. O GPIO2 é pino de strapping, mas só acende um LED (não é carga): pode.
#define PINO_LED 2
#define LED_ATIVO_EM HIGH
#define PINO_BOOT 0  // botão BOOT do DevKit
#define SENSOR_ABERTO_EM HIGH
