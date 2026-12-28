/*
 * LlamaQ8.h — Transformer con pesos int8 (formato "v2" de llama2.c, runq.c).
 *
 * Pesos cuantizados simetricamente a int8 por grupos de GS valores (64), con
 * una escala float por grupo; las normas RMS siguen en float. Las
 * activaciones tambien se cuantizan a int8 antes de cada matmul, asi el
 * producto escalar es entero (int32) y solo se escala una vez por grupo.
 * Ocupa ~4 veces menos que en float: un modelo de 3,3 M parametros son 3,5 MB.
 *
 * Diferencia con runq.c: la tabla de embeddings NO se descuantiza entera a
 * float (2 MB); se descuantiza solo la fila del token, al vuelo.
 */
#ifndef LLM_LLAMA_Q8_H
#define LLM_LLAMA_Q8_H

#include "Llama.h"

namespace llm {

struct QTensor {
    const int8_t* q;
    const float*  s;
};

/* xout(d) = W(d,n) @ x(n), todo cuantizado por grupos de gs. */
using MatmulQ8Fn = void (*)(float* xout, const int8_t* xq, const float* xs, const QTensor& w, int n, int d,
                            int gs);
void matmulQ8Ref(float* xout, const int8_t* xq, const float* xs, const QTensor& w, int n, int d, int gs);

class ModelQ8 : public Transformer {
public:
    /* `file` = el .bin completo (cabecera de 256 B incluida), alineado a 4. */
    bool load(const uint8_t* file, size_t bytes, AllocFn alloc);
    void setMatmul(MatmulQ8Fn fn) { matmul_ = fn; }
    const Config& config() const override { return cfg_; }
    float*  forward(int token, int pos) override;
    size_t  stateBytes() const { return stateBytes_; }
    size_t  paramCount() const { return params_; }
    int     groupSize() const { return gs_; }
    /* Bytes del fichero que ocupan los pesos (para copiarlos a PSRAM). */
    static bool parse(const uint8_t* file, size_t bytes, Config& cfg, bool& shared, int& gs, size_t& need);

private:
    void quantize(int8_t* q, float* s, const float* x, int n) const;
    Config cfg_{};
    int    gs_ = 64;
    size_t stateBytes_ = 0, params_ = 0;
    MatmulQ8Fn matmul_ = matmulQ8Ref;
    const float *rmsAtt_ = nullptr, *rmsFfn_ = nullptr, *rmsFinal_ = nullptr;
    QTensor tok_{}, *wq_ = nullptr, *wk_ = nullptr, *wv_ = nullptr, *wo_ = nullptr, *w1_ = nullptr,
            *w2_ = nullptr, *w3_ = nullptr, wcls_{};
    float *x_ = nullptr, *xb_ = nullptr, *xb2_ = nullptr, *hb_ = nullptr, *hb2_ = nullptr, *q_ = nullptr,
          *k_ = nullptr, *v_ = nullptr, *att_ = nullptr, *logits_ = nullptr, *keyCache_ = nullptr,
          *valueCache_ = nullptr, *xs_ = nullptr, *hs_ = nullptr;
    int8_t *xq_ = nullptr, *hq_ = nullptr;
};

}  // namespace llm

#endif  // LLM_LLAMA_Q8_H
