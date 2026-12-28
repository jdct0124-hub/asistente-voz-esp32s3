/*
 * ChatSession.h — Conversacion con el modelo de Jarvis, turno a turno.
 *
 * Construye exactamente la secuencia con la que se entreno el modelo
 * (entrenamiento/preparar_datos.py):
 *
 *   BOS <d> Lampara:tira, Motor uno:motor \n            <- cabecera (setDevices)
 *       <e> nada \n <u> enciende la lampara \n <b>      <- startTurn
 *       <c> enciende Lampara \n                          <- lo genera el modelo
 *       <e> Lampara \n <u> ... \n <b> ...
 *
 * La cache KV se conserva entre turnos: cada orden nueva solo procesa sus
 * propios tokens (~20), no toda la conversacion. Si un turno no cabe en el
 * contexto, se olvida la historia y se rehace la cabecera.
 *
 * Primer token de la respuesta: el mas probable (sin azar). Si es <c>, es
 * una orden y el resto tambien se genera sin azar (fiable); si no, es charla
 * y se usa la temperatura del Sampler. confidence() = probabilidad media de
 * los tokens elegidos: baja = el modelo duda.
 *
 * Puro (sin Arduino): se prueba en el PC.
 */
#ifndef LLM_CHAT_SESSION_H
#define LLM_CHAT_SESSION_H

#include "Llama.h"

namespace llm {

class ChatSession {
public:
    enum class Stop : uint8_t { NONE, END, MAX_TOKENS, CONTEXT_FULL, CANCELLED, ERROR };

    ChatSession(Transformer& m, Tokenizer& t, Sampler& s) : model_(m), tok_(t), sampler_(s) {}
    /* false si el tokenizador no tiene las piezas especiales (<d> <e> <u> <b> <c>). */
    bool init(AllocFn alloc);
    /* Se llama tras cada pasada del modelo. En la placa cede la CPU: procesar
     * un prompt largo sin ceder dispararia el watchdog de tareas (5 s, core 0). */
    void setYield(void (*fn)()) { yield_ = fn; }

    /* "Nombre:tipo, Nombre:tipo". Si cambia, se reinicia la conversacion. */
    void setDevices(const char* list);
    void reset();   /* olvida la historia (la cabecera se rehace en el siguiente turno) */

    /* encendidos: "Lampara, Motor uno" o "nada". */
    bool startTurn(const char* encendidos, const char* user, int maxNew);
    /* Siguiente trozo de texto de la respuesta (sin la marca <c>). false = fin. */
    bool next(char* piece, size_t cap);
    void cancel() { stop_ = Stop::CANCELLED; }

    bool  isCommand() const { return command_; }
    float confidence() const { return generated_ ? probSum_ / generated_ : 0.0f; }
    Stop  stopReason() const { return stop_; }
    int   generated() const { return generated_; }
    int   forwards() const { return forwards_; }
    int   contextTokens() const { return nCtx_; }
    bool  historyDropped() const { return dropped_; }

private:
    bool append(int id);
    bool appendText(const char* text);
    bool buildHeader();
    bool appendTurn(const char* encendidos, const char* user);
    int  pick(float* logits, bool greedy);

    Transformer& model_;
    Tokenizer&   tok_;
    Sampler&     sampler_;
    int   D_ = -1, E_ = -1, U_ = -1, B_ = -1, C_ = -1, NL_ = -1;
    int*  ctx_ = nullptr;
    int*  scratch_ = nullptr;
    int   nCtx_ = 0, pos_ = 0, generated_ = 0, maxNew_ = 0, forwards_ = 0;
    char  devices_[384] = {};
    bool  command_ = false, dropped_ = false;
    float probSum_ = 0.0f;
    Stop  stop_ = Stop::NONE;
    void (*yield_)() = nullptr;
};

}  // namespace llm

#endif  // LLM_CHAT_SESSION_H
