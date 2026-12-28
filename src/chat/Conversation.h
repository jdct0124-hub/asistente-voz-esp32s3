/*
 * Conversation.h — Une voz, pantalla, serie, LLM y motor de comandos (loopTask).
 *
 *   frase (voz / pantalla / serie)
 *     -> burbuja del usuario + burbuja "escribiendo..." de Jarvis
 *     -> LlmTask con la lista de dispositivos y cuales estan encendidos
 *     -> respuesta:
 *          "<c> orden"  -> command_engine (el de v3) la ejecuta
 *                          confianza >= umbral: primero la orden del LLM, si falla las reglas
 *                          confianza <  umbral: primero las reglas, si no entienden la del LLM
 *          charla       -> se muestra tal cual
 *     -> si vino por voz, Voice::setResult() pone el LED en verde o rojo
 *
 * Sin modelo, o con el LLM desactivado en AJUSTES, todo va directo a las
 * reglas, como en v3.
 */
#ifndef CHAT_CONVERSATION_H
#define CHAT_CONVERSATION_H

#include "ChatLog.h"

namespace conversation {

/* Lo ultimo que se interpreto, para la pantalla ESTADO. */
struct Last {
    char     heard[160] = "";        /* lo que llego (wit.ai, teclado...)  */
    char     llm[160] = "";          /* lo que propuso el LLM              */
    char     result[160] = "";       /* lo que hizo command_engine          */
    chat::Via via = chat::Via::NONE;
    bool     ok = false;
    float    confidence = 0.0f;
    uint32_t ms = 0;
    uint32_t at = 0;                 /* millis() */
};

void begin();
void poll();                                          /* cada vuelta de loop() */
bool submit(const char* text, chat::Origin origin);   /* false si vacio u ocupado */
void cancel();
void clear();
void addSystem(const char* utf8);
bool generating();
const chat::Log& log();
const Last&      last();

}  // namespace conversation

#endif  // CHAT_CONVERSATION_H
