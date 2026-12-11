#pragma once
#include "Arduino.h"
#include "IPAddress.h"

struct WiFiSim {
  int RSSI() { return -55; }
  IPAddress localIP() { return IPAddress(sim::host()->ipLocal(sim::dispositivo())); }
  String macAddress() {
    char b[18];
    snprintf(b, sizeof(b), "24:0A:C4:00:00:%02X", sim::dispositivo());
    return String(b);
  }
};
extern WiFiSim WiFi;
