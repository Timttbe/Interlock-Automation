// O diário de eventos na partição "logs" do ESP32 (ver config/particoes-4mb-ota.csv).
#include <esp_partition.h>
#include "diario.h"

namespace {

class MemoriaParticao : public MemoriaDiario {
 public:
  explicit MemoriaParticao(const esp_partition_t* p) : p_(p) {}
  size_t tamanho() const override { return p_->size; }
  bool ler(size_t endereco, void* dados, size_t n) override {
    return esp_partition_read(p_, endereco, dados, n) == ESP_OK;
  }
  bool gravar(size_t endereco, const void* dados, size_t n) override {
    return esp_partition_write(p_, endereco, dados, n) == ESP_OK;
  }
  bool apagarSetor(size_t endereco) override {
    return esp_partition_erase_range(p_, endereco, TAM_SETOR_DIARIO) == ESP_OK;
  }

 private:
  const esp_partition_t* p_;
};

}  // namespace

MemoriaDiario* abrirMemoriaDoDiario() {
  const esp_partition_t* p =
      esp_partition_find_first(ESP_PARTITION_TYPE_DATA, static_cast<esp_partition_subtype_t>(0x40), "logs");
  if (!p) return nullptr;
  static MemoriaParticao memoria(p);
  return &memoria;
}
