#include "Tls.h"

#include <esp_heap_caps.h>
#include <mbedtls/platform.h>
#include <string.h>
#include <time.h>

/* El paquete de CAs que el core ya lleva enlazado (libmbedtls.a, x509_crt_bundle.S). */
extern const uint8_t kCaInicio[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t kCaFin[] asm("_binary_x509_crt_bundle_end");

namespace tls {

namespace {

constexpr size_t kGrande = 2048;   /* a partir de aqui, a PSRAM */

void* pedir(size_t n, size_t tam) {
    const size_t total = n * tam;
    if (tam && total / tam != n) return nullptr;
    void* p = nullptr;
    if (total >= kGrande) p = heap_caps_calloc(n, tam, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) p = heap_caps_calloc(n, tam, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    return p;
}

void soltar(void* p) { heap_caps_free(p); }

}  // namespace

void begin() {
    if (heap_caps_get_total_size(MALLOC_CAP_SPIRAM) > 0) mbedtls_platform_set_calloc_free(pedir, soltar);
}

void configurar(NetworkClientSecure& c) {
    c.setCACertBundle(kCaInicio, (size_t)(kCaFin - kCaInicio));
    c.setTimeout(15);
}

bool horaValida() { return time(nullptr) > 1704067200; /* 2024-01-01 */ }

}  // namespace tls
