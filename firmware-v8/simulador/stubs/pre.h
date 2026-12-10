#pragma once
// Tudo que o firmware inclui do "sistema", incluído fora do namespace de cada placa.
#include <stdarg.h>
#include <time.h>
#include "Arduino.h"
#include "driver/gpio.h"
#include "IPAddress.h"
#include "WiFi.h"
#include "WiFiUdp.h"
#include "Preferences.h"
#include "WebServer.h"
#include "esp_attr.h"
#include "flash_sim.h"
#include "esp_ota_ops.h"
#include "esp_task_wdt.h"
#include "mbedtls/md.h"
#include "mbedtls/pkcs5.h"
#include "mbedtls/sha256.h"
