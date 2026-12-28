/*
 * LlmTask.h — El modelo de Jarvis corre en su propia tarea FreeRTOS.
 *
 *   loop (core 1) ──request(dispositivos, encendidos, frase)──> LlmTask (core 0, prio 1)
 *        ^────────────── Event{PIECE..., DONE} por una cola ──────────┘
 *
 * Los pesos int8 estan en la particion "llm" (partitions.csv) y se copian a
 * PSRAM al arrancar. La tarea no toca dispositivos, pantalla ni historial:
 * solo devuelve texto; quien decide que hacer con el es Conversation.
 * Prioridad 1 en el core 0: la palabra de activacion (prio 5) y el WiFi le
 * quitan la CPU cuando la necesitan.
 */
#ifndef LLM_TASK_H
#define LLM_TASK_H

#include <stddef.h>
#include <stdint.h>

#include "Llama.h"

namespace llmTask {

struct Params {
    float    temperature;
    float    topp;
    uint16_t maxTokens;
};

enum class EventType : uint8_t { PIECE, DONE };

struct Event {
    EventType type;
    bool      command;         /* la respuesta empezo con <c>: es una orden */
    uint8_t   stop;            /* llm::ChatSession::Stop en DONE */
    uint16_t  tokens;
    float     tokPerSec;       /* pasadas del modelo por segundo  */
    float     confidence;      /* probabilidad media de lo elegido */
    uint32_t  ms;              /* duracion del turno               */
    char      text[24];        /* trozo UTF-8 en PIECE             */
};

struct Info {
    bool        ok = false;
    const char* error = "";
    llm::Config cfg{};
    size_t      params = 0;
    size_t      stateBytes = 0;
    size_t      modelBytes = 0;
    uint32_t    loadMs = 0;
};

bool        begin();          /* lee la particion y arranca la tarea */
const Info& info();

/* dispositivos: "Lampara:tira, Motor uno:motor"; encendidos: "Lampara" o "nada". */
bool  request(const char* dispositivos, const char* encendidos, const char* frase, const Params& p);
void  forget();               /* el siguiente turno empieza sin historia */
void  cancel();
bool  busy();
bool  poll(Event& e);
float lastTokPerSec();
uint32_t stackFree();         /* bytes de pila sin usar nunca (high-water mark) */

}  // namespace llmTask

#endif  // LLM_TASK_H
