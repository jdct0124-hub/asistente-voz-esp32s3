/*
 * ChatLog.h — Historial de mensajes del chat (anillo de tamano fijo).
 *
 * Solo lo toca loopTask (UI, voz entregada, serie): la tarea del LLM no
 * escribe aqui, manda trozos por una cola y Conversation los anade. Por eso
 * no lleva cerrojos. Cuando se llena, se descarta el mensaje mas antiguo.
 *
 * Puro (sin Arduino): se prueba en el PC.
 */
#ifndef CHAT_LOG_H
#define CHAT_LOG_H

#include <stddef.h>
#include <stdint.h>

namespace chat {

enum class Author : uint8_t { USER, BOT, SYSTEM };
enum class Origin : uint8_t { TOUCH, SERIAL_PORT, LOCAL, VOICE, WEB };
/* Quien resolvio una orden: nadie (charla), el LLM o las reglas de command_engine. */
enum class Via : uint8_t { NONE, LLM, RULES };

constexpr size_t kMaxText = 480;    /* respuestas cortas; las frases de voz < 256 B */
constexpr int    kCapacity = 30;

struct Message {
    Author   author = Author::SYSTEM;
    Origin   origin = Origin::LOCAL;
    bool     done = true;          /* false mientras el bot escribe */
    bool     truncated = false;
    uint16_t minute = 0;           /* minuto del dia (0..1439)      */
    uint16_t tokens = 0;
    float    tokPerSec = 0.0f;
    float    confidence = 0.0f;    /* del LLM, 0..1                 */
    uint16_t ms = 0;               /* lo que tardo la respuesta     */
    Via      via = Via::NONE;
    bool     failed = false;       /* orden que no se pudo ejecutar */
    uint16_t len = 0;
    char     text[kMaxText] = {};
};

class Log {
public:
    void clear();
    /* Copia `text` (se recorta si no cabe). Nunca falla: si esta lleno,
     * sale el mas antiguo. */
    Message& add(Author author, Origin origin, const char* text, uint16_t minute);
    /* Anade al ultimo mensaje. Si esta vacio, quita los espacios iniciales.
     * false si no cupo entero (queda marcado como truncado). */
    bool appendToLast(const char* piece);
    void touch() { revision_++; }   /* tras cambiar campos de last() */

    int            count() const { return count_; }
    const Message& at(int i) const;   /* 0 = el mas antiguo */
    Message*       last();
    uint32_t       revision() const { return revision_; }

private:
    Message  items_[kCapacity];
    int      first_ = 0, count_ = 0;
    uint32_t revision_ = 0;
};

}  // namespace chat

#endif  // CHAT_LOG_H
