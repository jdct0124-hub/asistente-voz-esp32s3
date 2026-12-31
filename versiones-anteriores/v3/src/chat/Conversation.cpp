#include "Conversation.h"

#include "../rutinas/Rutinas.h"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <stdio.h>
#include <string.h>

#include <new>

#include "../../command_engine.h"
#include "../../devices.h"
#include "../../net.h"
#include "../../voice.h"
#include "../app/Clock.h"
#include "../config/PantallaConfig.h"
#include "../storage/Prefs.h"

namespace conversation {

namespace {

chat::Log*   s_log = nullptr;          /* en PSRAM (~15 KB) */
Last         s_last;
chat::Origin s_origin = chat::Origin::TOUCH;

const char* origenTexto(chat::Origin o) {
    switch (o) {
        case chat::Origin::VOICE: return "voz";
        case chat::Origin::SERIAL_PORT: return "serie";
        case chat::Origin::WEB: return "web";
        default: return "pantalla";
    }
}

bool echo() { return prefs::get().serialEcho || s_origin == chat::Origin::SERIAL_PORT; }

void publicar(const CmdResult& r) {   /* lo que hacia el loop de v3 tras cada orden */
    if (!r.ok || !r.devId) return;
    Device* d = Devices::byId(r.devId);
    if (!d) return;
    const int nivel = (d->caps & CAP_BRIGHTNESS) ? d->brightness
                    : (d->caps & CAP_POSITION)   ? d->position
                    : (d->caps & CAP_SPEED)      ? d->speed : 100;
    Net::mqttPublishDevice(d->name, d->on, nivel);
}

void anotar(const char* heard, const char* resultado, bool ok, uint32_t ms) {
    strlcpy(s_last.heard, heard, sizeof s_last.heard);
    strlcpy(s_last.result, resultado, sizeof s_last.result);
    s_last.ok = ok;
    s_last.ms = ms;
    s_last.at = millis();
}

void welcome() {
    char msg[96];
    snprintf(msg, sizeof msg, "Asistente listo: %u dispositivos", Devices::count());
    addSystem(msg);
    addSystem("Di \"Jarvis\" y tu orden, o escribe aqu\xC3\xAD: \"enciende la luz\", \"pon la tira en azul\", \"apaga todo\"");
}

}  // namespace

void begin() {
    void* mem = heap_caps_malloc(sizeof(chat::Log), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_log = mem ? new (mem) chat::Log() : new chat::Log();
    welcome();
}

const chat::Log& log() { return *s_log; }

const Last& last() { return s_last; }

void addSystem(const char* utf8) { s_log->add(chat::Author::SYSTEM, chat::Origin::LOCAL, utf8, appClock::minuteOfDay()); }

bool submit(const char* text, chat::Origin origin) {
    char heard[PROMPT_MAX_BYTES];
    while (*text == ' ') text++;
    size_t n = strlen(text);
    if (n >= sizeof heard) n = sizeof heard - 1;
    while (n > 0 && ((uint8_t)text[n] & 0xC0) == 0x80) n--;   /* no partir un caracter */
    memcpy(heard, text, n);
    while (n > 0 && heard[n - 1] == ' ') n--;
    heard[n] = '\0';
    if (!heard[0]) return false;

    s_origin = origin;
    s_log->add(chat::Author::USER, origin, heard, appClock::minuteOfDay());
    if (echo() && origin != chat::Origin::SERIAL_PORT) Serial.printf("T\xC3\xBA (%s): %s\n", origenTexto(origin), heard);

    /* v3.4: el nombre de una rutina ("buenas noches") la ejecuta entera */
    rutinas::Resultado rr;
    if (rutinas::porVoz(heard, rr)) {
        chat::Message& mr = s_log->add(chat::Author::BOT, chat::Origin::LOCAL, rr.resumen, appClock::minuteOfDay());
        mr.command = true;
        mr.failed = rr.hechas != rr.total;
        s_log->touch();
        if (echo()) Serial.printf("Asistente: %s\n", rr.resumen);
        if (origin == chat::Origin::VOICE) Voice::setResult(rr.hechas == rr.total);
        return true;
    }

    const uint32_t t0 = millis();
    CmdResult r = CommandEngine::run(String(heard), origenTexto(origin));
    publicar(r);
    const uint32_t ms = millis() - t0;

    char msg[200];
    snprintf(msg, sizeof msg, "%s %s", r.ok ? "\xE2\x9C\x93" : "\xE2\x9C\x97", r.mensaje.c_str());
    chat::Message& m = s_log->add(chat::Author::BOT, chat::Origin::LOCAL, msg, appClock::minuteOfDay());
    m.command = true;
    m.failed = !r.ok;
    m.ms = (uint16_t)(ms > 65535 ? 65535 : ms);
    s_log->touch();
    anotar(heard, r.mensaje.c_str(), r.ok, ms);
    if (echo()) Serial.printf("Asistente: %s\n", msg);
    if (origin == chat::Origin::VOICE) Voice::setResult(r.ok);
    return true;
}

void clear() {
    s_log->clear();
    addSystem("Chat borrado");
}

}  // namespace conversation
