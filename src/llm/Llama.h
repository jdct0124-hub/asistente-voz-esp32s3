/*
 * Llama.h — Inferencia de un transformer Llama-2 en C++ puro.
 *
 * Portado de llama2.c (Andrej Karpathy, licencia MIT, run.c): mismo formato
 * de checkpoint (.bin "legacy" v0), mismo tokenizador BPE (tok512.bin) y el
 * mismo muestreo (temperatura + top-p). Diferencias para el ESP32-S3:
 *
 *   - Sin mmap ni ficheros: los pesos llegan como un puntero (en la placa,
 *     una copia en PSRAM alineada a 16 B; en el PC, un fichero leido).
 *   - La memoria se pide a un AllocFn, que en la placa decide si un buffer
 *     va a RAM interna (pequenos y calientes) o a PSRAM (cache KV).
 *   - El producto matriz-vector es inyectable (MatmulFn): en la placa usa
 *     ESP-DSP (instrucciones SIMD del S3), en el PC la version C de run.c.
 *   - Generator divide la generacion en pasos de un token, para poder
 *     mandar cada trozo a la pantalla y cancelar a mitad.
 *
 * No depende de Arduino: test/host lo compila y lo compara con run.c.
 */
#ifndef LLM_LLAMA_H
#define LLM_LLAMA_H

#include <stddef.h>
#include <stdint.h>

namespace llm {

struct Config {
    int32_t dim;          /* dimension del transformer            */
    int32_t hidden_dim;   /* capa FFN                             */
    int32_t n_layers;
    int32_t n_heads;      /* cabezas de query                     */
    int32_t n_kv_heads;   /* cabezas de key/value (multi-query)   */
    int32_t vocab_size;   /* negativo en el fichero = no compartido */
    int32_t seq_len;      /* contexto maximo                      */
};

using AllocFn  = void* (*)(size_t bytes);   /* debe devolver memoria a cero y alineada a 16 */
using MatmulFn = void (*)(float* xout, const float* x, const float* w, int n, int d);

/* W (d,n) @ x (n,) -> xout (d,). La de run.c, para el PC y como referencia. */
void matmulRef(float* xout, const float* x, const float* w, int n, int d);

/* Lee la cabecera de 28 bytes. sharedWeights = el clasificador reutiliza
 * la tabla de embeddings. Valida tamanos contra `bytes`. */
bool parseHeader(const uint8_t* ckpt, size_t bytes, Config& cfg, bool& sharedWeights);
/* Bytes de pesos (sin cabecera) que exige la configuracion. */
size_t weightBytes(const Config& cfg, bool sharedWeights);

/* Lo que necesita la generacion: el modelo float (Model) o el int8 (ModelQ8). */
class Transformer {
public:
    virtual ~Transformer() = default;
    virtual const Config& config() const = 0;
    /* Logits del siguiente token (vocab_size floats, modificables). */
    virtual float* forward(int token, int pos) = 0;
};

class Model : public Transformer {
public:
    /* `weights` apunta justo detras de la cabecera y debe vivir lo que el
     * modelo. Reserva el estado de ejecucion con `alloc`. */
    bool load(const Config& cfg, bool sharedWeights, const float* weights, AllocFn alloc);
    void setMatmul(MatmulFn fn) { matmul_ = fn; }
    const Config& config() const override { return cfg_; }
    size_t stateBytes() const { return stateBytes_; }
    size_t paramCount() const;
    float* forward(int token, int pos) override;

private:
    struct Weights {
        const float *tokenEmbedding, *rmsAtt, *rmsFfn, *wq, *wk, *wv, *wo, *w1, *w2, *w3,
                    *rmsFinal, *wcls;
    };
    Config   cfg_{};
    Weights  w_{};
    MatmulFn matmul_ = matmulRef;
    size_t   stateBytes_ = 0;
    bool     shared_ = true;
    float *x_ = nullptr, *xb_ = nullptr, *xb2_ = nullptr, *hb_ = nullptr, *hb2_ = nullptr,
          *q_ = nullptr, *att_ = nullptr, *logits_ = nullptr, *keyCache_ = nullptr,
          *valueCache_ = nullptr;
};

class Tokenizer {
public:
    bool load(const uint8_t* data, size_t bytes, int vocabSize, AllocFn alloc);
    /* Devuelve el numero de tokens escritos (<= maxTokens) o -1 si no caben. */
    int  encode(const char* text, bool bos, bool eos, int* tokens, int maxTokens) const;
    /* Trozo de texto del token (UTF-8, puede ser un solo byte de un caracter). */
    const char* decode(int prevToken, int token) const;
    int  vocabSize() const { return vocabSize_; }
    /* Id de una pieza exacta ("<u>", "<0x0A>"...), o -1. */
    int  pieceId(const char* piece) const { return lookup(piece); }

private:
    struct Entry { const char* str; int id; };
    int lookup(const char* s) const;
    char**   vocab_ = nullptr;
    float*   scores_ = nullptr;
    Entry*   sorted_ = nullptr;
    char*    scratch_ = nullptr;
    int      vocabSize_ = 0;
    uint32_t maxTokenLen_ = 0;
    char     bytePieces_[512] = {};
};

class Sampler {
public:
    bool  init(int vocabSize, AllocFn alloc);
    float temperature = 0.8f;
    float topp = 0.9f;
    uint64_t rng = 1;
    int   sample(float* logits);

private:
    struct ProbIndex { float prob; int index; };
    ProbIndex* probIndex_ = nullptr;
    int        vocabSize_ = 0;
};

/* Una respuesta: alimenta el prompt token a token y despues muestrea. */
class Generator {
public:
    enum class Stop : uint8_t { NONE, END_OF_TEXT, MAX_TOKENS, CONTEXT_FULL, CANCELLED };

    Generator(Transformer& m, Tokenizer& t, Sampler& s) : model_(m), tok_(t), sampler_(s) {}
    bool  init(AllocFn alloc);
    /* false si el prompt no cabe en el contexto. Un prompt vacio vale:
     * el modelo empieza una historia desde cero. */
    bool  start(const char* prompt, int maxNewTokens);
    /* Avanza hasta producir un trozo de texto. Devuelve false al terminar;
     * `piece` queda vacio en ese caso. */
    bool  next(char* piece, size_t cap);
    void  cancel() { stop_ = Stop::CANCELLED; }
    Stop  stopReason() const { return stop_; }
    int   generated() const { return generated_; }
    int   forwards() const { return pos_; }
    int   promptTokens() const { return nPrompt_; }

private:
    Transformer& model_;
    Tokenizer&   tok_;
    Sampler&   sampler_;
    int*  prompt_ = nullptr;
    int   nPrompt_ = 0, pos_ = 0, token_ = 0, generated_ = 0, maxNew_ = 0;
    Stop  stop_ = Stop::NONE;
};

/* Descarta bytes de control (salvo salto de linea y tab), como safe_printf. */
bool isPrintablePiece(const char* piece);

}  // namespace llm

#endif  // LLM_LLAMA_H
