#pragma once
// Registro de eventos: liberações, negações, alarmes, comunicação, logins, configuração...
//
// Cada evento vai para o monitor serial, para uma lista curta na RAM (o que a página mostra a
// cada segundo) e para uma fila que é descarregada em lote no diário da flash (diario.h), que
// sobrevive a reinícios e quedas de energia. Mensagens iguais em seguida viram uma só, com
// contador. Se a fila encher, os eventos a mais se perdem e um aviso com a quantidade vai para o
// diário. Se a flash falhar, a placa segue só com a RAM e tenta de novo a cada minuto.
//
// Nunca registre segredos: senhas, chave do grupo, tokens de sessão.

#include <stdint.h>

class JsonEscritor;

void registrar(const char* formato, ...) __attribute__((format(printf, 1, 2)));

void iniciarRegistro();                       // abre o diário da flash (depois do Serial)
void atualizarRegistro(unsigned long agora);  // descarrega a fila na flash (no fim do loop)
void descarregarRegistro();                   // grava a fila na flash agora (antes de reiniciar)
uint16_t numeroDoBoot();                      // conta os boots, pelo diário

// Lista de eventos recentes (RAM), do mais novo para o mais velho, na lista JSON já aberta.
void registroJson(JsonEscritor& j);
// Eventos do diário da flash com número menor que 'antes' (0 = os mais novos), no máximo 'max'.
void historicoJson(JsonEscritor& j, uint32_t antes, uint8_t max);
// Situação do diário: pronto, capacidade, eventos perdidos, falha da flash.
void diarioJson(JsonEscritor& j);
// Apaga o diário da flash e grava na hora o registro de quem apagou: a sequência e o número do
// boot continuam dele depois de reiniciar.
bool limparHistorico(const char* quem);
