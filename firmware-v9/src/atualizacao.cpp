#include "atualizacao.h"
#include <Update.h>
#include "acesso.h"
#include "config.h"
#include "logica.h"
#include "papel.h"
#include "protocolo.h"
#include "rede_wifi.h"
#include "registro.h"
#include "sistema.h"
#include "web.h"

// Firmware pela rede (OTA). O arquivo vai para o slot que não está em uso; só depois de inteiro e
// conferido (o Update.end confere o tamanho e o SHA-256 que o esptool põe no fim da imagem) a placa
// troca de slot e reinicia. O firmware novo ainda precisa ficar estável para ser confirmado
// (sistema.cpp); se não ficar, o bootloader volta para o anterior.
//
// O OTA troca só o firmware: mudar a tabela de partições exige gravar pelo cabo USB.

namespace {

// Marca que vai dentro do firmware. A placa só aceita um arquivo com a marca do próprio modelo de
// placa: assim não dá para gravar por engano o firmware de outra placa (pinos diferentes).
const char MARCA_FIRMWARE[] = "<INTERLOCK-FW:" PERFIL_NOME ">";

bool iniciada = false;
String erro;
size_t marcaCasada = 0;  // quantos caracteres da marca apareceram em sequência no arquivo
bool marcaEncontrada = false;

// Procura a marca no arquivo, pedaço por pedaço. Como o '<' só aparece no começo da marca,
// basta recomeçar a contagem quando um caractere não bate.
void procurarMarca(const uint8_t* dados, size_t tamanho) {
  const size_t tamanhoMarca = sizeof(MARCA_FIRMWARE) - 1;
  for (size_t i = 0; i < tamanho && !marcaEncontrada; i++) {
    if (dados[i] == static_cast<uint8_t>(MARCA_FIRMWARE[marcaCasada])) {
      marcaEncontrada = ++marcaCasada == tamanhoMarca;
    } else {
      marcaCasada = dados[i] == static_cast<uint8_t>(MARCA_FIRMWARE[0]) ? 1 : 0;
    }
  }
}

// Enquanto o arquivo chega, o loop principal fica parado dentro do servidor web. Para a porta não
// parar no meio (temporizador da liberação, pedidos da portaria), roda a lógica entre os pedaços.
void manterVivo() {
  unsigned long agora = millis();
  atualizarProtocolo(agora);
  atualizarLogica(agora);
}

// Recebe o arquivo enquanto ele chega. A resposta vai depois, em concluir().
void receber() {
  HTTPUpload& envio = servidor.upload();
  switch (envio.status) {
    case UPLOAD_FILE_START:
      // Sobra de um envio anterior que caiu no meio (nesse caso concluir() não chega a rodar).
      if (Update.isRunning()) Update.abort();
      iniciada = false;
      erro = "";
      marcaCasada = 0;
      marcaEncontrada = false;
      if (!adminNoPedido()) return;  // admin logado na página, ou usuário e senha de admin (curl)
      if (wifiAssociando()) {
        erro = "Wi-Fi mudando de canal; tente de novo";
        return;
      }
      if (condicaoCritica()) {
        erro = "uma porta está liberada, aberta ou em alarme; espere ela fechar e travar";
        return;
      }
      registrar("Recebendo firmware \"%s\"...", envio.filename.c_str());
      iniciada = Update.begin(UPDATE_SIZE_UNKNOWN);
      if (!iniciada) erro = Update.errorString();
      break;
    case UPLOAD_FILE_WRITE:
      feedLoopWDT();
      manterVivo();
      if (!iniciada || erro.length()) return;
      procurarMarca(envio.buf, envio.currentSize);
      if (Update.write(envio.buf, envio.currentSize) != envio.currentSize) erro = Update.errorString();
      break;
    case UPLOAD_FILE_END:
      if (!iniciada || erro.length()) return;
      if (!marcaEncontrada) {
        erro = "este arquivo não é o firmware do Interlock para esta placa (" PERFIL_NOME
               "): use o firmware.bin da pasta .pio-build/interlock-v9/" PERFIL_NOME;
      } else if (!Update.end(true)) {
        erro = Update.errorString();
      }
      break;
    case UPLOAD_FILE_ABORTED:
      // A conexão caiu no meio: o servidor não chama concluir(), então descarta aqui.
      if (Update.isRunning()) Update.abort();
      if (iniciada) registrar("Envio do firmware interrompido: a placa continua com o firmware atual");
      iniciada = false;
      erro = "o envio do arquivo foi interrompido";
      break;
    default:
      break;
  }
}

void concluir() {
  if (!adminNoPedido()) return responderErro("Só o admin pode gravar firmware (e não com a senha de fábrica).", 403);
  if (!iniciada && erro.isEmpty()) erro = "nenhum arquivo recebido";
  if (erro.isEmpty()) {
    registrar("Firmware novo gravado; será confirmado depois de reiniciar e ficar estável");
    responderOk("Firmware gravado. A placa vai reiniciar com a versão nova.");
    agendarReinicio("firmware novo");
    return;
  }
  if (Update.isRunning()) Update.abort();  // descarta o que foi gravado pela metade
  registrar("Firmware não gravado: %s", erro.c_str());
  responderErro("Firmware não gravado: " + erro + ". A placa continua com o firmware atual.",
                (erro.startsWith("uma porta") || erro.startsWith("Wi-Fi mudando")) ? 409 : 400);
}

}  // namespace

void registrarRotaAtualizacao() { servidor.on("/api/atualizar", HTTP_POST, concluir, receber); }
