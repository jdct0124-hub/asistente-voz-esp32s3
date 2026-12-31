#include "../config/Perfil.h"
#if CON_LLM   /* sin LLM no se compila (ver Perfil.h) */
#include "ChatSession.h"

#include <math.h>
#include <string.h>

namespace llm {

namespace {
constexpr int kBos = 1, kEos = 2;
}

bool ChatSession::init(AllocFn alloc) {
    D_ = tok_.pieceId("<d>");
    E_ = tok_.pieceId("<e>");
    U_ = tok_.pieceId("<u>");
    B_ = tok_.pieceId("<b>");
    C_ = tok_.pieceId("<c>");
    NL_ = tok_.pieceId("<0x0A>");
    const int n = model_.config().seq_len;
    ctx_ = static_cast<int*>(alloc((size_t)n * sizeof(int)));
    scratch_ = static_cast<int*>(alloc((size_t)n * sizeof(int)));
    return D_ >= 0 && E_ >= 0 && U_ >= 0 && B_ >= 0 && C_ >= 0 && NL_ >= 0 && ctx_ && scratch_;
}

void ChatSession::setDevices(const char* list) {
    if (strncmp(list, devices_, sizeof devices_) == 0) return;
    strncpy(devices_, list, sizeof devices_ - 1);
    devices_[sizeof devices_ - 1] = '\0';
    reset();
}

void ChatSession::reset() {
    nCtx_ = pos_ = 0;
}

bool ChatSession::append(int id) {
    if (nCtx_ >= model_.config().seq_len) return false;
    ctx_[nCtx_++] = id;
    return true;
}

bool ChatSession::appendText(const char* text) {
    const int room = model_.config().seq_len - nCtx_;
    const int n = tok_.encode(text, false, false, scratch_, room);
    if (n < 0) return false;
    memcpy(ctx_ + nCtx_, scratch_, (size_t)n * sizeof(int));
    nCtx_ += n;
    return true;
}

bool ChatSession::buildHeader() {
    nCtx_ = pos_ = 0;
    return append(kBos) && append(D_) && appendText(devices_) && append(NL_);
}

bool ChatSession::appendTurn(const char* encendidos, const char* user) {
    return append(E_) && appendText(encendidos) && append(NL_) && append(U_) && appendText(user) &&
           append(NL_) && append(B_);
}

bool ChatSession::startTurn(const char* encendidos, const char* user, int maxNew) {
    generated_ = forwards_ = 0;
    probSum_ = 0.0f;
    command_ = dropped_ = false;
    maxNew_ = maxNew;
    stop_ = Stop::NONE;
    const int seq = model_.config().seq_len;

    if (nCtx_ == 0 && !buildHeader()) { stop_ = Stop::ERROR; return false; }
    const int before = nCtx_, beforePos = pos_;
    if (appendTurn(encendidos, user) && nCtx_ + maxNew_ + 1 <= seq) return true;

    /* no cabe con la historia: se olvida y se empieza con este turno */
    nCtx_ = before;
    pos_ = beforePos;
    dropped_ = true;
    if (buildHeader() && appendTurn(encendidos, user) && nCtx_ + 2 <= seq) {
        if (nCtx_ + maxNew_ + 1 > seq) maxNew_ = seq - nCtx_ - 1;
        return true;
    }
    reset();
    stop_ = Stop::CONTEXT_FULL;
    return false;
}

int ChatSession::pick(float* logits, bool greedy) {
    const int n = model_.config().vocab_size;
    int best = 0;
    for (int i = 1; i < n; i++)
        if (logits[i] > logits[best]) best = i;
    const int id = greedy ? best : sampler_.sample(logits);   /* sample() modifica los logits */
    if (greedy) {
        /* probabilidad del elegido = 1 / sum(exp(l - lmax)) */
        float sum = 0.0f;
        for (int i = 0; i < n; i++) sum += expf(logits[i] - logits[best]);
        probSum_ += 1.0f / sum;
    } else {
        probSum_ += logits[id];   /* tras sample(), logits son probabilidades (con temperatura) */
    }
    return id;
}

bool ChatSession::next(char* piece, size_t cap) {
    if (cap) piece[0] = '\0';
    const int seq = model_.config().seq_len;
    while (stop_ == Stop::NONE) {
        if (pos_ >= seq) { stop_ = Stop::CONTEXT_FULL; break; }
        float* logits = model_.forward(ctx_[pos_], pos_);
        pos_++;
        forwards_++;
        if (yield_) yield_();
        if (pos_ < nCtx_) continue;   /* aun procesando lo que ya estaba en el contexto */
        if (generated_ >= maxNew_) { stop_ = Stop::MAX_TOKENS; break; }

        const bool greedy = generated_ == 0 || command_ || sampler_.temperature <= 0.0f;
        const int id = pick(logits, greedy);
        generated_++;
        if (id == NL_ || id == kEos || id == kBos || id == U_ || id == B_ || id == D_ || id == E_) {
            stop_ = Stop::END;
            break;
        }
        if (!append(id)) { stop_ = Stop::CONTEXT_FULL; break; }
        if (id == C_) {
            if (generated_ == 1) command_ = true;
            continue;
        }
        const char* s = tok_.decode(ctx_[nCtx_ - 2], id);
        if (!isPrintablePiece(s)) continue;
        const size_t len = strlen(s);
        if (len + 1 > cap) continue;
        memcpy(piece, s, len + 1);
        return true;
    }
    /* el turno siempre termina en salto de linea, como en el entrenamiento */
    if (nCtx_ > 0 && ctx_[nCtx_ - 1] != NL_ && !append(NL_)) reset();
    if (stop_ == Stop::CONTEXT_FULL) reset();
    return false;
}

}  // namespace llm

#endif  // CON_LLM
