#include "Fabrica.h"

#include <Arduino.h>
#include <LittleFS.h>
#include <esp_flash.h>
#include <esp_mac.h>
#include <nvs_flash.h>
#include <stdio.h>

#include "../../config.h"
#include "../../devices.h"
#include "../../voice.h"
#include "../display/Display.h"
#include "../display/Touch.h"

namespace fabrica {

namespace {
constexpr uint8_t  kBoton = 0;          /* BOOT de la placa de desarrollo */
constexpr uint32_t kMantenerMs = 10000;
uint32_t s_pulsadoDesde = 0;
bool     s_botonListo = false;

void linea(const char* que, bool ok, const char* detalle) {
    Serial.printf("  %-14s %s  %s\n", que, ok ? "OK  " : "FALLO", detalle);
}
}  // namespace

void restablecer() {
    Serial.println("[fabrica] RESTABLECER: se borra la configuracion y los equipos");
    LittleFS.begin(true);
    LittleFS.format();
    nvs_flash_deinit();
    nvs_flash_erase();
    nvs_flash_init();
    delay(200);
    ESP.restart();
}

void vigilarBoton(uint32_t now) {
    if (!s_botonListo) {
        pinMode(kBoton, INPUT_PULLUP);
        s_botonListo = true;
    }
    if (digitalRead(kBoton) == HIGH) {
        s_pulsadoDesde = 0;
        return;
    }
    if (!s_pulsadoDesde) {
        s_pulsadoDesde = now ? now : 1;
        Serial.println("[fabrica] BOOT pulsado: mantenlo 10 s para restablecer de fabrica");
    } else if (now - s_pulsadoDesde >= kMantenerMs) {
        restablecer();
    }
}

const char* numeroSerie() {
    static char s[12] = "";
    if (!s[0]) {
        uint8_t mac[6] = {};
        esp_read_mac(mac, ESP_MAC_EFUSE_FACTORY);
        snprintf(s, sizeof s, "AV-%02X%02X%02X", mac[3], mac[4], mac[5]);
    }
    return s;
}

void prueba() {
    const uint32_t t0 = millis();
    int fallos = 0;
    char d[64];
    Serial.printf("\n=== PRUEBA DE FABRICA  %s  fw %s (%s)  hw %s ===\n", numeroSerie(), FW_VERSION,
                  CON_LLM ? "llm" : "voz", HW_VERSION);

    const bool psram = psramFound() && ESP.getPsramSize() >= 7u * 1024 * 1024;
    snprintf(d, sizeof d, "%u KB", (unsigned)(ESP.getPsramSize() / 1024));
    linea("PSRAM 8 MB", psram, d);
    fallos += !psram;

    uint32_t flash = 0;
    esp_flash_get_size(nullptr, &flash);
    const bool fl = flash >= 16u * 1024 * 1024;
    snprintf(d, sizeof d, "%u MB", (unsigned)(flash >> 20));
    linea("Flash 16 MB", fl, d);
    fallos += !fl;

    const bool tft = display::modeRegister() != 0x00 && display::modeRegister() != 0xFF;
    snprintf(d, sizeof d, "registro 0x%02X", display::modeRegister());
    linea("Pantalla", tft, d);
    fallos += !tft;

    const bool tactil = touch::available();
    linea("Tactil", tactil, tactil ? "responde" : "no responde");
    fallos += !tactil;

    /* microfono: que llegue senal (ruido de fondo) durante 2 s */
    uint32_t maxNivel = 0;
    for (uint32_t t = millis(); millis() - t < 2000; delay(50)) maxNivel = max(maxNivel, Voice::nivel());
    const bool mic = maxNivel > 0;
    snprintf(d, sizeof d, "nivel maximo %u", (unsigned)maxNivel);
    linea("Microfono", mic, d);
    fallos += !mic;

    /* salidas: cada equipo se enciende 400 ms (el operario lo ve) y vuelve a como estaba */
    for (uint8_t i = 0; i < Devices::count(); i++) {
        Device& dv = *Devices::get(i);
        if (dv.type == DT_CURTAIN) continue;
        const bool antes = dv.on;
        Devices::setPower(dv, true);
        delay(400);
        Devices::setPower(dv, antes);
        snprintf(d, sizeof d, "%s: parpadeo (comprobar a ojo)", dv.name);
        linea("Salida", true, d);
    }

    Serial.printf("=== %s: %d fallos en %lu ms ===\n\n", fallos ? "NO PASA" : "PASA", fallos,
                  (unsigned long)(millis() - t0));
}

}  // namespace fabrica
