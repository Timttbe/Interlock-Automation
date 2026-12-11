#pragma once
// OTA de mentira: o firmware só está "em teste" quando o cenário pede (otaPendente). Confirmar só dá certo;
// voltar para o anterior sempre falha (o firmware registra e segue), e o cenário confere pelo registro.
#include "sim_host.h"
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_FAIL -1
struct esp_partition_t {
  int nada;
};
typedef enum {
  ESP_OTA_IMG_NEW,
  ESP_OTA_IMG_PENDING_VERIFY,
  ESP_OTA_IMG_VALID,
  ESP_OTA_IMG_INVALID,
  ESP_OTA_IMG_ABORTED,
  ESP_OTA_IMG_UNDEFINED
} esp_ota_img_states_t;
inline const esp_partition_t* esp_ota_get_running_partition() {
  static esp_partition_t rodando;
  return &rodando;
}
inline esp_err_t esp_ota_get_state_partition(const esp_partition_t*, esp_ota_img_states_t* estado) {
  *estado = sim::host()->otaPendente(sim::dispositivo()) ? ESP_OTA_IMG_PENDING_VERIFY : ESP_OTA_IMG_VALID;
  return ESP_OK;
}
inline esp_err_t esp_ota_mark_app_valid_cancel_rollback() { return ESP_OK; }
inline esp_err_t esp_ota_mark_app_invalid_rollback_and_reboot() { return ESP_FAIL; }
inline const char* esp_err_to_name(esp_err_t e) { return e == ESP_OK ? "ESP_OK" : "ESP_FAIL"; }
