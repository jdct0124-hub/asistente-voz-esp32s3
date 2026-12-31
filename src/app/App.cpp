#include "App.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <esp_system.h>
#include <esp_task_wdt.h>
#include <stdio.h>

#include "../../api.h"
#include "../rutinas/Rutinas.h"
#include "../../config.h"
#include "../../devices.h"
#include "../../net.h"
#include "../../settings.h"
#include "../../voice.h"
#include "../chat/Conversation.h"
#include "../config/PantallaConfig.h"
#include "../display/Display.h"
#include "../display/Frame.h"
#include "../display/Theme.h"
#include "../display/Touch.h"
#include "../llm/LlmTask.h"
#include "../net/Tls.h"
#include "../ota/Ota.h"
#include "../serial/SerialConsole.h"
#include "../storage/Prefs.h"
#include "../ui/Ui.h"
#include "Avisos.h"
#include "Clock.h"
#include "Fabrica.h"
#include "Historial.h"

namespace app {

namespace {

constexpr char kBackup[] = "/devices_v3_backup.json";
int16_t s_bootY = 40;
bool    s_ui = false;
bool    s_seguro = false;
bool    s_estableAnotado = false;
historial::Datos s_hist;
constexpr char kDiagNs[] = "diag", kDiagKey[] = "hist";

void guardarHistorial() {
    Preferences p;
    if (p.begin(kDiagNs, false)) {
        p.putBytes(kDiagKey, &s_hist, sizeof s_hist);
        p.end();
    }
}

const char* nombreCausa(uint8_t r) {
    switch (r) {
        case ESP_RST_POWERON: return "encendido";
        case ESP_RST_SW: return "por software";
        case ESP_RST_EXT: return "pin EN";
        case ESP_RST_PANIC: return "PANIC (excepcion)";
        case ESP_RST_INT_WDT: return "WATCHDOG de interrupciones";
        case ESP_RST_TASK_WDT: return "WATCHDOG de tareas";
        case ESP_RST_WDT: return "WATCHDOG";
        case ESP_RST_BROWNOUT: return "BROWNOUT (cayo la alimentacion)";
        case ESP_RST_DEEPSLEEP: return "sueno profundo";
        default: return "otro";
    }
}

/* Una linea del log de arranque, en la TFT (directo, aun sin framebuffer) y por serie. */
void bootLine(const char* what, const char* result, bool ok) {
    display::text(12, s_bootY, what, theme::HEADER_TEXT, theme::HEADER, 1);
    display::text(140, s_bootY, result, ok ? theme::HEADER_TEXT : theme::CHIP, theme::HEADER, 1, SCREEN_W - 146);
    Serial.printf("[boot] %-18s %s\n", what, result);
    s_bootY += 13;
}

/* Todos los CS del bus SPI en alto ANTES del primer trafico. */
void deselectSpiDevices() {
    for (int8_t pin : {PIN_TFT_CS, PIN_TOUCH_CS, PIN_SD_CS}) {
        pinMode(pin, OUTPUT);
        digitalWrite(pin, HIGH);
    }
}

void bootDisplay() {
    const bool ok = display::begin();
    display::tft().fillScreen(theme::HEADER);
    char title[40];
    snprintf(title, sizeof title, PERFIL_NOMBRE " v%s", FW_VERSION);
    display::text(12, 12, title, theme::HEADER_TEXT, theme::HEADER, 2);
    char v[24];
    snprintf(v, sizeof v, ok ? "OK (0x%02X)" : "SIN LECTURA (0x%02X)", display::modeRegister());
    bootLine("Pantalla", v, ok);
}

/* Los dispositivos de v3 que usaban pines que ahora son de la pantalla no
 * se pueden cargar (gpio_map.h). Antes de que nada se guarde, se copia
 * devices.json y se avisa de cada uno que no haya entrado. */
void bootDevices() {
    LittleFS.begin(true);
    if (LittleFS.exists(DEVICES_FILE) && !LittleFS.exists(kBackup)) {
        File in = LittleFS.open(DEVICES_FILE, "r"), out = LittleFS.open(kBackup, "w");
        if (in && out) {
            uint8_t buf[256];
            size_t n;
            while ((n = in.read(buf, sizeof buf)) > 0) out.write(buf, n);
        }
    }
    Devices::begin(s_seguro);
    char v[48];
    snprintf(v, sizeof v, "%u cargados", Devices::count());
    bool todos = true;
    File f = LittleFS.open(kBackup, "r");
    JsonDocument doc;
    if (f && !deserializeJson(doc, f)) {
        for (JsonObjectConst o : doc["devices"].as<JsonArrayConst>()) {
            const char* name = o["name"] | "?";
            bool cargado = false;
            for (uint8_t i = 0; i < Devices::count(); i++) cargado |= !strcasecmp(Devices::get(i)->name, name);
            if (cargado) continue;
            String pines;
            for (JsonVariantConst p : o["pins"].as<JsonArrayConst>()) pines += (pines.length() ? "," : "") + String(p.as<int>());
            char aviso[120];
            snprintf(aviso, sizeof aviso, "\"%s\" no carg\xC3\xB3 (GPIO %s): si usa un pin de la pantalla, mu\xC3\xA9velo en la web",
                     name, pines.c_str());
            avisos::add(aviso);
            todos = false;
        }
    }
    bootLine("Dispositivos", v, todos);
}

void bootModel() {
#if CON_LLM
    const bool ok = llmTask::begin();
    const llmTask::Info& i = llmTask::info();
    char v[48];
    if (ok) snprintf(v, sizeof v, "%.2f M param. (%lu ms)", i.params / 1e6f, (unsigned long)i.loadMs);
    else snprintf(v, sizeof v, "NO: solo reglas");
    bootLine("Modelo Jarvis", v, ok);
    if (!ok) avisos::add(i.error);
#endif
}

/* Por que se reinicio la placa: un panic o el watchdog no deben pasar desapercibidos.
 * v5 (A3): cada causa se guarda (las 8 ultimas) y, con varias malas seguidas,
 * se arranca en modo seguro en vez de entrar en un bucle de reinicios. */
void bootReset() {
    const esp_reset_reason_t r = esp_reset_reason();
    const char* n = nombreCausa((uint8_t)r);
    const bool malo = r != ESP_RST_POWERON && r != ESP_RST_SW && r != ESP_RST_EXT && r != ESP_RST_DEEPSLEEP;
    {
        Preferences p;
        if (p.begin(kDiagNs, true)) {
            if (p.getBytes(kDiagKey, &s_hist, sizeof s_hist) != sizeof s_hist) s_hist = historial::Datos{};
            p.end();
        }
        historial::sanear(s_hist);
    }
    s_seguro = historial::registrar(s_hist, (uint8_t)r, malo);
    guardarHistorial();
    if (s_seguro) {
        bootLine("MODO SEGURO", "salidas apagadas, sin voz", false);
        avisos::add("MODO SEGURO: la placa se reinici\xC3\xB3 varias veces seguidas. Salidas apagadas y voz parada. "
                    "Actualiza o restablece desde Ajustes, o reinicia para salir.");
    }
    char v[64];
    snprintf(v, sizeof v, "%s (%d)", n, (int)r);
    bootLine("Reinicio", v, !malo);
    if (malo) {
        char aviso[96];
        snprintf(aviso, sizeof aviso, "La placa se reinici\xC3\xB3 por %s: revisa el monitor serie", n);
        avisos::add(aviso);
    }
}

}  // namespace

void setup() {
    Serial.begin(115200);
    delay(300);
    Serial.printf("\n=== %s v%s (%s) ===\n", FW_NAME, FW_VERSION, CON_LLM ? "pantalla + Jarvis" : "pantalla, sin LLM");
    deselectSpiDevices();
    bootDisplay();
    bootReset();

    const bool fb = frame().allocate();
    char v[32];
    snprintf(v, sizeof v, "%u KB", (unsigned)(ESP.getPsramSize() / 1024));
    bootLine("PSRAM", psramFound() ? v : "NO (elige OPI PSRAM)", psramFound());
    bootLine("T\xC3\xA1" "ctil", touch::begin() ? "OK" : "no detectado (usa serie)", true);
    prefs::begin();
    appClock::setTimezone(prefs::get().tzHoras);

    Settings::load();
    bootDevices();
    rutinas::begin();
    if (!s_seguro) bootLine("Voz", Voice::begin() ? "OK" : "ERROR", true);
    tls::begin();
    Net::begin();   /* v5: no espera; si no conecta, loop() abre el portal */
    bootLine("WiFi", cfg.ssid.length() ? "conectando..." : "sin red: portal " AP_SSID, cfg.ssid.length() > 0);
    Api::begin();
    ota::begin();
    if (!s_seguro) bootModel();

    Voice::setEnabled(false);   /* loop() la enciende cuando haya red y token */
    if (cfg.wakeMode == "offline" && !Voice::offlineReady() && !s_seguro)
        avisos::add("No hay modelo de \"Jarvis\" (particion model vacia): solo se escucha con el boton del micro. "
                    "Graba tools/flash_models.ps1");
    if (cfg.witToken.length() == 0) avisos::add("Falta el token de wit.ai: config\xC3\xBAralo en la web, Ajustes > wit.ai");
    Serial.printf("[boot] serie %s  hw %s  PIN web: %s\n", fabrica::numeroSerie(), HW_VERSION, Api::pin());

    conversation::begin();
    serialConsole::begin();
    if (fb) {
        delay(400);
        ui::begin();
        s_ui = true;
    } else {
        bootLine("SISTEMA", "SIN FRAMEBUFFER: solo serie y web", false);
    }

    /* v5 (A2): watchdog de tareas tambien para loop(). El core lo alimenta al
     * final de cada vuelta; si una vuelta pasa de WDT_TIMEOUT_MS, reinicio. */
    esp_task_wdt_config_t wdt = {};
    wdt.timeout_ms = WDT_TIMEOUT_MS;
    wdt.idle_core_mask = 1 << 0;   /* como el core: vigila tambien la tarea IDLE del nucleo 0 */
    wdt.trigger_panic = true;
    esp_task_wdt_reconfigure(&wdt);
    enableLoopWDT();
}

bool modoSeguro() { return s_seguro; }

void causasReinicio(char* out, unsigned cap) {
    out[0] = '\0';
    for (int i = 0; i < historial::kCausas; i++) {
        const uint8_t c = historial::causa(s_hist, i);
        if (c == 0xFF) break;
        if (i) strlcat(out, ", ", cap);
        strlcat(out, nombreCausa(c), cap);
    }
}

void loop() {
    Api::loop();
    Net::loop();
    Devices::loop();
    rutinas::loop();   /* las rutinas con hora */

    /* Texto listo de la tarea de voz -> conversacion (siempre en este hilo). */
    String texto;
    bool manual;
    if (Voice::popText(texto, manual) && !conversation::submit(texto.c_str(), chat::Origin::VOICE))
        Voice::setResult(false);

    static uint32_t chk = 0;   /* escucha solo con red, hora y token */
    if (millis() - chk > 2000) {
        chk = millis();
        Voice::setEnabled(!s_seguro && Net::connected() && tls::horaValida() && cfg.witToken.length() > 0);
    }
    ota::loop();
    fabrica::vigilarBoton(millis());
    if (!s_estableAnotado && millis() > historial::kEstableMs) {   /* 2 min sin caerse: la racha vuelve a 0 */
        s_estableAnotado = true;
        historial::estable(s_hist);
        guardarHistorial();
    }

    serialConsole::poll();
    conversation::poll();
    if (s_ui) ui::loop();
    delay(1);   /* cede CPU a WiFi/lwIP y a la tarea de voz */
}

}  // namespace app
