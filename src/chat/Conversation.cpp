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
#include "../llm/ChatSession.h"
#include "../llm/LlmTask.h"
#include "../storage/Prefs.h"

namespace conversation {

namespace {

chat::Log*   s_log = nullptr;          /* en PSRAM (~15 KB) */
Last         s_last;
bool         s_generating = false;
chat::Origin s_origin = chat::Origin::TOUCH;
char         s_heard[PROMPT_MAX_BYTES];
char         s_cmd[160];
uint32_t     s_t0 = 0;

const char* tipoPalabra(DevType t) {   /* como en entrenamiento/domotica.py */
    switch (t) {
        case DT_LED: return "luz";
        case DT_BULB: return "bombillo";
        case DT_RGB: return "rgb";
        case DT_STRIP: return "tira";
        case DT_MOTOR: return "motor";
        case DT_CURTAIN: return "cortina";
        default: return "otro";
    }
}

bool encendido(const Device& d) { return d.type == DT_CURTAIN ? d.position > 0 : d.on; }

void listas(char* devs, size_t dn, char* on, size_t onn) {
    devs[0] = on[0] = '\0';
    for (uint8_t i = 0; i < Devices::count(); i++) {
        const Device& d = *Devices::get(i);
        char item[48];
        snprintf(item, sizeof item, "%s%s:%s", devs[0] ? ", " : "", d.name, tipoPalabra(d.type));
        strlcat(devs, item, dn);
        if (encendido(d)) {
            if (on[0]) strlcat(on, ", ", onn);
            strlcat(on, d.name, onn);
        }
    }
    if (!on[0]) strlcpy(on, "nada", onn);
}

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

/* Ejecuta la orden del LLM o, si toca, las reglas sobre la frase original. */
CmdResult resolver(const char* cmd, const char* original, float conf, chat::Via& via) {
    String origen = origenTexto(s_origin);
    const bool fiable = conf >= prefs::get().confMin;
    if (fiable) {
        CmdResult r = CommandEngine::run(String(cmd), (origen + "+llm").c_str());
        via = chat::Via::LLM;
        if (r.ok) return r;
        CmdResult r2 = CommandEngine::run(String(original), origen.c_str());
        if (r2.ok) { via = chat::Via::RULES; return r2; }
        return r;
    }
    CmdResult r = CommandEngine::run(String(original), origen.c_str());
    via = chat::Via::RULES;
    if (r.ok) return r;
    CmdResult r2 = CommandEngine::run(String(cmd), (origen + "+llm").c_str());
    if (r2.ok || !r.entendido) { via = chat::Via::LLM; return r2; }
    return r;
}

void anotar(const char* llm, const char* resultado, chat::Via via, bool ok, float conf, uint32_t ms) {
    strlcpy(s_last.heard, s_heard, sizeof s_last.heard);
    strlcpy(s_last.llm, llm, sizeof s_last.llm);
    strlcpy(s_last.result, resultado, sizeof s_last.result);
    s_last.via = via;
    s_last.ok = ok;
    s_last.confidence = conf;
    s_last.ms = ms;
    s_last.at = millis();
}

void terminarVoz(bool ok) {
    if (s_origin == chat::Origin::VOICE) Voice::setResult(ok);
}

/* Sin LLM: el comportamiento de v3. */
void soloReglas(const char* text) {
    const uint32_t t0 = millis();
    CmdResult r = CommandEngine::run(String(text), origenTexto(s_origin));
    publicar(r);
    char msg[200];
    snprintf(msg, sizeof msg, "%s %s", r.ok ? "\xE2\x9C\x93" : "\xE2\x9C\x97", r.mensaje.c_str());
    chat::Message& m = s_log->add(chat::Author::BOT, chat::Origin::LOCAL, msg, appClock::minuteOfDay());
    m.via = chat::Via::RULES;
    m.failed = !r.ok;
    m.ms = (uint16_t)(millis() - t0);
    anotar("", r.mensaje.c_str(), chat::Via::RULES, r.ok, 0.0f, millis() - t0);
    if (echo()) Serial.printf("Jarvis: %s\n", msg);
    terminarVoz(r.ok);
}

void welcome() {
    const llmTask::Info& i = llmTask::info();
    char msg[128];
    if (i.ok) {
        snprintf(msg, sizeof msg, "Jarvis listo: modelo de %.1f M par\xC3\xA1metros en la placa, %u dispositivos",
                 i.params / 1e6f, Devices::count());
    } else {
        snprintf(msg, sizeof msg, "Sin modelo (%s): uso las reglas de siempre", i.error);
    }
    addSystem(msg);
    addSystem("Di \"Jarvis\" y tu orden, o escribe aqu\xC3\xAD: \"enciende la luz\", \"tengo calor\", \"apaga todo\"");
}

}  // namespace

void begin() {
    void* mem = heap_caps_malloc(sizeof(chat::Log), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_log = mem ? new (mem) chat::Log() : new chat::Log();
    welcome();
}

const chat::Log& log() { return *s_log; }

const Last& last() { return s_last; }

bool generating() { return s_generating; }

void addSystem(const char* utf8) { s_log->add(chat::Author::SYSTEM, chat::Origin::LOCAL, utf8, appClock::minuteOfDay()); }

bool submit(const char* text, chat::Origin origin) {
    while (*text == ' ') text++;
    size_t n = strlen(text);
    if (n >= sizeof s_heard) n = sizeof s_heard - 1;
    while (n > 0 && ((uint8_t)text[n] & 0xC0) == 0x80) n--;   /* no partir un caracter */
    memcpy(s_heard, text, n);
    while (n > 0 && s_heard[n - 1] == ' ') n--;
    s_heard[n] = '\0';
    if (!s_heard[0] || s_generating) return false;

    s_origin = origin;
    s_log->add(chat::Author::USER, origin, s_heard, appClock::minuteOfDay());
    if (echo() && origin != chat::Origin::SERIAL_PORT) Serial.printf("T\xC3\xBA (%s): %s\n", origenTexto(origin), s_heard);

    /* v3.4: el nombre de una rutina ("buenas noches") la ejecuta entera */
    rutinas::Resultado rr;
    if (rutinas::porVoz(s_heard, rr)) {
        chat::Message& mr = s_log->add(chat::Author::BOT, chat::Origin::LOCAL, rr.resumen, appClock::minuteOfDay());
        mr.via = chat::Via::RULES;
        mr.failed = rr.hechas != rr.total;
        s_log->touch();
        if (echo()) Serial.printf("Asistente: %s\n", rr.resumen);
        if (origin == chat::Origin::VOICE) Voice::setResult(rr.hechas == rr.total);
        return true;
    }

    const PrefsData& p = prefs::get();
    if (!p.useLlm || !llmTask::info().ok) {
        soloReglas(s_heard);
        return true;
    }
    static char devs[384], on[192];
    listas(devs, sizeof devs, on, sizeof on);
    s_cmd[0] = '\0';
    s_log->add(chat::Author::BOT, chat::Origin::LOCAL, "", appClock::minuteOfDay()).done = false;
    if (!llmTask::request(devs, on, s_heard, llmTask::Params{p.temperature, p.topp, p.maxTokens})) {
        s_log->appendToLast("(modelo ocupado)");   /* que lo resuelvan las reglas */
        s_log->last()->done = true;
        soloReglas(s_heard);
        return true;
    }
    s_generating = true;
    s_t0 = millis();
    return true;
}

void cancel() {
    if (s_generating) llmTask::cancel();
}

void clear() {
    s_log->clear();
    llmTask::forget();
    addSystem("Chat borrado");
}

void poll() {
    llmTask::Event e;
    while (llmTask::poll(e)) {
        chat::Message* m = s_log->last();
        const bool target = m && m->author == chat::Author::BOT && !m->done;
        if (e.type == llmTask::EventType::PIECE) {
            if (e.command) strlcat(s_cmd, e.text, sizeof s_cmd);
            else if (target) s_log->appendToLast(e.text);
            continue;
        }
        s_generating = false;
        const uint32_t ms = millis() - s_t0;
        bool ok = true;
        chat::Via via = chat::Via::NONE;
        const char* cmd = s_cmd[0] == ' ' ? s_cmd + 1 : s_cmd;
        if (e.command && e.stop != (uint8_t)llm::ChatSession::Stop::CANCELLED) {
            CmdResult r = resolver(cmd, s_heard, e.confidence, via);
            publicar(r);
            ok = r.ok;
            char msg[200];
            snprintf(msg, sizeof msg, "%s %s", ok ? "\xE2\x9C\x93" : "\xE2\x9C\x97", r.mensaje.c_str());
            if (target) s_log->appendToLast(msg);
            anotar(cmd, r.mensaje.c_str(), via, ok, e.confidence, ms);
        } else {
            if (target && m->len == 0) s_log->appendToLast(e.command ? "(cancelado)" : "...");
            anotar("", target ? m->text : "", chat::Via::NONE, true, e.confidence, ms);
        }
        if (target) {
            m->done = true;
            m->failed = !ok;
            m->via = via;
            m->tokens = e.tokens;
            m->tokPerSec = e.tokPerSec;
            m->confidence = e.confidence;
            m->ms = (uint16_t)(ms > 65535 ? 65535 : ms);
            s_log->touch();
        }
        if (echo()) {
            Serial.printf("Jarvis: %s\n", target ? m->text : "");
            if (e.command) Serial.printf("  [LLM: \"%s\" confianza %.0f%%, %s, %u ms, %.1f tok/s]\n", cmd,
                                         e.confidence * 100, via == chat::Via::LLM ? "orden del LLM" : "reglas", ms,
                                         e.tokPerSec);
        }
        terminarVoz(ok);
    }
}

}  // namespace conversation
