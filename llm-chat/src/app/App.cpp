#include "App.h"

#include <Arduino.h>
#include <stdio.h>

#include "../chat/Conversation.h"
#include "../config/Config.h"
#include "../display/Display.h"
#include "../display/Frame.h"
#include "../display/Theme.h"
#include "../display/Touch.h"
#include "../llm/LlmTask.h"
#include "../serial/SerialConsole.h"
#include "../storage/Settings.h"
#include "../ui/Ui.h"

namespace app {

namespace {

constexpr uint32_t kReadyShowMs = 600;
int16_t s_bootY = 40;

/* Una linea del log de arranque, en la TFT (directo, aun sin framebuffer)
 * y por serie. */
void bootLine(const char* what, const char* result, bool ok) {
    display::text(12, s_bootY, what, theme::HEADER_TEXT, theme::HEADER, 1);
    display::text(150, s_bootY, result, ok ? theme::HEADER_TEXT : theme::CHIP, theme::HEADER, 1, SCREEN_W - 156);
    Serial.printf("[boot] %-18s %s\n", what, result);
    s_bootY += 14;
}

/* Todos los CS en alto ANTES del primer trafico SPI: un periferico con el CS
 * flotando contestaria a la vez que la TFT y corromperia MISO. */
void deselectSpiDevices() {
    for (int8_t pin : {PIN_TFT_CS, PIN_TOUCH_CS, PIN_SD_CS}) {
        pinMode(pin, OUTPUT);
        digitalWrite(pin, HIGH);
    }
}

void bootDisplay() {
    const bool ok = display::begin();
    display::tft().fillScreen(theme::HEADER);
    char title[32];
    snprintf(title, sizeof title, "%s v%s", FW_NAME, FW_VERSION);
    display::text(12, 12, title, theme::HEADER_TEXT, theme::HEADER, 2);
    char v[24];
    snprintf(v, sizeof v, ok ? "OK (0x%02X)" : "SIN LECTURA (0x%02X)", display::modeRegister());
    bootLine("Pantalla ILI9341", v, ok);
}

bool bootMemory() {
    char v[32];
    const bool psram = psramFound();
    snprintf(v, sizeof v, "%u KB", (unsigned)(ESP.getPsramSize() / 1024));
    bootLine("PSRAM", psram ? v : "NO (elige OPI PSRAM)", psram);
    const bool fb = frame().allocate();
    bootLine("Framebuffer", fb ? "2 x 150 KB en PSRAM" : "ERROR: sin memoria", fb);
    return fb;
}

void bootTouch() {
    const bool ok = touch::begin();
    bootLine("Tactil XPT2046", ok ? "OK" : "NO DETECTADO (usa serie)", ok);
}

void bootSettings() {
    const settings::LoadResult r = settings::begin();
    bootLine("Ajustes", settings::loadResultName(r), r != settings::LoadResult::RESET_BAD_DATA);
}

void bootModel() {
    const bool ok = llmTask::begin();
    const llmTask::Info& i = llmTask::info();
    char v[48];
    if (ok) snprintf(v, sizeof v, "%s %.2fM (%lu ms)", i.name, i.params / 1e6f, (unsigned long)i.loadMs);
    else snprintf(v, sizeof v, "ERROR: %s", i.error);
    bootLine("Modelo", v, ok);
    if (ok) bootLine("Producto escalar", i.dsp ? "ESP-DSP (SIMD)" : "C generico", true);
}

}  // namespace

void setup() {
    Serial.begin(115200);
    deselectSpiDevices();
    bootDisplay();
    const bool fb = bootMemory();
    bootTouch();
    bootSettings();
    bootModel();
    conversation::begin();
    if (!fb) {   /* sin framebuffer no hay interfaz: al menos que lo diga */
        bootLine("SISTEMA", "SIN PANTALLA: solo serie", false);
    } else {
        s_bootY += 6;
        bootLine("SISTEMA", "LISTO", true);
    }
    serialConsole::begin();
    delay(kReadyShowMs);
    if (fb) ui::begin();
}

void loop() {
    serialConsole::poll();
    conversation::poll();
    if (frame().ready()) ui::loop();
}

}  // namespace app
