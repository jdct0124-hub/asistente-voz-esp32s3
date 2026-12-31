#include "../config/Perfil.h"
#if CON_LLM   /* sin LLM: LlmTaskStub.cpp */
#include "LlmTask.h"

#include <Arduino.h>
#include <esp_heap_caps.h>
#include <esp_partition.h>
#include <esp_random.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <string.h>

#include <atomic>

#include "../config/PantallaConfig.h"
#include "ChatSession.h"
#include "LlamaQ8.h"

namespace llmTask {

namespace {

llm::ModelQ8     s_model;
llm::Tokenizer   s_tok;
llm::Sampler     s_sampler;
llm::ChatSession s_chat(s_model, s_tok, s_sampler);
Info             s_info;

TaskHandle_t       s_task = nullptr;
QueueHandle_t      s_events = nullptr;
std::atomic<bool>  s_busy{false}, s_cancel{false}, s_forget{false};
std::atomic<float> s_lastTps{0.0f};

/* la peticion: la escribe request() solo cuando la tarea esta libre */
char   s_devices[384];
char   s_on[192];
char   s_text[PROMPT_MAX_BYTES];
Params s_params{};

void* allocState(size_t bytes) {
    const uint32_t caps = bytes <= LLM_INTERNAL_MAX ? (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)
                                                    : (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    void* p = heap_caps_aligned_calloc(16, 1, bytes, caps);
    if (!p) p = heap_caps_aligned_calloc(16, 1, bytes, MALLOC_CAP_8BIT);
    return p;
}

void post(const Event& e) { xQueueSend(s_events, &e, portMAX_DELAY); }

/* Una pasada del modelo son decenas de ms; ceder 1 tick por pasada deja
 * correr al IDLE del core 0 (lo vigila el watchdog de tareas, 5 s con panic,
 * sdkconfig del core 3.3.x) a cambio de ~2 % de velocidad. */
void cederCpu() { vTaskDelay(1); }

void postPiece(const char* piece, bool command) {
    Event e{};
    e.type = EventType::PIECE;
    e.command = command;
    size_t len = strlen(piece);
    while (len > 0) {   /* trozos largos (raros) sin partir caracteres UTF-8 */
        size_t n = len < sizeof e.text - 1 ? len : sizeof e.text - 1;
        while (n < len && n > 0 && ((uint8_t)piece[n] & 0xC0) == 0x80) n--;
        memcpy(e.text, piece, n);
        e.text[n] = '\0';
        post(e);
        piece += n;
        len -= n;
    }
}

void turn() {
    if (s_forget.exchange(false)) s_chat.reset();
    s_sampler.temperature = s_params.temperature;
    s_sampler.topp = s_params.topp;
    s_sampler.rng = ((uint64_t)esp_random() << 32) | esp_random() | 1u;

    const int64_t t0 = esp_timer_get_time();
    s_chat.setDevices(s_devices);
    if (s_chat.startTurn(s_on, s_text, s_params.maxTokens)) {
        char piece[48];
        while (!s_cancel.load() && s_chat.next(piece, sizeof piece)) {
            postPiece(piece, s_chat.isCommand());
        }
        if (s_cancel.load()) {
            s_chat.cancel();
            s_chat.next(piece, sizeof piece);   /* cierra el turno con salto */
        }
    }
    const float secs = (esp_timer_get_time() - t0) / 1e6f;
    Event done{};
    done.type = EventType::DONE;
    done.command = s_chat.isCommand();
    done.stop = (uint8_t)s_chat.stopReason();
    done.tokens = (uint16_t)s_chat.generated();
    done.confidence = s_chat.confidence();
    done.tokPerSec = secs > 0 ? s_chat.forwards() / secs : 0.0f;
    done.ms = (uint32_t)(secs * 1000);
    if (s_chat.forwards() > 0) s_lastTps.store(done.tokPerSec);
    post(done);
    s_busy.store(false);
}

void taskMain(void*) {
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        turn();
    }
}

bool fail(const char* why) {
    s_info.ok = false;
    s_info.error = why;
    Serial.printf("[llm] %s\n", why);
    return false;
}

/* Lee los pesos de la particion a PSRAM. La particion lleva, seguidos:
 * modelo (.bin v2) y tokenizador, con una cabecera de 16 B:
 *   "JVS1" | bytes del modelo | bytes del tokenizador | reservado   */
bool loadFromPartition(const uint8_t*& model, size_t& modelBytes, const uint8_t*& tok, size_t& tokBytes) {
    const esp_partition_t* part =
        esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, LLM_PARTITION);
    if (!part) return fail("no hay particion \"llm\" (partitions.csv)");
    uint32_t head[4];
    if (esp_partition_read(part, 0, head, sizeof head) != ESP_OK) return fail("no se puede leer la particion llm");
    if (memcmp(head, "JVS1", 4) != 0) return fail("particion llm vacia: graba el modelo (tools/grabar_modelo.py)");
    modelBytes = head[1];
    tokBytes = head[2];
    if (16 + modelBytes + tokBytes > part->size || modelBytes < 256 || tokBytes < 8) return fail("particion llm corrupta");
    uint8_t* buf = static_cast<uint8_t*>(
        heap_caps_aligned_alloc(16, modelBytes + tokBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!buf) return fail("sin PSRAM para los pesos");
    if (esp_partition_read(part, 16, buf, modelBytes + tokBytes) != ESP_OK) return fail("error leyendo los pesos");
    model = buf;
    tok = buf + modelBytes;
    return true;
}

}  // namespace

bool begin() {
    const uint32_t t0 = millis();
    const uint8_t *model = nullptr, *tok = nullptr;
    size_t modelBytes = 0, tokBytes = 0;
    if (!loadFromPartition(model, modelBytes, tok, tokBytes)) return false;
    if (!s_model.load(model, modelBytes, allocState)) return fail("modelo corrupto o sin memoria");
    s_info.cfg = s_model.config();
    if (!s_tok.load(tok, tokBytes, s_info.cfg.vocab_size, allocState)) return fail("tokenizador corrupto");
    if (!s_sampler.init(s_info.cfg.vocab_size, allocState)) return fail("sin memoria (muestreo)");
    if (!s_chat.init(allocState)) return fail("el tokenizador no tiene <d> <e> <u> <b> <c>");
    s_chat.setYield(cederCpu);
    s_info.params = s_model.paramCount();
    s_info.stateBytes = s_model.stateBytes();
    s_info.modelBytes = modelBytes;

    s_events = xQueueCreate(32, sizeof(Event));
    if (!s_events) return fail("sin memoria (cola)");
    if (xTaskCreatePinnedToCore(taskMain, "llm", LLM_TASK_STACK, nullptr, LLM_TASK_PRIO, &s_task, LLM_TASK_CORE) !=
        pdPASS)
        return fail("no arranca la tarea");
    s_info.loadMs = millis() - t0;
    s_info.ok = true;
    return true;
}

const Info& info() { return s_info; }

bool request(const char* dispositivos, const char* encendidos, const char* frase, const Params& p) {
    if (!s_info.ok) return false;
    bool expected = false;
    if (!s_busy.compare_exchange_strong(expected, true)) return false;
    strlcpy(s_devices, dispositivos ? dispositivos : "", sizeof s_devices);
    strlcpy(s_on, encendidos && *encendidos ? encendidos : "nada", sizeof s_on);
    strlcpy(s_text, frase ? frase : "", sizeof s_text);
    s_params = p;
    s_cancel.store(false);
    xTaskNotifyGive(s_task);
    return true;
}

void forget() { s_forget.store(true); }

void cancel() { s_cancel.store(true); }

bool busy() { return s_busy.load(); }

bool poll(Event& e) { return s_events && xQueueReceive(s_events, &e, 0) == pdTRUE; }

float lastTokPerSec() { return s_lastTps.load(); }

uint32_t stackFree() { return s_task ? uxTaskGetStackHighWaterMark(s_task) : 0; }

}  // namespace llmTask

#endif  // CON_LLM
