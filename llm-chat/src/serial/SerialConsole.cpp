#include "SerialConsole.h"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../app/Clock.h"
#include "../chat/Conversation.h"
#include "../config/Config.h"
#include "../display/Frame.h"
#include "../llm/LlmTask.h"
#include "../storage/Settings.h"
#include "../ui/Ui.h"

namespace serialConsole {

namespace {

char   s_line[PROMPT_MAX_BYTES];
size_t s_len = 0;
bool   s_overflow = false;

void help() {
    Serial.println(F(
        "\nEscribe un mensaje y pulsa Enter: sale en la pantalla y el modelo responde.\n"
        "Ordenes:\n"
        "  /ayuda            esta ayuda\n"
        "  /parar            corta la respuesta en curso\n"
        "  /borrar           borra el chat\n"
        "  /temp 0.8         temperatura (0 = siempre lo mas probable, 1.5 max)\n"
        "  /topp 0.9         muestreo por nucleo (0.5 .. 1.0)\n"
        "  /tokens 160       tokens maximos por respuesta (16 .. 384)\n"
        "  /hora 14:30       pone el reloj de los mensajes\n"
        "  /estado           modelo, memoria y velocidad\n"
        "  /ajustes /chat /calibrar   cambia de pantalla\n"
        "  /captura          vuelca la pantalla (python tools/captura.py la guarda en PNG)\n"
        "  /toque X Y        simula un toque en (X, Y)\n"));
}

void status() {
    const llmTask::Info& i = llmTask::info();
    const SettingsData& s = settings::get();
    char hhmm[6];
    appClock::format(appClock::minuteOfDay(), hhmm);
    Serial.printf("modelo=%s ok=%d params=%u dim=%d capas=%d vocab=%d ctx=%d estado=%u KB carga=%lu ms dsp=%d\n",
                  i.name, i.ok, (unsigned)i.params, (int)i.cfg.dim, (int)i.cfg.n_layers, (int)i.cfg.vocab_size, (int)i.cfg.seq_len,
                  (unsigned)(i.stateBytes / 1024), (unsigned long)i.loadMs, i.dsp);
    Serial.printf("temp=%.1f topp=%.2f tokens=%u velocidad=%u eco=%d mayus=%d hora=%s generando=%d ult=%.1f tok/s\n",
                  s.temperature, s.topp, s.maxTokens, s.showStats, s.serialEcho, s.autoCap, hhmm,
                  conversation::generating(), llmTask::lastTokPerSec());
    Serial.printf("heap=%u min=%u psram=%u mensajes=%d\n", (unsigned)ESP.getFreeHeap(),
                  (unsigned)ESP.getMinFreeHeap(), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
                  conversation::log().count());
}

/* Volcado del framebuffer: "CAPTURA W H" y una linea base64 por fila
 * (RGB565 little-endian). tools/captura.py lo convierte en PNG. */
void capture() {
    static const char kB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    Frame& f = frame();
    if (!f.ready()) { Serial.println(F("[sin framebuffer]")); return; }
    Serial.printf("CAPTURA %d %d\n", f.width(), f.height());
    static char line[((SCREEN_W * 2 + 2) / 3) * 4 + 2];
    for (int16_t y = 0; y < f.height(); y++) {
        const uint8_t* p = reinterpret_cast<const uint8_t*>(f.getBuffer() + (size_t)y * f.width());
        const size_t n = (size_t)f.width() * 2;
        size_t o = 0;
        for (size_t i = 0; i < n; i += 3) {
            const uint32_t v = (uint32_t)p[i] << 16 | (i + 1 < n ? p[i + 1] << 8 : 0) | (i + 2 < n ? p[i + 2] : 0);
            line[o++] = kB64[(v >> 18) & 63];
            line[o++] = kB64[(v >> 12) & 63];
            line[o++] = i + 1 < n ? kB64[(v >> 6) & 63] : '=';
            line[o++] = i + 2 < n ? kB64[v & 63] : '=';
        }
        line[o++] = '\n';
        Serial.write(line, o);
    }
    Serial.println(F("FIN"));
}

/* "/temp 0.8" -> arg = "0.8" */
bool command(const char* line, const char* name, const char** arg) {
    const size_t n = strlen(name);
    if (strncmp(line, name, n) != 0 || (line[n] != '\0' && line[n] != ' ')) return false;
    *arg = line + n;
    while (**arg == ' ') (*arg)++;
    return true;
}

void applySetting(SettingsData& s) {
    settings::set(s);
    settings::save();
    ui::requestRender();
}

void runCommand(const char* line) {
    const char* arg = nullptr;
    SettingsData s = settings::get();
    if (command(line, "/ayuda", &arg) || command(line, "/help", &arg)) {
        help();
    } else if (command(line, "/parar", &arg) || command(line, "/stop", &arg)) {
        conversation::cancel();
    } else if (command(line, "/borrar", &arg)) {
        conversation::clear();
        Serial.println(F("[chat borrado]"));
    } else if (command(line, "/temp", &arg) && *arg) {
        s.temperature = (float)atof(arg);
        applySetting(s);
        Serial.printf("[temperatura %.1f]\n", settings::get().temperature);
    } else if (command(line, "/topp", &arg) && *arg) {
        s.topp = (float)atof(arg);
        applySetting(s);
        Serial.printf("[top-p %.2f]\n", settings::get().topp);
    } else if (command(line, "/tokens", &arg) && *arg) {
        s.maxTokens = (uint16_t)atoi(arg);
        applySetting(s);
        Serial.printf("[tokens %u]\n", settings::get().maxTokens);
    } else if (command(line, "/hora", &arg)) {
        unsigned h, m;
        if (sscanf(arg, "%u:%u", &h, &m) == 2 && h < 24 && m < 60) {
            appClock::set((uint8_t)h, (uint8_t)m);
            ui::requestRender();
            Serial.printf("[hora %02u:%02u]\n", h, m);
        } else {
            Serial.println(F("[uso: /hora HH:MM]"));
        }
    } else if (command(line, "/captura", &arg)) {
        capture();
    } else if (command(line, "/toque", &arg)) {
        int x, y;
        if (sscanf(arg, "%d %d", &x, &y) == 2) ui::injectTap((int16_t)x, (int16_t)y);
    } else if (command(line, "/estado", &arg)) {
        status();
    } else if (command(line, "/ajustes", &arg)) {
        ui::go(ScreenId::SETTINGS);
    } else if (command(line, "/chat", &arg)) {
        ui::go(ScreenId::CHAT);
    } else if (command(line, "/calibrar", &arg)) {
        ui::go(ScreenId::CALIB);
    } else {
        Serial.printf("[orden desconocida: %s]  /ayuda para la lista\n", line);
    }
}

void handleLine(char* line) {
    size_t n = strlen(line);
    while (n && (line[n - 1] == ' ' || line[n - 1] == '\r')) line[--n] = '\0';
    while (*line == ' ') line++;
    if (!*line) return;
    if (line[0] == '/') {
        runCommand(line);
        return;
    }
    if (conversation::generating()) {
        Serial.println(F("\n[espera: el modelo aun esta respondiendo, o escribe /parar]"));
        return;
    }
    if (!conversation::submit(line, chat::Origin::SERIAL_PORT))
        Serial.println(F("[no se pudo enviar: modelo no cargado]"));
    ui::requestRender();
}

}  // namespace

void begin() { help(); }

void poll() {
    while (Serial.available()) {
        const int c = Serial.read();
        if (c < 0) break;
        if (c == '\n' || c == '\r') {
            if (c == '\r' && Serial.peek() == '\n') Serial.read();
            s_line[s_len] = '\0';
            if (s_overflow) Serial.printf("[linea demasiado larga: max %u bytes]\n", (unsigned)(sizeof s_line - 1));
            else handleLine(s_line);
            s_len = 0;
            s_overflow = false;
        } else if (s_len < sizeof s_line - 1) {
            s_line[s_len++] = (char)c;
        } else {
            s_overflow = true;
        }
    }
}

}  // namespace serialConsole
