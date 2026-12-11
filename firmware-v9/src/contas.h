#pragma once
// Contas de acesso à página.
//
// Há uma conta "admin", que pode tudo, e até MAX_CONTAS - 1 contas de usuário, criadas pelo admin.
// O usuário vê tudo, troca a própria senha e faz só o que o admin permitiu (Permissao). Rede, firmware,
// papel, chave, regra "sem comunicação" e contas são só do admin.
//
// As contas são criadas e editadas só na portaria. As portas recebem uma cópia pela rede: a
// portaria anuncia a versão das contas no estado dela e a porta que tiver outra versão pede a
// lista (ver contasParaMensagem / contasDaMensagem). Sem comunicação, a porta usa a última cópia.
//
// A senha nunca fica guardada: só um resumo dela (PBKDF2-HMAC-SHA256 com sal aleatório).
// De fábrica existe só o admin, com a SENHA_FABRICA (config.h). Ela só serve para o primeiro
// acesso: até ser trocada, a página não deixa fazer mais nada (acesso.cpp). Com o admin na senha
// de fábrica, a portaria não manda a lista para as portas, e a porta recusa uma lista assim.
//
// A lista fica na NVS num registro com magic, versão e CRC (registro_nvs.h). Se o registro
// gravado não confere, a placa não volta para a senha de fábrica (qualquer um na rede faria o
// primeiro acesso): o admin fica com uma senha sorteada, que ninguém sabe, até alguém segurar o
// botão BOOT na placa. Na porta, a próxima cópia da portaria resolve sozinha.

#include <Arduino.h>

class JsonEscritor;

enum class Nivel : uint8_t { USUARIO = 0, ADMIN = 1 };
// O que uma conta de usuário pode fazer na página. O admin escolhe as de cada conta na portaria, e as
// portas recebem junto com a cópia das contas. O admin pode tudo.
enum Permissao : uint8_t { PODE_ABRIR = 1, PODE_BYPASS = 2, PODE_TEMPOS = 4, PODE_REINICIAR = 8 };
constexpr uint8_t NUM_PERMISSOES = 4;
constexpr uint8_t TODAS_PERMISSOES = (1 << NUM_PERMISSOES) - 1;
// Nome de cada bit (na ordem acima) nos pedidos da página, no JSON e no registro.
constexpr const char* NOMES_PERMISSOES[NUM_PERMISSOES] = {"abrir", "bypass", "tempos", "reiniciar"};

constexpr uint8_t MAX_CONTAS = 10;
constexpr size_t TAM_NOME_MAX = 20;
constexpr size_t TAM_SENHA_MIN = 6;
constexpr size_t TAM_SENHA_MAX = 63;
#define NOME_ADMIN "admin"

void iniciarContas();

// Confere usuário e senha (demora uns 100 ms de propósito: dificulta adivinhar a senha).
bool conferirSenha(const char* nome, const char* senha, Nivel& nivel);
bool contaExiste(const char* nome, Nivel* nivel = nullptr);
uint8_t permissoesDaConta(const char* nome);  // admin: todas; conta que não existe: nenhuma
void permissoesJson(JsonEscritor& j, const char* chave, uint8_t permissoes);  // {"abrir":true,...}
bool senhaAdminDeFabrica();  // o admin ainda usa a SENHA_FABRICA
// Número que muda sempre que a senha da conta muda (vem do sal, sorteado de novo a cada senha):
// a sessão aberta com a senha antiga deixa de valer (acesso.cpp). 0 = a conta não existe.
uint32_t marcaDaConta(const char* nome);
// Vazio se a senha serve para uma conta (tamanho), ou o motivo.
String erroNaSenha(const String& senha);

// Criar e apagar: só na portaria. definirSenha também na porta, para a troca da senha de fábrica
// no primeiro acesso (a cópia da portaria substitui a lista assim que chegar). 'quem': a conta que
// pediu, para o diário. Devolvem vazio se deu certo, ou o motivo do erro; se a flash falhar, nada
// muda.
String criarConta(const String& nome, const String& senha, uint8_t permissoes, const String& quem);
String definirPermissoes(const String& nome, uint8_t permissoes, const String& quem);  // só na portaria
String apagarConta(const String& nome, const String& quem);
String definirSenha(const String& nome, const String& senha, const String& quem);
// Botão BOOT: o admin volta para a SENHA_FABRICA (nas portas, até a próxima cópia da portaria).
bool restaurarSenhaAdmin();  // false = a flash não gravou (vale só até reiniciar)
// Restaurar padrão de fábrica pela página: apaga todas as contas da NVS. Falso se a flash falhou.
bool apagarContas();

// Parte "contas" de /api/estado: na portaria, a lista (para o admin); nas portas, a situação da cópia.
void contasJson(JsonEscritor& j, bool admin);

// Cópia da portaria para as portas
uint32_t versaoContas();
String contasParaMensagem();                                    // portaria
void versaoContasDaPortaria(uint32_t versao, unsigned long agora);  // porta: pede a lista se mudou
bool contasDaMensagem(const char* dados);                          // porta: grava a lista recebida
