#include "QrCode.h"

#include <qrcode.h>
#include <string.h>

namespace qr {

namespace {

Code* s_target = nullptr;   /* destino de la llamada de vuelta (solo loopTask) */

void copyModules(esp_qrcode_handle_t h) {
    const int side = esp_qrcode_get_size(h);
    if (!s_target || side > kMaxSide) return;
    for (int y = 0; y < side; y++)
        for (int x = 0; x < side; x++)
            if (esp_qrcode_get_module(h, x, y)) {
                const int i = y * side + x;
                s_target->bits[i / 8] |= (uint8_t)(1u << (i % 8));
            }
    s_target->side = side;
}

}  // namespace

bool Code::at(int x, int y) const {
    if (x < 0 || y < 0 || x >= side || y >= side) return false;
    const int i = y * side + x;
    return bits[i / 8] & (1u << (i % 8));
}

bool encode(const char* text, Code& out) {
    out = Code{};
    esp_qrcode_config_t cfg = ESP_QRCODE_CONFIG_DEFAULT();
    cfg.display_func = copyModules;
    cfg.max_qrcode_version = kMaxVersion;
    cfg.qrcode_ecc_level = ESP_QRCODE_ECC_MED;   /* 15 %: aguanta reflejos de la pantalla */
    s_target = &out;
    const bool ok = esp_qrcode_generate(&cfg, text) == ESP_OK && out.side > 0;
    s_target = nullptr;
    if (!ok) out = Code{};
    return ok;
}

}  // namespace qr
