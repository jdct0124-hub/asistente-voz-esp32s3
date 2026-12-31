#include "Borrador.h"

#include <stdio.h>
#include <string.h>

namespace equipos {

namespace {

char minuscula(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

/* compara sin espacios al borde y sin mayusculas ASCII */
bool igual(const char* a, const char* b) {
    char x[kNombre * 2], y[kNombre * 2];
    snprintf(x, sizeof x, "%s", a);
    snprintf(y, sizeof y, "%s", b);
    recortar(x);
    recortar(y);
    size_t i = 0;
    for (; x[i] && y[i]; i++)
        if (minuscula(x[i]) != minuscula(y[i])) return false;
    return x[i] == y[i];
}

int siguienteLibre(const Borrador& b, int desde) {
    for (int k = 0; k < b.nPins; k++) {
        const int r = (desde + k) % b.nPins;
        if (b.pins[r] < 0) return r;
    }
    return -1;
}

}  // namespace

void empezar(Borrador& b, uint8_t tipo, uint8_t nPins) {
    b = Borrador{};
    b.tipo = tipo;
    b.nPins = nPins < 1 ? 1 : (nPins > kMaxPins ? kMaxPins : nPins);
}

int rolDe(const Borrador& b, int pin) {
    for (int i = 0; i < b.nPins; i++)
        if (b.pins[i] == pin) return i;
    return -1;
}

void tocarPin(Borrador& b, int pin) {
    if (pin < 0) return;
    const int ya = rolDe(b, pin);
    if (ya >= 0) {
        b.pins[ya] = -1;
        b.rol = (int8_t)ya;
        return;
    }
    const unsigned r = (unsigned)b.rol < b.nPins ? (unsigned)b.rol : 0u;
    if (r >= (unsigned)kMaxPins) return;
    b.pins[r] = (int8_t)pin;
    b.rol = (int8_t)r;
    const int sig = siguienteLibre(b, r + 1);
    if (sig >= 0) b.rol = (int8_t)sig;
}

void elegirRol(Borrador& b, int rol) {
    if (rol >= 0 && rol < b.nPins) b.rol = (int8_t)rol;
}

int contarPins(const Borrador& b) {
    int n = 0;
    for (int i = 0; i < b.nPins; i++) n += b.pins[i] >= 0;
    return n;
}

bool completo(const Borrador& b) { return contarPins(b) == b.nPins; }

void recortar(char* s) {
    size_t ini = 0, len = strlen(s);
    while (s[ini] == ' ') ini++;
    while (len > ini && s[len - 1] == ' ') len--;
    memmove(s, s + ini, len - ini);
    s[len - ini] = '\0';
}

bool nombreLibre(const char* nombre, const char* const* existentes, int n) {
    char t[kNombre * 2];
    snprintf(t, sizeof t, "%s", nombre);
    recortar(t);
    if (!t[0]) return false;
    for (int i = 0; i < n; i++)
        if (igual(t, existentes[i])) return false;
    return true;
}

void sugerirNombre(const char* base, const char* const* existentes, int n, char* out, size_t cap) {
    snprintf(out, cap, "%s", base);
    for (int k = 2; !nombreLibre(out, existentes, n) && k < 100; k++) snprintf(out, cap, "%s %d", base, k);
}

}  // namespace equipos
