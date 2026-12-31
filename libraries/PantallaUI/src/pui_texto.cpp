#include "pui_texto.h"

#include "gen/pui_fuentes.h"
#include "pui_color.h"

namespace pui {

namespace {

const fuentes::Fuente& fuente(Estilo e) {
    const int i = (int)e;
    return fuentes::FUENTES[i < fuentes::N_ESTILOS ? i : 0];
}

const fuentes::Glifo& glifo(uint32_t cp, const fuentes::Fuente& F) {
    int i = fuentes::indice(cp);
    if (i < 0) i = '?' - 32;
    return F.glifos[i];
}

const char kElipsis[] = "\xE2\x80\xA6";   /* … */

}  // namespace

uint32_t siguiente(const char*& s) {
    const uint8_t c = (uint8_t)*s;
    if (c == 0) return 0;
    s++;
    if (c < 0x80) return c;
    int n;
    uint32_t cp;
    if ((c & 0xE0) == 0xC0)      { n = 1; cp = c & 0x1F; }
    else if ((c & 0xF0) == 0xE0) { n = 2; cp = c & 0x0F; }
    else if ((c & 0xF8) == 0xF0) { n = 3; cp = c & 0x07; }
    else return 0xFFFD;
    const char* ini = s;
    for (int k = 0; k < n; k++) {
        if (((uint8_t)*s & 0xC0) != 0x80) { s = ini; return 0xFFFD; }
        cp = (cp << 6) | ((uint8_t)*s++ & 0x3F);
    }
    return cp;
}

int caracter(Lienzo& L, int x, int y, uint32_t cp, uint16_t color, Estilo e) {
    const fuentes::Fuente& F = fuente(e);
    const fuentes::Glifo& G = glifo(cp, F);
    const int gx = x + G.dx, gy = y + F.base + G.dy;
    /* glifo entero fuera del recorte: nada que hacer */
    if (gx >= L.x1 || gy >= L.y1 || gx + G.w <= L.x0 || gy + G.h <= L.y0) return G.avance;
    const uint8_t* d = F.datos + G.off;
    for (int r = 0, k = 0; r < G.h; r++) {
        for (int q = 0; q < G.w; q++, k++) {
            const uint8_t v = d[k >> 1];
            const int a = (k & 1) ? (v & 15) : (v >> 4);
            if (!a) continue;
            if (uint16_t* p = L.en(gx + q, gy + r)) *p = tonoLetra(color, *p, a);
        }
    }
    return G.avance;
}

int anchoCp(uint32_t cp, Estilo e) { return glifo(cp, fuente(e)).avance; }

int ancho(const char* s, Estilo e) {
    if (!s) return 0;
    const fuentes::Fuente& F = fuente(e);
    int w = 0;
    while (*s) w += glifo(siguiente(s), F).avance;
    return w;
}

int cabe(const char* s, int anchoMax, Estilo e) {
    if (!s) return 0;
    const fuentes::Fuente& F = fuente(e);
    const char* p = s;
    int w = 0;
    while (*p) {
        const char* antes = p;
        const int a = glifo(siguiente(p), F).avance;
        if (w + a > anchoMax) return (int)(antes - s);
        w += a;
    }
    return (int)(p - s);
}

int texto(Lienzo& L, int x, int y, const char* s, uint16_t color, Estilo e, int maxW) {
    if (!s) return x;
    int n = -1;   /* bytes a pintar; -1 = todos */
    bool elipsis = false;
    if (maxW > 0 && ancho(s, e) > maxW) {
        n = cabe(s, maxW - ancho(kElipsis, e), e);
        elipsis = true;
    }
    const char* p = s;
    while (*p && (n < 0 || p - s < n)) x += caracter(L, x, y, siguiente(p), color, e);
    if (elipsis) x += caracter(L, x, y, 0x2026, color, e);
    return x;
}

int textoCentrado(Lienzo& L, int cx, int y, const char* s, uint16_t color, Estilo e, int maxW) {
    int w = ancho(s, e);
    if (maxW > 0 && w > maxW) w = maxW;
    return texto(L, cx - w / 2, y, s, color, e, maxW);
}

int textoDerecha(Lienzo& L, int xDer, int y, const char* s, uint16_t color, Estilo e) {
    return texto(L, xDer - ancho(s, e), y, s, color, e);
}

int alto(Estilo e) { return fuente(e).linea; }
int base(Estilo e) { return fuente(e).base; }

}  // namespace pui
