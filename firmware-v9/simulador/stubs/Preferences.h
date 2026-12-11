#pragma once
// Preferences (NVS) em memória: um mapa por placa, que sobrevive ao reinício simulado (as
// instâncias "_r") e some quando o processo acaba. As chaves ficam separadas por espaço de nomes,
// como na NVS de verdade, para o clear() de um não apagar o outro.
#include <map>
#include "Arduino.h"

class Preferences {
 public:
  bool begin(const char* espaco, bool) {
    prefixo_ = std::string(espaco) + "/";
    return true;
  }
  void end() {}
  uint32_t getUInt(const char* k, uint32_t p) { return tem(k) ? std::stoul(m()[c(k)]) : p; }
  uint16_t getUShort(const char* k, uint16_t p) { return tem(k) ? std::stoul(m()[c(k)]) : p; }
  uint8_t getUChar(const char* k, uint8_t p) { return tem(k) ? std::stoul(m()[c(k)]) : p; }
  bool getBool(const char* k, bool p) { return tem(k) ? m()[c(k)] == "1" : p; }
  size_t getString(const char* k, char* v, size_t n) {
    if (!tem(k)) return 0;
    strlcpy(v, m()[c(k)].c_str(), n);
    return m()[c(k)].size();
  }
  void putUInt(const char* k, uint32_t v) { m()[c(k)] = std::to_string(v); }
  void putUShort(const char* k, uint16_t v) { m()[c(k)] = std::to_string(v); }
  void putUChar(const char* k, uint8_t v) { m()[c(k)] = std::to_string(v); }
  void putBool(const char* k, bool v) { m()[c(k)] = v ? "1" : "0"; }
  void putString(const char* k, const char* v) { m()[c(k)] = v; }
  bool isKey(const char* k) { return tem(k); }
  size_t getBytesLength(const char* k) { return tem(k) ? m()[c(k)].size() : 0; }
  size_t getBytes(const char* k, void* v, size_t n) {
    if (!tem(k) || m()[c(k)].size() > n) return 0;
    memcpy(v, m()[c(k)].data(), m()[c(k)].size());
    return m()[c(k)].size();
  }
  size_t putBytes(const char* k, const void* v, size_t n) {
    if (sim::host()->flashFalha(sim::dispositivo())) return 0;
    m()[c(k)].assign(static_cast<const char*>(v), n);
    return n;
  }
  bool remove(const char* k) { return m().erase(c(k)) > 0; }
  bool clear() {
    for (auto i = m().begin(); i != m().end();) {
      if (i->first.compare(0, prefixo_.size(), prefixo_) == 0) {
        i = m().erase(i);
      } else {
        ++i;
      }
    }
    return true;
  }

 private:
  static std::map<std::string, std::string>& m() {
    static std::map<std::string, std::string> mapa[3];  // um por placa (sobrevive ao reinício)
    return mapa[sim::dispositivo()];
  }
  std::string c(const char* k) const { return prefixo_ + k; }
  bool tem(const char* k) { return m().count(c(k)) > 0; }
  std::string prefixo_;
};
