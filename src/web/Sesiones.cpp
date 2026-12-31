#include "Sesiones.h"

#include <string.h>

namespace sesiones {

namespace {

bool tokenValido(const char* t) {
    if (strlen(t) != kTokenHex) return false;
    for (size_t i = 0; i < kTokenHex; i++) {
        const char c = t[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
    return true;
}

}  // namespace

void Control::nuevoPin() {
    for (size_t i = 0; i < kPinLen; i++) pin_[i] = (char)('0' + rnd_() % 10);
    pin_[kPinLen] = '\0';
    fallos_ = 0;
}

void Control::nuevoToken(char* out) {
    static const char kHex[] = "0123456789abcdef";
    for (size_t i = 0; i < kTokenHex; i += 8) {
        uint32_t r = rnd_();
        for (size_t k = 0; k < 8; k++, r >>= 4) out[i + k] = kHex[r & 0xF];
    }
    out[kTokenHex] = '\0';
}

uint32_t Control::esperaRestanteMs(uint32_t ahoraMs) const {
    if (!esperando_) return 0;
    const int32_t falta = (int32_t)(esperaHasta_ - ahoraMs);   /* seguro al desbordar millis() */
    return falta > 0 ? (uint32_t)falta : 0;
}

Intento Control::probarPin(const char* pin, uint32_t ahoraMs, char* token) {
    if (esperaRestanteMs(ahoraMs) > 0) return Intento::ESPERA;
    esperando_ = false;
    if (pin && strlen(pin) == kPinLen && igualesSinAtajo(pin, pin_)) {
        fallos_ = 0;
        char* hueco = g_.tokens[g_.siguiente];
        nuevoToken(hueco);
        g_.siguiente = (uint8_t)((g_.siguiente + 1) % kMax);
        memcpy(token, hueco, kTokenHex + 1);
        cambio_ = true;
        return Intento::OK;
    }
    fallos_++;
    if (fallos_ >= kFallosCambiaPin) {
        nuevoPin();   /* el que probaba ya no sirve: hay que volver a mirar la pantalla */
        fallos_ = kFallosAntesDeEsperar;
    }
    if (fallos_ >= kFallosAntesDeEsperar) {
        const int extra = fallos_ - kFallosAntesDeEsperar;
        uint32_t espera = kEsperaBaseMs << (extra > 5 ? 5 : extra);
        if (espera > kEsperaMaxMs) espera = kEsperaMaxMs;
        esperaHasta_ = ahoraMs + espera;
        esperando_ = true;
    }
    return Intento::MAL;
}

bool Control::valida(const char* cookieHeader) const {
    char t[kTokenHex + 1];
    if (!extraerCookie(cookieHeader, kCookie, t, sizeof t) || !tokenValido(t)) return false;
    bool ok = false;
    for (int i = 0; i < kMax; i++) ok |= g_.tokens[i][0] && igualesSinAtajo(t, g_.tokens[i]);
    return ok;
}

void Control::cerrarTodas() {
    g_ = Guardado{};
    cambio_ = true;
}

int Control::activas() const {
    int n = 0;
    for (int i = 0; i < kMax; i++) n += g_.tokens[i][0] != '\0';
    return n;
}

void Control::cargar(const Guardado& g) {
    g_ = Guardado{};
    if (g.magic != Guardado{}.magic) return;
    for (int i = 0; i < kMax; i++) {
        char t[kTokenHex + 1];
        memcpy(t, g.tokens[i], sizeof t);
        t[kTokenHex] = '\0';
        if (tokenValido(t)) memcpy(g_.tokens[i], t, sizeof t);
    }
    g_.siguiente = g.siguiente < kMax ? g.siguiente : 0;
}

bool extraerCookie(const char* header, const char* nombre, char* out, size_t cap) {
    if (!header || !nombre || cap == 0) return false;
    const size_t ln = strlen(nombre);
    const char* p = header;
    while (*p) {
        while (*p == ' ' || *p == ';') p++;
        const char* fin = p;
        while (*fin && *fin != ';') fin++;
        if ((size_t)(fin - p) > ln && !strncmp(p, nombre, ln) && p[ln] == '=') {
            const char* v = p + ln + 1;
            const size_t n = (size_t)(fin - v);
            if (n + 1 > cap) return false;
            memcpy(out, v, n);
            out[n] = '\0';
            return true;
        }
        p = fin;
    }
    return false;
}

bool igualesSinAtajo(const char* a, const char* b) {
    const size_t la = strlen(a), lb = strlen(b);
    unsigned char dif = (unsigned char)(la != lb);
    const size_t n = la < lb ? la : lb;
    for (size_t i = 0; i < n; i++) dif |= (unsigned char)(a[i] ^ b[i]);
    return dif == 0;
}

}  // namespace sesiones
