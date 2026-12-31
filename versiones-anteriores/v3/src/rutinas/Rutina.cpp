#include "Rutina.h"

#include <stdio.h>
#include <string.h>

namespace rutinas {

namespace {

/* Letra base de un caracter UTF-8 de dos bytes (C3 xx): tildes y enie fuera. */
char baseLatin1(uint8_t b1) {
    const uint8_t c = (uint8_t)(b1 + 0x40);   /* U+00C0..U+00FF */
    switch (c | 0x20) {                       /* minuscula */
        case 0xE0: case 0xE1: case 0xE2: case 0xE3: case 0xE4: return 'a';
        case 0xE8: case 0xE9: case 0xEA: case 0xEB: return 'e';
        case 0xEC: case 0xED: case 0xEE: case 0xEF: return 'i';
        case 0xF2: case 0xF3: case 0xF4: case 0xF5: case 0xF6: return 'o';
        case 0xF9: case 0xFA: case 0xFB: case 0xFC: return 'u';
        case 0xF1: return 'n';
        case 0xE7: return 'c';
        default: return ' ';
    }
}

const char* const kPrefijos[] = {
    "activa la rutina ", "ejecuta la rutina ", "inicia la rutina ", "pon la rutina ", "activa el modo ",
    "pon el modo ",      "activa rutina ",     "activa ",           "activar ",       "ejecuta ",
    "inicia ",           "rutina ",            "modo ",
};

}  // namespace

uint8_t bitDia(int tmWday) { return (uint8_t)(1u << ((tmWday + 6) % 7)); }

bool tocaAhora(const Rutina& r, int tmWday, uint16_t minuto) {
    if (!r.activa || !r.conHora || r.n == 0) return false;
    if (!(r.dias & bitDia(tmWday))) return false;
    return minuto == r.hora * 60 + r.minuto;
}

void normaliza(const char* s, char* out, size_t cap) {
    if (!cap) return;
    size_t n = 0;
    bool espacio = true;   /* evita espacios al principio y repetidos */
    while (*s && n + 1 < cap) {
        const uint8_t c = (uint8_t)*s;
        char ch;
        if (c == 0xC3 && s[1]) {
            ch = baseLatin1((uint8_t)s[1]);
            s += 2;
        } else if (c >= 0x80) {   /* otro caracter multibyte: un separador */
            s++;
            while (((uint8_t)*s & 0xC0) == 0x80) s++;
            ch = ' ';
        } else {
            ch = (c >= 'A' && c <= 'Z') ? (char)(c + 32) : (char)c;
            if (!((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9'))) ch = ' ';
            s++;
        }
        if (ch == ' ') {
            if (!espacio) out[n++] = ' ';
            espacio = true;
        } else {
            out[n++] = ch;
            espacio = false;
        }
    }
    while (n > 0 && out[n - 1] == ' ') n--;
    out[n] = '\0';
}

bool coincide(const Rutina& r, const char* frase) {
    char nombre[kNombre * 2], f[160];
    normaliza(r.nombre, nombre, sizeof nombre);
    normaliza(frase, f, sizeof f);
    const size_t ln = strlen(nombre);
    if (ln < 3) return false;
    if (strcmp(f, nombre) == 0) return true;
    for (const char* p : kPrefijos) {
        const size_t lp = strlen(p);
        if (strncmp(f, p, lp) == 0 && strcmp(f + lp, nombre) == 0) return true;
    }
    return false;
}

void textoHorario(const Rutina& r, char* out, size_t cap) {
    if (!r.conHora) {
        snprintf(out, cap, "Solo a mano o por voz");
        return;
    }
    if ((r.dias & kTodosLosDias) == kTodosLosDias) {
        snprintf(out, cap, "Todos los d\xC3\xAD" "as \xC2\xB7 %02u:%02u", r.hora, r.minuto);
        return;
    }
    static const char kLetra[7] = {'L', 'M', 'X', 'J', 'V', 'S', 'D'};
    int n = snprintf(out, cap, "%02u:%02u \xC2\xB7", r.hora, r.minuto);
    for (int i = 0; i < 7 && n > 0 && (size_t)n + 2 < cap; i++)
        if (r.dias & (1u << i)) n += snprintf(out + n, cap - n, " %c", kLetra[i]);
    if (r.dias == 0 && n > 0 && (size_t)n < cap) snprintf(out + n, cap - n, " ning\xC3\xBAn d\xC3\xAD" "a");
}

bool agregarAccion(Rutina& r, const char* orden) {
    while (*orden == ' ') orden++;
    if (!*orden || r.n >= kMaxAcciones) return false;
    char* dst = r.acciones[r.n];
    size_t n = strlen(orden);
    if (n > (size_t)kAccion - 1) {
        n = kAccion - 1;
        while (n > 0 && ((uint8_t)orden[n] & 0xC0) == 0x80) n--;   /* no partir un caracter */
    }
    memcpy(dst, orden, n);
    dst[n] = '\0';
    r.n++;
    return true;
}

bool quitarAccion(Rutina& r, int i) {
    if (i < 0 || i >= r.n) return false;
    for (int k = i; k + 1 < r.n; k++) memcpy(r.acciones[k], r.acciones[k + 1], kAccion);
    r.n--;
    memset(r.acciones[r.n], 0, kAccion);
    return true;
}

bool sanitize(Rutina& r) {
    bool cambio = false;
    if (r.hora > 23) { r.hora = 7; cambio = true; }
    if (r.minuto > 59) { r.minuto = 0; cambio = true; }
    if (r.dias > kTodosLosDias) { r.dias &= kTodosLosDias; cambio = true; }
    if (r.n > kMaxAcciones) { r.n = kMaxAcciones; cambio = true; }
    if (r.nombre[kNombre - 1]) { r.nombre[kNombre - 1] = '\0'; cambio = true; }
    for (auto& a : r.acciones)
        if (a[kAccion - 1]) { a[kAccion - 1] = '\0'; cambio = true; }
    return cambio;
}

}  // namespace rutinas
