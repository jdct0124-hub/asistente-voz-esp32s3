/*
 * Conversation.h — Une historial, LLM y serie. Corre en loopTask.
 *
 * Un mensaje (de la pantalla o del monitor serie) entra por submit(): se
 * anade al historial, se abre una burbuja vacia del bot ("escribiendo...")
 * y se pide la respuesta a LlmTask. poll() va pegando los trozos que llegan
 * en esa burbuja y, si toca, los copia por serie.
 *
 * Cada mensaje es un prompt independiente: el modelo es de cuentos y
 * continua el texto que recibe; no recuerda los turnos anteriores.
 */
#ifndef CHAT_CONVERSATION_H
#define CHAT_CONVERSATION_H

#include "ChatLog.h"

namespace conversation {

void begin();                     /* mensajes de bienvenida */
void poll();                      /* llamar en cada vuelta de loop() */
bool submit(const char* utf8, chat::Origin origin);   /* false si vacio u ocupado */
void cancel();
void clear();
void addSystem(const char* utf8);
bool generating();
const chat::Log& log();

}  // namespace conversation

#endif  // CHAT_CONVERSATION_H
