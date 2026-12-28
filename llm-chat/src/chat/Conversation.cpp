#include "Conversation.h"

#include <Arduino.h>
#include <stdio.h>
#include <string.h>

#include "../app/Clock.h"
#include "../config/Config.h"
#include "../llm/LlmTask.h"
#include "../storage/Settings.h"

namespace conversation {

namespace {

chat::Log    s_log;
bool         s_generating = false;
chat::Origin s_replyTo = chat::Origin::TOUCH;

/* La respuesta va a serie si la pidio el monitor serie, o si el eco esta activo. */
bool echoReply() { return s_replyTo == chat::Origin::SERIAL_PORT || settings::get().serialEcho; }

void welcome() {
    const llmTask::Info& i = llmTask::info();
    char msg[96];
    if (!i.ok) {
        snprintf(msg, sizeof msg, "ERROR: el modelo no carg\xC3\xB3 (%s)", i.error);
        addSystem(msg);
        return;
    }
    snprintf(msg, sizeof msg, "Modelo %s en la placa: %.2f M par\xC3\xA1metros, sin internet",
             i.name, i.params / 1e6f);
    addSystem(msg);
    addSystem("Es un modelo de cuentos en ingl\xC3\xA9s: escribe el comienzo de una historia, "
              "p. ej. \"Once upon a time\" o \"The cat\"");
}

}  // namespace

void begin() { welcome(); }

const chat::Log& log() { return s_log; }

bool generating() { return s_generating; }

void addSystem(const char* utf8) {
    s_log.add(chat::Author::SYSTEM, chat::Origin::LOCAL, utf8, appClock::minuteOfDay());
}

bool submit(const char* text, chat::Origin origin) {
    /* sin espacios al final: el tokenizador los convierte en un token " "
     * suelto y el modelo arranca peor la continuacion */
    while (*text == ' ') text++;
    char utf8[PROMPT_MAX_BYTES];
    size_t n = strlen(text);
    if (n >= sizeof utf8) n = sizeof utf8 - 1;
    while (n > 0 && ((uint8_t)text[n] & 0xC0) == 0x80) n--;   /* no partir un caracter */
    memcpy(utf8, text, n);
    while (n > 0 && utf8[n - 1] == ' ') n--;
    utf8[n] = '\0';
    if (!*utf8 || s_generating || !llmTask::info().ok) return false;
    const uint16_t now = appClock::minuteOfDay();
    s_log.add(chat::Author::USER, origin, utf8, now);
    s_log.add(chat::Author::BOT, chat::Origin::LOCAL, "", now).done = false;

    const SettingsData& cfg = settings::get();
    if (!llmTask::request(utf8, llmTask::Params{cfg.temperature, cfg.topp, cfg.maxTokens})) {
        chat::Message* m = s_log.last();
        m->done = true;
        s_log.appendToLast("(el modelo est\xC3\xA1 ocupado)");
        return false;
    }
    s_generating = true;
    s_replyTo = origin;
    if (origin != chat::Origin::SERIAL_PORT && cfg.serialEcho) Serial.printf("T\xC3\xBA: %s\n", utf8);
    if (echoReply()) Serial.print("Bot: ");
    return true;
}

void cancel() {
    if (s_generating) llmTask::cancel();
}

void clear() {
    s_log.clear();
    addSystem("Chat borrado");
}

void poll() {
    llmTask::Event e;
    while (llmTask::poll(e)) {
        chat::Message* m = s_log.last();
        const bool target = m && m->author == chat::Author::BOT && !m->done;
        if (e.type == llmTask::EventType::PIECE) {
            if (target) s_log.appendToLast(e.text);
            if (echoReply()) Serial.print(e.text);
            continue;
        }
        s_generating = false;
        if (target) {
            m->done = true;
            m->tokens = e.tokens;
            m->tokPerSec = e.tokPerSec;
            if (m->len == 0) s_log.appendToLast("(sin respuesta)");
            s_log.touch();
        }
        if (echoReply()) {
            Serial.printf("\n[%u tokens, %.1f tok/s%s]\n", e.tokens, e.tokPerSec,
                          e.stop == (uint8_t)llm::Generator::Stop::CANCELLED ? ", parado" : "");
        }
    }
}

}  // namespace conversation
