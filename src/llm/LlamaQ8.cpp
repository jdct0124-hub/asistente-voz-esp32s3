#include "../config/Perfil.h"
#if CON_LLM   /* sin LLM no se compila (ver Perfil.h) */
/* Arduino compila con -Os; este bucle es el 90 % del tiempo del modelo. */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("O3")
#endif
#include "LlamaQ8.h"

#include <math.h>
#include <string.h>

namespace llm {

namespace {

constexpr uint32_t kMagic = 0x616b3432;   /* "ak42" */
constexpr size_t   kHeader = 256;

int32_t rd32(const uint8_t* p) {
    int32_t v;
    memcpy(&v, p, 4);
    return v;
}

void rmsnorm(float* o, const float* x, const float* w, int n) {
    float ss = 0.0f;
    for (int j = 0; j < n; j++) ss += x[j] * x[j];
    ss = 1.0f / sqrtf(ss / n + 1e-5f);
    for (int j = 0; j < n; j++) o[j] = w[j] * (ss * x[j]);
}

void softmax(float* x, int n) {
    float m = x[0];
    for (int i = 1; i < n; i++)
        if (x[i] > m) m = x[i];
    float sum = 0.0f;
    for (int i = 0; i < n; i++) {
        x[i] = expf(x[i] - m);
        sum += x[i];
    }
    for (int i = 0; i < n; i++) x[i] /= sum;
}

/* n tensores de `each` elementos: int8 seguido de sus escalas */
const uint8_t* mapTensors(const uint8_t* p, QTensor* out, int n, size_t each, int gs) {
    for (int i = 0; i < n; i++) {
        out[i].q = reinterpret_cast<const int8_t*>(p);
        p += each;
        out[i].s = reinterpret_cast<const float*>(p);
        p += each / gs * sizeof(float);
    }
    return p;
}

size_t tensorBytes(size_t each, int gs) { return each + each / gs * sizeof(float); }

}  // namespace

void matmulQ8Ref(float* xout, const int8_t* xq, const float* xs, const QTensor& w, int n, int d, int gs) {
    for (int i = 0; i < d; i++) {
        float val = 0.0f;
        const size_t in = (size_t)i * n;
        const int8_t* wr = w.q + in;
        for (int j = 0; j <= n - gs; j += gs) {
            int32_t a0 = 0, a1 = 0, a2 = 0, a3 = 0;   /* 4 acumuladores: el S3 encadena multiplicaciones */
            const int8_t* xa = xq + j;
            const int8_t* wa = wr + j;
            int k = 0;
            for (; k + 4 <= gs; k += 4) {
                a0 += (int32_t)xa[k] * wa[k];
                a1 += (int32_t)xa[k + 1] * wa[k + 1];
                a2 += (int32_t)xa[k + 2] * wa[k + 2];
                a3 += (int32_t)xa[k + 3] * wa[k + 3];
            }
            for (; k < gs; k++) a0 += (int32_t)xa[k] * wa[k];
            val += (float)(a0 + a1 + a2 + a3) * w.s[(in + j) / gs] * xs[j / gs];
        }
        xout[i] = val;
    }
}

bool ModelQ8::parse(const uint8_t* f, size_t bytes, Config& c, bool& shared, int& gs, size_t& need) {
    if (!f || bytes < kHeader || (uint32_t)rd32(f) != kMagic || rd32(f + 4) != 2) return false;
    int32_t v[7];
    for (int i = 0; i < 7; i++) v[i] = rd32(f + 8 + 4 * i);
    c = Config{v[0], v[1], v[2], v[3], v[4], v[5], v[6]};
    shared = f[36] != 0;
    gs = rd32(f + 37);
    if (c.dim <= 0 || c.hidden_dim <= 0 || c.n_layers <= 0 || c.n_heads <= 0 || c.n_kv_heads <= 0 ||
        c.vocab_size <= 0 || c.seq_len <= 0 || gs <= 0)
        return false;
    if (c.dim % c.n_heads || c.n_heads % c.n_kv_heads || c.dim % gs || c.hidden_dim % gs) return false;
    const size_t L = c.n_layers, dim = c.dim, hid = c.hidden_dim;
    const size_t kv = (size_t)c.n_kv_heads * (dim / c.n_heads);
    need = kHeader + (2 * L * dim + dim) * sizeof(float);
    need += tensorBytes((size_t)c.vocab_size * dim, gs);
    need += L * (2 * tensorBytes(dim * dim, gs) + 2 * tensorBytes(dim * kv, gs) + 3 * tensorBytes(dim * hid, gs));
    if (!shared) need += tensorBytes((size_t)c.vocab_size * dim, gs);
    return bytes >= need;
}

bool ModelQ8::load(const uint8_t* file, size_t bytes, AllocFn alloc) {
    bool shared;
    size_t need;
    if (!alloc || !parse(file, bytes, cfg_, shared, gs_, need)) return false;
    const Config& c = cfg_;
    const size_t L = c.n_layers, dim = c.dim, hid = c.hidden_dim;
    const size_t kv = (size_t)c.n_kv_heads * (dim / c.n_heads);

    const float* fp = reinterpret_cast<const float*>(file + kHeader);
    rmsAtt_ = fp;            fp += L * dim;
    rmsFfn_ = fp;            fp += L * dim;
    rmsFinal_ = fp;          fp += dim;
    const uint8_t* p = reinterpret_cast<const uint8_t*>(fp);

    size_t total = 0;
    auto tensors = [&](size_t n) {
        total += n * sizeof(QTensor);
        return static_cast<QTensor*>(alloc(n * sizeof(QTensor)));
    };
    wq_ = tensors(L); wk_ = tensors(L); wv_ = tensors(L); wo_ = tensors(L);
    w1_ = tensors(L); w2_ = tensors(L); w3_ = tensors(L);
    if (!wq_ || !wk_ || !wv_ || !wo_ || !w1_ || !w2_ || !w3_) return false;
    p = mapTensors(p, &tok_, 1, (size_t)c.vocab_size * dim, gs_);
    p = mapTensors(p, wq_, L, dim * dim, gs_);
    p = mapTensors(p, wk_, L, dim * kv, gs_);
    p = mapTensors(p, wv_, L, dim * kv, gs_);
    p = mapTensors(p, wo_, L, dim * dim, gs_);
    p = mapTensors(p, w1_, L, dim * hid, gs_);
    p = mapTensors(p, w2_, L, hid * dim, gs_);
    p = mapTensors(p, w3_, L, dim * hid, gs_);
    if (shared) wcls_ = tok_;
    else mapTensors(p, &wcls_, 1, (size_t)c.vocab_size * dim, gs_);
    params_ = (2 * L + 1) * dim + (size_t)c.vocab_size * dim * (shared ? 1 : 2) +
              L * (2 * dim * dim + 2 * dim * kv + 3 * dim * hid);

    auto floats = [&](size_t n) {
        total += n * sizeof(float);
        return static_cast<float*>(alloc(n * sizeof(float)));
    };
    x_ = floats(dim); xb_ = floats(dim); xb2_ = floats(dim); hb_ = floats(hid); hb2_ = floats(hid);
    q_ = floats(dim); k_ = floats(kv); v_ = floats(kv);
    att_ = floats((size_t)c.n_heads * c.seq_len);
    logits_ = floats(c.vocab_size);
    keyCache_ = floats(L * c.seq_len * kv);
    valueCache_ = floats(L * c.seq_len * kv);
    xs_ = floats(dim / gs_); hs_ = floats(hid / gs_);
    xq_ = static_cast<int8_t*>(alloc(dim)); hq_ = static_cast<int8_t*>(alloc(hid));
    total += dim + hid;
    stateBytes_ = total;
    return x_ && xb_ && xb2_ && hb_ && hb2_ && q_ && k_ && v_ && att_ && logits_ && keyCache_ && valueCache_ &&
           xs_ && hs_ && xq_ && hq_;
}

void ModelQ8::quantize(int8_t* q, float* s, const float* x, int n) const {
    for (int g = 0; g < n / gs_; g++) {
        float wmax = 0.0f;
        for (int i = 0; i < gs_; i++) {
            const float a = fabsf(x[g * gs_ + i]);
            if (a > wmax) wmax = a;
        }
        const float scale = wmax / 127.0f;
        s[g] = scale;
        for (int i = 0; i < gs_; i++)
            q[g * gs_ + i] = scale > 0.0f ? (int8_t)roundf(x[g * gs_ + i] / scale) : 0;
    }
}

float* ModelQ8::forward(int token, int pos) {
    const Config& p = cfg_;
    float* x = x_;
    const int dim = p.dim, hid = p.hidden_dim;
    const int kvDim = (p.dim * p.n_kv_heads) / p.n_heads;
    const int kvMul = p.n_heads / p.n_kv_heads;
    const int headSize = dim / p.n_heads;
    const float sqrtHead = sqrtf((float)headSize);   /* dividir, como runq.c: mismos bits */

    /* fila del embedding, descuantizada al vuelo */
    const size_t row = (size_t)token * dim;
    for (int i = 0; i < dim; i++) x[i] = tok_.q[row + i] * tok_.s[(row + i) / gs_];

    for (int l = 0; l < p.n_layers; l++) {
        rmsnorm(xb_, x, rmsAtt_ + (size_t)l * dim, dim);
        quantize(xq_, xs_, xb_, dim);
        matmul_(q_, xq_, xs_, wq_[l], dim, dim, gs_);
        matmul_(k_, xq_, xs_, wk_[l], dim, kvDim, gs_);
        matmul_(v_, xq_, xs_, wv_[l], dim, kvDim, gs_);

        for (int i = 0; i < dim; i += 2) {
            const int headDim = i % headSize;
            const float freq = 1.0f / powf(10000.0f, headDim / (float)headSize);
            const float val = pos * freq;
            const float fcr = cosf(val), fci = sinf(val);
            const int rotn = i < kvDim ? 2 : 1;
            for (int r = 0; r < rotn; r++) {
                float* vec = r == 0 ? q_ : k_;
                const float v0 = vec[i], v1 = vec[i + 1];
                vec[i] = v0 * fcr - v1 * fci;
                vec[i + 1] = v0 * fci + v1 * fcr;
            }
        }

        const size_t loff = (size_t)l * p.seq_len * kvDim;
        memcpy(keyCache_ + loff + (size_t)pos * kvDim, k_, kvDim * sizeof(float));
        memcpy(valueCache_ + loff + (size_t)pos * kvDim, v_, kvDim * sizeof(float));

        for (int h = 0; h < p.n_heads; h++) {
            const float* q = q_ + h * headSize;
            float* att = att_ + (size_t)h * p.seq_len;
            for (int t = 0; t <= pos; t++) {
                const float* kt = keyCache_ + loff + (size_t)t * kvDim + (h / kvMul) * headSize;
                float score = 0.0f;
                for (int i = 0; i < headSize; i++) score += q[i] * kt[i];
                att[t] = score / sqrtHead;
            }
            softmax(att, pos + 1);
            float* xb = xb_ + h * headSize;
            memset(xb, 0, headSize * sizeof(float));
            for (int t = 0; t <= pos; t++) {
                const float* vt = valueCache_ + loff + (size_t)t * kvDim + (h / kvMul) * headSize;
                const float a = att[t];
                for (int i = 0; i < headSize; i++) xb[i] += a * vt[i];
            }
        }

        quantize(xq_, xs_, xb_, dim);
        matmul_(xb2_, xq_, xs_, wo_[l], dim, dim, gs_);
        for (int i = 0; i < dim; i++) x[i] += xb2_[i];

        rmsnorm(xb_, x, rmsFfn_ + (size_t)l * dim, dim);
        quantize(xq_, xs_, xb_, dim);
        matmul_(hb_, xq_, xs_, w1_[l], dim, hid, gs_);
        matmul_(hb2_, xq_, xs_, w3_[l], dim, hid, gs_);
        for (int i = 0; i < hid; i++) {
            float val = hb_[i];
            val *= 1.0f / (1.0f + expf(-val));
            hb_[i] = val * hb2_[i];
        }
        quantize(hq_, hs_, hb_, hid);
        matmul_(xb_, hq_, hs_, w2_[l], hid, dim, gs_);
        for (int i = 0; i < dim; i++) x[i] += xb_[i];
    }

    rmsnorm(x, x, rmsFinal_, dim);
    quantize(xq_, xs_, x, dim);
    matmul_(logits_, xq_, xs_, wcls_, dim, p.vocab_size, gs_);
    return logits_;
}

}  // namespace llm

#endif  // CON_LLM
