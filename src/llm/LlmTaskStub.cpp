/*
 * LlmTaskStub.cpp — llmTask cuando se compila sin LLM (CON_LLM=0).
 * info().ok es false, asi que Conversation manda todo a las reglas
 * (soloReglas), que es exactamente el comportamiento de la v3.
 */
#include "../config/Perfil.h"
#if !CON_LLM

#include "LlmTask.h"

namespace llmTask {

namespace {
Info s_info = [] {
    Info i;
    i.error = "firmware sin LLM";
    return i;
}();
}  // namespace

bool        begin() { return false; }
const Info& info() { return s_info; }
bool        request(const char*, const char*, const char*, const Params&) { return false; }
void        forget() {}
void        cancel() {}
bool        busy() { return false; }
bool        poll(Event&) { return false; }
float       lastTokPerSec() { return 0.0f; }
uint32_t    stackFree() { return 0; }

}  // namespace llmTask

#endif  // !CON_LLM
