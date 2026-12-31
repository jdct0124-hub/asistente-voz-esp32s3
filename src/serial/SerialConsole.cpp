#include "SerialConsole.h"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <Preferences.h>
#include <nvs.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../voice.h"
#include "../app/Clock.h"
#include "../display/Touch.h"
#include "../app/App.h"
#include "../app/Fabrica.h"
#include "../../config.h"
#include "../../net.h"
#include "../chat/Conversation.h"
#include "../config/PantallaConfig.h"
#include "../display/Frame.h"
#include "../llm/LlmTask.h"
#include "../storage/Prefs.h"
#include "../ui/Ui.h"

namespace serialConsole {

namespace {

char   s_line[PROMPT_MAX_BYTES];
size_t s_len = 0;
bool   s_overflow = false;

void help() {
    Serial.println(F(
        "\nEscribe una orden o una frase y pulsa Enter: va al chat de la pantalla y " PERFIL_NOMBRE " responde.\n"
        "Ordenes:\n"
        "  /ayuda             esta ayuda\n"
        "  /parar             corta la respuesta en curso\n"
        "  /borrar            borra el chat (y la memoria de la conversacion)\n"
        "  /llm on|off        interpretar con el modelo o solo con las reglas (perfil con LLM)\n"
        "  /conf 0.6          confianza minima para fiarse de la orden del modelo\n"
        "  /temp 0.7          temperatura de la charla (las ordenes van siempre sin azar)\n"
        "  /tokens 64         tokens maximos por respuesta\n"
        "  /zona -5           zona horaria (UTC) para la hora por NTP\n"
        "  /hora 14:30        hora manual (si no hay NTP)\n"
        "  /escucha           como \"Hablar ahora\" de la web\n"
        "  /estado            modelo, memoria y velocidad\n"
        "  /ir chat|equipos|estado|ajustes|qr   cambia de pestana;  /calibrar  tactil\n"
        "  /captura           vuelca la pantalla (python tools/captura.py la guarda en PNG)\n"
        "  /toque X Y         simula un toque en (X, Y)\n"
        "  /fabrica           prueba de fabrica (informe con el numero de serie)\n"
        "  /diag              serie, reinicios y memoria interna (para la prueba larga)\n"
        "  /wit               prueba la conexion TLS con wit.ai\n"
        "  /nvs [limpiar]     que ocupa la NVS; limpiar borra lo de otros firmwares\n"
        "  /restablecer BORRAR  borra WiFi, tokens, equipos y rutinas y reinicia\n"
        "Atajos (una letra sola): m = test del microfono, c = recalibrar, r = reiniciar"));
}

void status() {
    const llmTask::Info& i = llmTask::info();
    const PrefsData& s = prefs::get();
    char hhmm[6];
    appClock::format(appClock::minuteOfDay(), hhmm);
    if (i.ok)
        Serial.printf("modelo: %u params dim=%d capas=%d vocab=%d ctx=%d estado=%u KB pesos=%u KB carga=%lu ms\n",
                      (unsigned)i.params, (int)i.cfg.dim, (int)i.cfg.n_layers, (int)i.cfg.vocab_size, (int)i.cfg.seq_len,
                      (unsigned)(i.stateBytes / 1024), (unsigned)(i.modelBytes / 1024), (unsigned long)i.loadMs);
    else
        Serial.printf("modelo: NO (%s)\n", i.error);
    Serial.printf("llm=%d conf=%.2f temp=%.1f tokens=%u zona=%+d hora=%s%s generando=%d ult=%.1f tok/s voz=%s\n",
                  s.useLlm, s.confMin, s.temperature, s.maxTokens, s.tzHoras, hhmm, appClock::synced() ? "(ntp)" : "",
                  conversation::generating(), llmTask::lastTokPerSec(), Voice::stateName());
    Serial.printf("heap=%u min=%u bloque=%u psram=%u mensajes=%d pila libre: loop=%u llm=%u B\n",
                  (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap(),
                  (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), conversation::log().count(),
                  (unsigned)uxTaskGetStackHighWaterMark(nullptr), (unsigned)llmTask::stackFree());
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
    } else if (command(line, "/parar", &arg) || command(line, "/stop", &arg)) {
        conversation::cancel();
    } else if (command(line, "/borrar", &arg)) {
        conversation::clear();
        Serial.println(F("[chat borrado]"));
    } else if (command(line, "/llm", &arg) && *arg) {
        s.useLlm = strcmp(arg, "off") != 0 && strcmp(arg, "0") != 0;
        applySetting(s);
        Serial.printf("[llm %s]\n", prefs::get().useLlm ? "activado" : "desactivado: solo reglas");
    } else if (command(line, "/conf", &arg) && *arg) {
        s.confMin = (float)atof(arg);
        applySetting(s);
        Serial.printf("[confianza minima %.2f]\n", prefs::get().confMin);
    } else if (command(line, "/zona", &arg) && *arg) {
        s.tzHoras = (int8_t)atoi(arg);
        applySetting(s);
        appClock::setTimezone(prefs::get().tzHoras);
        Serial.printf("[zona UTC%+d]\n", prefs::get().tzHoras);
    } else if (command(line, "/escucha", &arg)) {
        Voice::listenNow();
    } else if (command(line, "/temp", &arg) && *arg) {
        s.temperature = (float)atof(arg);
        applySetting(s);
        Serial.printf("[temperatura %.1f]\n", prefs::get().temperature);
    } else if (command(line, "/topp", &arg) && *arg) {
        s.topp = (float)atof(arg);
        applySetting(s);
        Serial.printf("[top-p %.2f]\n", prefs::get().topp);
    } else if (command(line, "/tokens", &arg) && *arg) {
        s.maxTokens = (uint16_t)atoi(arg);
        applySetting(s);
        Serial.printf("[tokens %u]\n", prefs::get().maxTokens);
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
    } else if (command(line, "/fabrica", &arg)) {
        fabrica::prueba();
    } else if (command(line, "/diag", &arg)) {
        char causas[200];
        app::causasReinicio(causas, sizeof causas);
        Serial.printf("[diag] serie=%s fw=%s uptime=%lu s seguro=%d heap_int=%u min_int=%u bloque_int=%u psram=%u\n",
                      fabrica::numeroSerie(), FW_VERSION, (unsigned long)(millis() / 1000), app::modoSeguro(),
                      (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                      (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                      (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                      (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
        Serial.printf("[diag] reinicios: %s\n", causas);
    } else if (command(line, "/nvs", &arg) && !strcmp(arg, "limpiar")) {
        /* Borra lo que otros firmwares dejaron en esta placa (la NVS es de 20 KB y,
         * llena, no se guardan ni las sesiones web ni el historial). Conserva lo
         * del asistente y lo del WiFi/radio. La calibracion (en RAM) se guarda
         * despues en "pantalla", por si estaba en un espacio de otra version. */
        static const char* const kNuestros[] = {"asistente", "pantalla", "diag", "web", "nvs.net80211", "phy"};
        char lista[24][16];
        int nl = 0;
        nvs_iterator_t it = nullptr;
        for (esp_err_t e = nvs_entry_find(NVS_DEFAULT_PART_NAME, nullptr, NVS_TYPE_ANY, &it); e == ESP_OK;
             e = nvs_entry_next(&it)) {
            nvs_entry_info_t info;
            nvs_entry_info(it, &info);
            bool nuestro = false, visto = false;
            for (const char* k : kNuestros) nuestro |= !strcmp(info.namespace_name, k);
            for (int i = 0; i < nl; i++) visto |= !strcmp(lista[i], info.namespace_name);
            if (!nuestro && !visto && nl < 24) strlcpy(lista[nl++], info.namespace_name, sizeof lista[0]);
        }
        nvs_release_iterator(it);
        for (int i = 0; i < nl; i++) {
            Preferences p;
            if (p.begin(lista[i], false)) {
                p.clear();
                p.end();
                Serial.printf("[nvs] borrado \"%s\"\n", lista[i]);
            }
        }
        Serial.printf("[nvs] calibracion %s\n", touch::saveCalibration() ? "guardada" : "NO guardada");
        Serial.println(F("[nvs] listo: escribe /nvs para ver lo que queda"));
    } else if (command(line, "/nvs", &arg)) {   /* que ocupa la NVS, por espacio de nombres */
        nvs_stats_t st;
        if (nvs_get_stats(nullptr, &st) == ESP_OK)
            Serial.printf("[nvs] usadas %u, libres %u, espacios %u\n", (unsigned)st.used_entries,
                          (unsigned)st.free_entries, (unsigned)st.namespace_count);
        nvs_iterator_t it = nullptr;
        esp_err_t e = nvs_entry_find(NVS_DEFAULT_PART_NAME, nullptr, NVS_TYPE_ANY, &it);
        char ns[16] = "";
        int n = 0;
        while (e == ESP_OK) {
            nvs_entry_info_t info;
            nvs_entry_info(it, &info);
            if (strcmp(info.namespace_name, ns) != 0) {
                if (ns[0]) Serial.printf("[nvs]   %-15s %d claves\n", ns, n);
                strlcpy(ns, info.namespace_name, sizeof ns);
                n = 0;
            }
            n++;
            e = nvs_entry_next(&it);
        }
        if (ns[0]) Serial.printf("[nvs]   %-15s %d claves\n", ns, n);
        nvs_release_iterator(it);
    } else if (command(line, "/wit", &arg)) {
        String det;
        const bool ok = Net::witTest(det);
        Serial.printf("[wit] %s: %s\n", ok ? "OK" : "FALLO", det.c_str());
    } else if (command(line, "/restablecer", &arg)) {
        if (!strcmp(arg, "BORRAR")) fabrica::restablecer();
        else Serial.println(F("[escribe /restablecer BORRAR para confirmar]"));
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
    if (line[1] == '\0') {   /* atajos de una letra de v3 */
        switch (line[0]) {
            case 'm': case 'M': Voice::requestMicTest(); return;
            case 'c': case 'C': Voice::recalibrate(); return;
            case 'r': case 'R': ESP.restart(); return;
        }
    }
    if (conversation::generating()) {
        Serial.println(F("\n[espera: el modelo aun esta respondiendo, o escribe /parar]"));
        return;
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
