#include "LlmTask.h"

#include <Arduino.h>
#include <dsps_dotprod.h>
#include <esp_heap_caps.h>
#include <esp_random.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <math.h>
#include <string.h>

#include <atomic>

#include "../config/Config.h"
#include "ModelData.h"

namespace llmTask {

namespace {

llm::Model     s_model;
llm::Tokenizer s_tok;
llm::Sampler   s_sampler;
llm::Generator s_gen(s_model, s_tok, s_sampler);
Info           s_info;

TaskHandle_t  s_task = nullptr;
QueueHandle_t s_events = nullptr;
std::atomic<bool>  s_busy{false};
std::atomic<bool>  s_cancel{false};
std::atomic<float> s_lastTps{0.0f};
char   s_prompt[PROMPT_MAX_BYTES];
Params s_params{};

/* Buffers pequenos (activaciones, logits) en RAM interna; la cache KV y los
 * pesos, en PSRAM. Todo alineado a 16 B (lo pide el SIMD del S3) y a cero. */
void* allocState(size_t bytes) {
    const uint32_t caps = bytes <= LLM_INTERNAL_MAX ? (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)
                                                    : (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    void* p = heap_caps_aligned_calloc(16, 1, bytes, caps);
    if (!p) p = heap_caps_aligned_calloc(16, 1, bytes, MALLOC_CAP_8BIT);
    return p;
}

void matmulDsp(float* xout, const float* x, const float* w, int n, int d) {
    for (int i = 0; i < d; i++) {
        float v = 0.0f;
        dsps_dotprod_f32(w + (size_t)i * n, x, &v, n);
        xout[i] = v;
    }
}

/* ESP-DSP debe dar lo mismo que la version C (salvo redondeo). */
bool dspMatchesReference(const float* w, int n, int d) {
    static float x[256], a[256], b[256];
    if (n > 256 || d > 256) return false;
    for (int j = 0; j < n; j++) x[j] = sinf(0.37f * j);
    llm::matmulRef(a, x, w, n, d);
    matmulDsp(b, x, w, n, d);
    for (int i = 0; i < d; i++)
        if (fabsf(a[i] - b[i]) > 1e-4f * (1.0f + fabsf(a[i]))) return false;
    return true;
}

void post(const Event& e) { xQueueSend(s_events, &e, portMAX_DELAY); }

void postPiece(const char* piece) {
    /* trozos largos (raros) se parten sin romper caracteres UTF-8 */
    Event e{};
    e.type = EventType::PIECE;
    size_t len = strlen(piece);
    while (len > 0) {
        size_t n = len < sizeof e.text - 1 ? len : sizeof e.text - 1;
        while (n < len && n > 0 && ((uint8_t)piece[n] & 0xC0) == 0x80) n--;
        memcpy(e.text, piece, n);
        e.text[n] = '\0';
        post(e);
        piece += n;
        len -= n;
    }
}

void generate() {
    s_sampler.temperature = s_params.temperature;
    s_sampler.topp = s_params.topp;
    s_sampler.rng = ((uint64_t)esp_random() << 32) | esp_random() | 1u;

    Event done{};
    done.type = EventType::DONE;
    const int64_t t0 = esp_timer_get_time();
    if (s_gen.start(s_prompt, s_params.maxTokens)) {
        char piece[64];
        while (!s_cancel.load() && s_gen.next(piece, sizeof piece)) {
            postPiece(piece);
            vTaskDelay(1);   /* deja respirar al IDLE del core 0 (watchdog) */
        }
        if (s_cancel.load()) s_gen.cancel();
    }
    const float secs = (esp_timer_get_time() - t0) / 1e6f;
    done.stop = (uint8_t)s_gen.stopReason();
    done.tokens = (uint16_t)s_gen.generated();
    done.promptTokens = (uint16_t)s_gen.promptTokens();
    done.tokPerSec = secs > 0 ? s_gen.forwards() / secs : 0.0f;
    if (s_gen.forwards() > 0) s_lastTps.store(done.tokPerSec);
    post(done);
    s_busy.store(false);
}

void taskMain(void*) {
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        generate();
    }
}

bool fail(const char* why) {
    s_info.ok = false;
    s_info.error = why;
    return false;
}

}  // namespace

bool begin() {
    const uint32_t t0 = millis();
    s_info.name = kModelName;
    bool shared = false;
    if (!llm::parseHeader(kModelData, kModelSize, s_info.cfg, shared)) return fail("modelo corrupto");

    const size_t wBytes = llm::weightBytes(s_info.cfg, shared);
    float* weights = static_cast<float*>(heap_caps_aligned_alloc(16, wBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!weights) return fail("sin PSRAM para los pesos");
    memcpy(weights, kModelData + sizeof(llm::Config), wBytes);

    if (!s_model.load(s_info.cfg, shared, weights, allocState)) return fail("sin memoria (estado)");
    if (!s_tok.load(kTokenizerData, kTokenizerSize, s_info.cfg.vocab_size, allocState))
        return fail("tokenizador corrupto");
    if (!s_sampler.init(s_info.cfg.vocab_size, allocState) || !s_gen.init(allocState))
        return fail("sin memoria (muestreo)");

    s_info.dsp = dspMatchesReference(weights + s_info.cfg.vocab_size * s_info.cfg.dim, s_info.cfg.dim,
                                     s_info.cfg.dim);
    s_model.setMatmul(s_info.dsp ? matmulDsp : llm::matmulRef);
    s_info.params = s_model.paramCount();
    s_info.stateBytes = s_model.stateBytes();

    s_events = xQueueCreate(48, sizeof(Event));
    if (!s_events) return fail("sin memoria (cola)");
    if (xTaskCreatePinnedToCore(taskMain, "llm", LLM_TASK_STACK, nullptr, LLM_TASK_PRIO, &s_task,
                                LLM_TASK_CORE) != pdPASS)
        return fail("no arranca la tarea");
    s_info.loadMs = millis() - t0;
    s_info.ok = true;
    return true;
}

const Info& info() { return s_info; }

bool request(const char* prompt, const Params& p) {
    if (!s_info.ok) return false;
    bool expected = false;
    if (!s_busy.compare_exchange_strong(expected, true)) return false;
    strncpy(s_prompt, prompt ? prompt : "", sizeof s_prompt - 1);
    s_prompt[sizeof s_prompt - 1] = '\0';
    s_params = p;
    s_cancel.store(false);
    xTaskNotifyGive(s_task);
    return true;
}

void cancel() { s_cancel.store(true); }

bool busy() { return s_busy.load(); }

bool poll(Event& e) { return s_events && xQueueReceive(s_events, &e, 0) == pdTRUE; }

float lastTokPerSec() { return s_lastTps.load(); }

}  // namespace llmTask
