#pragma once
#include <Arduino.h>

constexpr size_t TAM_ESP_NOW = 250;

void atualizarEspNow(unsigned long agora);
bool espNowAtivo();
void enviarEspNow(const char* dados, size_t n);
int receberEspNow(char* dados);  // buffer com pelo menos TAM_ESP_NOW bytes
