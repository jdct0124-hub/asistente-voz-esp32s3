/*
 * Conversation.h — Une voz, pantalla, serie y motor de comandos (loopTask).
 *
 *   frase (voz / pantalla / serie)
 *     -> burbuja del usuario
 *     -> command_engine (el motor de reglas de v3, sin cambios) la ejecuta
 *     -> burbuja de respuesta con check o cruz y lo que hizo
 *     -> MQTT (si esta configurado), como en v3
 *     -> si vino por voz, Voice::setResult() pone el LED en verde o rojo
 *
 * Es exactamente lo que hacia loop() en v3, mas el historial para la pantalla.
 */
#ifndef CHAT_CONVERSATION_H
#define CHAT_CONVERSATION_H

#include "ChatLog.h"

namespace conversation {

/* Lo ultimo que se interpreto, para la pantalla ESTADO. */
struct Last {
    char     heard[160] = "";        /* lo que llego (wit.ai, teclado...)  */
    char     result[160] = "";       /* lo que hizo command_engine          */
    bool     ok = false;
    uint32_t ms = 0;
    uint32_t at = 0;                 /* millis() */
};

void begin();
bool submit(const char* text, chat::Origin origin);   /* false si vacio */
void clear();
void addSystem(const char* utf8);
const chat::Log& log();
const Last&      last();

}  // namespace conversation

#endif  // CHAT_CONVERSATION_H
