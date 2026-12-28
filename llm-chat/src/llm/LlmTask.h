/*
 * LlmTask.h — El LLM corre en su propia tarea FreeRTOS (core 0).
 *
 *   UI (core 1) ──request(prompt)──> LlmTask ──Event{PIECE..., DONE}──> cola ──> UI
 *
 * La UI nunca espera al modelo: pide una respuesta y va recogiendo trozos
 * con poll() mientras dibuja. La tarea no toca el historial ni la pantalla.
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
    uint8_t   stop;            /* llm::Generator::Stop en DONE */
    uint16_t  tokens;          /* tokens nuevos en DONE        */
    uint16_t  promptTokens;
    float     tokPerSec;       /* pasadas del modelo por segundo (prompt incluido) */
    char      text[24];        /* trozo UTF-8 en PIECE         */
};

struct Info {
    bool        ok = false;
    const char* error = "";
    const char* name = "";
    llm::Config cfg{};
    size_t      params = 0;
    size_t      stateBytes = 0;
    uint32_t    loadMs = 0;
    bool        dsp = false;   /* producto escalar con ESP-DSP verificado */
};

/* Carga el modelo (bloquea ~0,1 s) y arranca la tarea. */
bool        begin();
const Info& info();

bool  request(const char* prompt, const Params& p);   /* false si ocupado o sin modelo */
void  cancel();
bool  busy();
bool  poll(Event& e);                                /* no bloquea */
float lastTokPerSec();

}  // namespace llmTask

#endif  // LLM_TASK_H
