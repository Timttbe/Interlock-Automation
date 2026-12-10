#pragma once
// esp_timer de mentira: no simulador o laço nunca fica parado, então a criação falha e a porta segue
// sem a trava de reserva do fim da liberação (porta.cpp).
#include "esp_ota_ops.h"
typedef struct esp_timer* esp_timer_handle_t;
typedef void (*esp_timer_cb_t)(void*);
struct esp_timer_create_args_t {
  esp_timer_cb_t callback;
  void* arg;
  int dispatch_method;
  const char* name;
  bool skip_unhandled_events;
};
inline esp_err_t esp_timer_create(const esp_timer_create_args_t*, esp_timer_handle_t*) { return ESP_FAIL; }
inline esp_err_t esp_timer_start_once(esp_timer_handle_t, uint64_t) { return ESP_FAIL; }
inline esp_err_t esp_timer_stop(esp_timer_handle_t) { return ESP_FAIL; }
