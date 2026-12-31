#include "../config/Perfil.h"
#if CON_LLM   /* sin LLM no se compila (ver Perfil.h) */
#include "Llama.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace llm {

namespace {

constexpr int kBos = 1;
constexpr int kEos = 2;

void rmsnorm(float* o, const float* x, const float* weight, int size) {
    float ss = 0.0f;
    for (int j = 0; j < size; j++) ss += x[j] * x[j];
    ss /= size;
    ss += 1e-5f;
    ss = 1.0f / sqrtf(ss);
    for (int j = 0; j < size; j++) o[j] = weight[j] * (ss * x[j]);
}

void softmax(float* x, int size) {
    float maxVal = x[0];
    for (int i = 1; i < size; i++)
        if (x[i] > maxVal) maxVal = x[i];
    float sum = 0.0f;
    for (int i = 0; i < size; i++) {
        x[i] = expf(x[i] - maxVal);
        sum += x[i];
    }
    for (int i = 0; i < size; i++) x[i] /= sum;
}

int32_t readI32(const uint8_t* p) {
    int32_t v;
    memcpy(&v, p, sizeof v);   /* sin suponer alineacion */
    return v;
}

float readF32(const uint8_t* p) {
    float v;
    memcpy(&v, p, sizeof v);
    return v;
}

float* allocFloats(AllocFn alloc, size_t n, size_t& total) {
    total += n * sizeof(float);
    return static_cast<float*>(alloc(n * sizeof(float)));
}

}  // namespace

void matmulRef(float* xout, const float* x, const float* w, int n, int d) {
    for (int i = 0; i < d; i++) {
        float val = 0.0f;
        const float* row = w + (size_t)i * n;
        for (int j = 0; j < n; j++) val += row[j] * x[j];
        xout[i] = val;
    }
}

/* ── Checkpoint ────────────────────────────────────────────────────────── */

bool parseHeader(const uint8_t* ckpt, size_t bytes, Config& cfg, bool& sharedWeights) {
    if (!ckpt || bytes < sizeof(Config)) return false;
    int32_t v[7];
    for (int i = 0; i < 7; i++) v[i] = readI32(ckpt + 4 * i);
    cfg = Config{v[0], v[1], v[2], v[3], v[4], v[5], v[6]};
    sharedWeights = cfg.vocab_size > 0;
    cfg.vocab_size = abs(cfg.vocab_size);
    if (cfg.dim <= 0 || cfg.hidden_dim <= 0 || cfg.n_layers <= 0 || cfg.n_heads <= 0 ||
        cfg.n_kv_heads <= 0 || cfg.vocab_size <= 0 || cfg.seq_len <= 0)
        return false;
    if (cfg.dim % cfg.n_heads || cfg.n_heads % cfg.n_kv_heads || (cfg.dim / cfg.n_heads) % 2)
        return false;
    return bytes >= sizeof(Config) + weightBytes(cfg, sharedWeights);
}

size_t weightBytes(const Config& p, bool sharedWeights) {
    const size_t headSize = p.dim / p.n_heads;
    const size_t L = p.n_layers, dim = p.dim, hid = p.hidden_dim;
    const size_t kvDim = (size_t)p.n_kv_heads * headSize;
    size_t n = (size_t)p.vocab_size * dim;            /* embeddings          */
    n += L * dim * 2;                                 /* rms att + ffn       */
    n += L * dim * dim * 2;                           /* wq + wo             */
    n += L * dim * kvDim * 2;                         /* wk + wv             */
    n += L * dim * hid * 3;                           /* w1 w2 w3            */
    n += dim;                                         /* rms final           */
    n += (size_t)p.seq_len * headSize;                /* freq_cis antiguos   */
    if (!sharedWeights) n += (size_t)p.vocab_size * dim;
    return n * sizeof(float);
}

/* ── Modelo ────────────────────────────────────────────────────────────── */

bool Model::load(const Config& p, bool sharedWeights, const float* ptr, AllocFn alloc) {
    if (!ptr || !alloc) return false;
    cfg_ = p;
    shared_ = sharedWeights;
    const size_t headSize = p.dim / p.n_heads;
    const size_t L = p.n_layers;
    const size_t kvDim = (size_t)p.n_kv_heads * headSize;

    w_.tokenEmbedding = ptr; ptr += (size_t)p.vocab_size * p.dim;
    w_.rmsAtt = ptr;         ptr += L * p.dim;
    w_.wq = ptr;             ptr += L * p.dim * p.dim;
    w_.wk = ptr;             ptr += L * p.dim * kvDim;
    w_.wv = ptr;             ptr += L * p.dim * kvDim;
    w_.wo = ptr;             ptr += L * p.dim * p.dim;
    w_.rmsFfn = ptr;         ptr += L * p.dim;
    w_.w1 = ptr;             ptr += L * p.dim * p.hidden_dim;
    w_.w2 = ptr;             ptr += L * p.hidden_dim * p.dim;
    w_.w3 = ptr;             ptr += L * p.dim * p.hidden_dim;
    w_.rmsFinal = ptr;       ptr += p.dim;
    ptr += (size_t)p.seq_len * headSize;              /* freq_cis real + imag */
    w_.wcls = sharedWeights ? w_.tokenEmbedding : ptr;

    size_t total = 0;
    x_   = allocFloats(alloc, p.dim, total);
    xb_  = allocFloats(alloc, p.dim, total);
    xb2_ = allocFloats(alloc, p.dim, total);
    hb_  = allocFloats(alloc, p.hidden_dim, total);
    hb2_ = allocFloats(alloc, p.hidden_dim, total);
    q_   = allocFloats(alloc, p.dim, total);
    att_ = allocFloats(alloc, (size_t)p.n_heads * p.seq_len, total);
    logits_     = allocFloats(alloc, p.vocab_size, total);
    keyCache_   = allocFloats(alloc, L * p.seq_len * kvDim, total);
    valueCache_ = allocFloats(alloc, L * p.seq_len * kvDim, total);
    stateBytes_ = total;
    return x_ && xb_ && xb2_ && hb_ && hb2_ && q_ && att_ && logits_ && keyCache_ && valueCache_;
}

size_t Model::paramCount() const {
    return weightBytes(cfg_, shared_) / sizeof(float) -
           (size_t)cfg_.seq_len * (cfg_.dim / cfg_.n_heads);
}

float* Model::forward(int token, int pos) {
    const Config& p = cfg_;
    float* x = x_;
    const int dim = p.dim;
    const int kvDim = (p.dim * p.n_kv_heads) / p.n_heads;
    const int kvMul = p.n_heads / p.n_kv_heads;
    const int hiddenDim = p.hidden_dim;
    const int headSize = dim / p.n_heads;
    const float invSqrtHead = 1.0f / sqrtf((float)headSize);

    memcpy(x, w_.tokenEmbedding + (size_t)token * dim, dim * sizeof(float));

    for (int l = 0; l < p.n_layers; l++) {
        rmsnorm(xb_, x, w_.rmsAtt + (size_t)l * dim, dim);

        const size_t loff = (size_t)l * p.seq_len * kvDim;
        float* k = keyCache_ + loff + (size_t)pos * kvDim;
        float* v = valueCache_ + loff + (size_t)pos * kvDim;

        matmul_(q_, xb_, w_.wq + (size_t)l * dim * dim, dim, dim);
        matmul_(k, xb_, w_.wk + (size_t)l * dim * kvDim, dim, kvDim);
        matmul_(v, xb_, w_.wv + (size_t)l * dim * kvDim, dim, kvDim);

        /* RoPE: rota q y k por pares, igual que run.c */
        for (int i = 0; i < dim; i += 2) {
            const int headDim = i % headSize;
            const float freq = 1.0f / powf(10000.0f, headDim / (float)headSize);
            const float val = pos * freq;
            const float fcr = cosf(val), fci = sinf(val);
            const int rotn = i < kvDim ? 2 : 1;
            for (int r = 0; r < rotn; r++) {
                float* vec = r == 0 ? q_ : k;
                const float v0 = vec[i], v1 = vec[i + 1];
                vec[i]     = v0 * fcr - v1 * fci;
                vec[i + 1] = v0 * fci + v1 * fcr;
            }
        }

        for (int h = 0; h < p.n_heads; h++) {
            const float* q = q_ + h * headSize;
            float* att = att_ + (size_t)h * p.seq_len;
            for (int t = 0; t <= pos; t++) {
                const float* kt = keyCache_ + loff + (size_t)t * kvDim + (h / kvMul) * headSize;
                float score = 0.0f;
                for (int i = 0; i < headSize; i++) score += q[i] * kt[i];
                att[t] = score * invSqrtHead;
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

        matmul_(xb2_, xb_, w_.wo + (size_t)l * dim * dim, dim, dim);
        for (int i = 0; i < dim; i++) x[i] += xb2_[i];

        rmsnorm(xb_, x, w_.rmsFfn + (size_t)l * dim, dim);
        matmul_(hb_, xb_, w_.w1 + (size_t)l * dim * hiddenDim, dim, hiddenDim);
        matmul_(hb2_, xb_, w_.w3 + (size_t)l * dim * hiddenDim, dim, hiddenDim);
        for (int i = 0; i < hiddenDim; i++) {
            float val = hb_[i];
            val *= 1.0f / (1.0f + expf(-val));   /* SiLU */
            hb_[i] = val * hb2_[i];
        }
        matmul_(xb_, hb_, w_.w2 + (size_t)l * dim * hiddenDim, hiddenDim, dim);
        for (int i = 0; i < dim; i++) x[i] += xb_[i];
    }

    rmsnorm(x, x, w_.rmsFinal, dim);
    matmul_(logits_, x, w_.wcls, dim, p.vocab_size);
    return logits_;
}

/* ── Tokenizador ───────────────────────────────────────────────────────── */

namespace {
int compareEntries(const void* a, const void* b) {
    return strcmp(*static_cast<const char* const*>(a), *static_cast<const char* const*>(b));
}
}  // namespace

bool Tokenizer::load(const uint8_t* data, size_t bytes, int vocabSize, AllocFn alloc) {
    if (!data || bytes < 4 || vocabSize <= 0) return false;
    vocabSize_ = vocabSize;
    for (int i = 0; i < 256; i++) {
        bytePieces_[i * 2] = (char)i;
        bytePieces_[i * 2 + 1] = '\0';
    }
    maxTokenLen_ = (uint32_t)readI32(data);

    /* Primera pasada: validar y medir; segunda: copiar a un solo bloque. */
    size_t off = 4, strBytes = 0;
    for (int i = 0; i < vocabSize; i++) {
        if (off + 8 > bytes) return false;
        const int32_t len = readI32(data + off + 4);
        if (len < 0 || off + 8 + (size_t)len > bytes) return false;
        strBytes += (size_t)len + 1;
        off += 8 + (size_t)len;
    }
    vocab_   = static_cast<char**>(alloc(vocabSize * sizeof(char*)));
    scores_  = static_cast<float*>(alloc(vocabSize * sizeof(float)));
    sorted_  = static_cast<Entry*>(alloc(vocabSize * sizeof(Entry)));
    scratch_ = static_cast<char*>(alloc(maxTokenLen_ * 2 + 1 + 2));
    char* pool = static_cast<char*>(alloc(strBytes));
    if (!vocab_ || !scores_ || !sorted_ || !scratch_ || !pool) return false;

    off = 4;
    for (int i = 0; i < vocabSize; i++) {
        scores_[i] = readF32(data + off);
        const int32_t len = readI32(data + off + 4);
        memcpy(pool, data + off + 8, (size_t)len);
        pool[len] = '\0';
        vocab_[i] = pool;
        sorted_[i] = Entry{pool, i};
        pool += len + 1;
        off += 8 + (size_t)len;
    }
    qsort(sorted_, vocabSize, sizeof(Entry), compareEntries);
    return true;
}

int Tokenizer::lookup(const char* s) const {
    Entry key{s, 0};
    const Entry* r = static_cast<const Entry*>(
        bsearch(&key, sorted_, vocabSize_, sizeof(Entry), compareEntries));
    return r ? r->id : -1;
}

const char* Tokenizer::decode(int prevToken, int token) const {
    if (token < 0 || token >= vocabSize_) return "";
    const char* piece = vocab_[token];
    if (prevToken == kBos && piece[0] == ' ') piece++;
    /* tokens de byte crudo: "<0x0A>" */
    if (piece[0] == '<' && piece[1] == '0' && piece[2] == 'x' && isxdigit((unsigned char)piece[3]) &&
        isxdigit((unsigned char)piece[4]) && piece[5] == '>' && piece[6] == '\0') {
        const char hex[3] = {piece[3], piece[4], '\0'};
        const unsigned long b = strtoul(hex, nullptr, 16);
        return bytePieces_ + b * 2;
    }
    return piece;
}

int Tokenizer::encode(const char* text, bool bos, bool eos, int* tokens, int maxTokens) const {
    if (!text || !tokens) return -1;
    int n = 0;
    auto push = [&](int id) {
        if (n >= maxTokens) return false;
        tokens[n++] = id;
        return true;
    };
    if (bos && !push(kBos)) return -1;
    if (text[0] != '\0') {   /* add_dummy_prefix; sin pieza " ", su byte (+3) */
        const int space = lookup(" ");
        if (!push(space >= 0 ? space : ' ' + 3)) return -1;
    }

    char* buf = scratch_;
    size_t len = 0;
    for (const char* c = text; *c != '\0'; c++) {
        if ((*c & 0xC0) != 0x80) len = 0;
        buf[len++] = *c;
        buf[len] = '\0';
        if ((*(c + 1) & 0xC0) == 0x80 && len < 4) continue;
        const int id = lookup(buf);
        if (id != -1) {
            if (!push(id)) return -1;
        } else {
            for (size_t i = 0; i < len; i++)        /* byte_fallback: +3 = <unk> <s> </s> */
                if (!push((unsigned char)buf[i] + 3)) return -1;
        }
        len = 0;
    }

    for (;;) {
        float bestScore = -1e10f;
        int bestId = -1, bestIdx = -1;
        for (int i = 0; i < n - 1; i++) {
            const size_t la = strlen(vocab_[tokens[i]]), lb = strlen(vocab_[tokens[i + 1]]);
            if (la + lb > maxTokenLen_ * 2) continue;   /* no cabe: no puede estar en el vocabulario */
            memcpy(buf, vocab_[tokens[i]], la);
            memcpy(buf + la, vocab_[tokens[i + 1]], lb + 1);
            const int id = lookup(buf);
            if (id != -1 && scores_[id] > bestScore) {
                bestScore = scores_[id];
                bestId = id;
                bestIdx = i;
            }
        }
        if (bestIdx == -1) break;
        tokens[bestIdx] = bestId;
        for (int i = bestIdx + 1; i < n - 1; i++) tokens[i] = tokens[i + 1];
        n--;
    }
    if (eos && !push(kEos)) return -1;
    return n;
}

/* ── Muestreo ──────────────────────────────────────────────────────────── */

namespace {

uint32_t randomU32(uint64_t* state) {
    *state ^= *state >> 12;
    *state ^= *state << 25;
    *state ^= *state >> 27;
    return (uint32_t)((*state * 0x2545F4914F6CDD1Dull) >> 32);
}

float randomF32(uint64_t* state) { return (randomU32(state) >> 8) / 16777216.0f; }

int compareProb(const void* a, const void* b) {
    const float pa = *static_cast<const float*>(a), pb = *static_cast<const float*>(b);
    return pa > pb ? -1 : (pa < pb ? 1 : 0);
}

}  // namespace

bool Sampler::init(int vocabSize, AllocFn alloc) {
    vocabSize_ = vocabSize;
    probIndex_ = static_cast<ProbIndex*>(alloc(vocabSize * sizeof(ProbIndex)));
    return probIndex_ != nullptr;
}

int Sampler::sample(float* logits) {
    const int n = vocabSize_;
    if (temperature <= 0.0f) {
        int best = 0;
        for (int i = 1; i < n; i++)
            if (logits[i] > logits[best]) best = i;
        return best;
    }
    for (int i = 0; i < n; i++) logits[i] /= temperature;
    softmax(logits, n);
    const float coin = randomF32(&rng);
    if (topp <= 0.0f || topp >= 1.0f) {
        float cdf = 0.0f;
        for (int i = 0; i < n; i++) {
            cdf += logits[i];
            if (coin < cdf) return i;
        }
        return n - 1;
    }
    /* top-p (nucleo) */
    int n0 = 0;
    const float cutoff = (1.0f - topp) / (n - 1);
    for (int i = 0; i < n; i++) {
        if (logits[i] >= cutoff) probIndex_[n0++] = ProbIndex{logits[i], i};
    }
    qsort(probIndex_, n0, sizeof(ProbIndex), compareProb);
    float cumulative = 0.0f;
    int last = n0 - 1;
    for (int i = 0; i < n0; i++) {
        cumulative += probIndex_[i].prob;
        if (cumulative > topp) { last = i; break; }
    }
    const float r = coin * cumulative;
    float cdf = 0.0f;
    for (int i = 0; i <= last; i++) {
        cdf += probIndex_[i].prob;
        if (r < cdf) return probIndex_[i].index;
    }
    return probIndex_[last].index;
}

/* ── Generacion ────────────────────────────────────────────────────────── */

bool isPrintablePiece(const char* piece) {
    if (!piece || piece[0] == '\0') return false;
    if (piece[1] != '\0') return true;
    const unsigned char b = (unsigned char)piece[0];
    return b >= 0x80 || isprint(b) || b == '\n' || b == '\t' || b == ' ';
}

bool Generator::init(AllocFn alloc) {
    prompt_ = static_cast<int*>(alloc((size_t)model_.config().seq_len * sizeof(int)));
    return prompt_ != nullptr;
}

bool Generator::start(const char* prompt, int maxNewTokens) {
    pos_ = generated_ = 0;
    maxNew_ = maxNewTokens;
    stop_ = Stop::NONE;
    /* deja sitio para al menos un token generado */
    nPrompt_ = tok_.encode(prompt, true, false, prompt_, model_.config().seq_len - 1);
    if (nPrompt_ < 1) {
        nPrompt_ = 0;
        stop_ = Stop::CONTEXT_FULL;
        return false;
    }
    token_ = prompt_[0];
    return true;
}

bool Generator::next(char* piece, size_t cap) {
    if (cap) piece[0] = '\0';
    while (stop_ == Stop::NONE) {
        if (generated_ >= maxNew_) { stop_ = Stop::MAX_TOKENS; break; }
        if (pos_ >= model_.config().seq_len) { stop_ = Stop::CONTEXT_FULL; break; }
        float* logits = model_.forward(token_, pos_);
        const bool forced = pos_ < nPrompt_ - 1;
        const int nxt = forced ? prompt_[pos_ + 1] : sampler_.sample(logits);
        pos_++;
        if (forced) { token_ = nxt; continue; }
        generated_++;
        if (nxt == kBos || nxt == kEos) { stop_ = Stop::END_OF_TEXT; break; }
        const char* s = tok_.decode(token_, nxt);
        token_ = nxt;
        if (!isPrintablePiece(s)) continue;
        const size_t len = strlen(s);
        if (len + 1 > cap) continue;
        memcpy(piece, s, len + 1);
        return true;
    }
    return false;
}

}  // namespace llm

#endif  // CON_LLM
