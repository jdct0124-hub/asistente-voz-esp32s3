#include "SerialConsole.h"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../voice.h"
#include "../app/Clock.h"
#include "../chat/Conversation.h"
#include "../config/PantallaConfig.h"
#include "../display/Frame.h"
#include "../storage/Prefs.h"
#include "../ui/Ui.h"

namespace serialConsole {

namespace {

char   s_line[PROMPT_MAX_BYTES];
size_t s_len = 0;
bool   s_overflow = false;

void help() {
    Serial.println(F(
        "\nEscribe una orden y pulsa Enter: va al chat de la pantalla y la ejecuta el motor de comandos.\n"
        "Ordenes:\n"
        "  /ayuda             esta ayuda\n"
        "  /borrar            borra el chat\n"
        "  /zona -5           zona horaria (UTC) para la hora por NTP\n"
        "  /hora 14:30        hora manual (si no hay NTP)\n"
        "  /escucha           como \"Hablar ahora\" de la web\n"
        "  /estado            voz, memoria y ajustes\n"
        "  /ir chat|equipos|estado|ajustes|qr   cambia de pestana;  /calibrar  tactil\n"
        "  /captura           vuelca la pantalla (python tools/captura.py la guarda en PNG)\n"
        "  /toque X Y         simula un toque en (X, Y)\n"
        "Atajos (una letra sola): m = test del microfono, c = recalibrar, r = reiniciar"));
}

void status() {
    const PrefsData& s = prefs::get();
    char hhmm[6];
    appClock::format(appClock::minuteOfDay(), hhmm);
    Serial.printf("zona=%+d hora=%s%s voz=%s\n", s.tzHoras, hhmm, appClock::synced() ? "(ntp)" : "", Voice::stateName());
    Serial.printf("heap=%u min=%u bloque=%u psram=%u mensajes=%d pila libre loop=%u B\n",
                  (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap(),
                  (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), conversation::log().count(),
                  (unsigned)uxTaskGetStackHighWaterMark(nullptr));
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

void applySetting(PrefsData& s) {
    prefs::set(s);
    prefs::save();
    ui::requestRender();
}

void runCommand(const char* line) {
    const char* arg = nullptr;
    PrefsData s = prefs::get();
    if (command(line, "/ayuda", &arg) || command(line, "/help", &arg)) {
        help();
    } else if (command(line, "/borrar", &arg)) {
        conversation::clear();
        Serial.println(F("[chat borrado]"));
    } else if (command(line, "/zona", &arg) && *arg) {
        s.tzHoras = (int8_t)atoi(arg);
        applySetting(s);
        appClock::setTimezone(prefs::get().tzHoras);
        Serial.printf("[zona UTC%+d]\n", prefs::get().tzHoras);
    } else if (command(line, "/escucha", &arg)) {
        Voice::listenNow();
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
    } else if (command(line, "/ir", &arg)) {
        if (!strcmp(arg, "equipos")) ui::go(ScreenId::DEVICES);
        else if (!strcmp(arg, "estado")) ui::go(ScreenId::STATUS);
        else if (!strcmp(arg, "ajustes")) ui::go(ScreenId::SETTINGS);
        else if (!strcmp(arg, "qr")) ui::go(ScreenId::QR);
        else ui::go(ScreenId::CHAT);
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
    if (line[1] == '\0') {   /* atajos de una letra (los de siempre) */
        switch (line[0]) {
            case 'm': case 'M': Voice::requestMicTest(); return;
            case 'c': case 'C': Voice::recalibrate(); return;
            case 'r': case 'R': ESP.restart(); return;
        }
    }
    if (!conversation::submit(line, chat::Origin::SERIAL_PORT))
        Serial.println(F("[no se pudo enviar]"));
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
