#include "pui_color.h"

#include "gen/pui_gamma.h"

namespace pui {

uint16_t mezcla(uint16_t f, uint16_t b, int a) {
    if (a <= 0) return b;
    if (a >= 255) return f;
    const int r = ((f >> 11) * a + (b >> 11) * (255 - a) + 127) / 255;
    const int g = (((f >> 5) & 63) * a + ((b >> 5) & 63) * (255 - a) + 127) / 255;
    const int bl = ((f & 31) * a + (b & 31) * (255 - a) + 127) / 255;
    return (uint16_t)((r << 11) | (g << 5) | bl);
}

/* Luma 0..255 de un RGB565, con los pesos de Rec. 709 (los del generador). */
static inline int luma(uint16_t c) {
    const int r = (c >> 11) * 255 / 31, g = ((c >> 5) & 63) * 255 / 63, b = (c & 31) * 255 / 31;
    return (54 * r + 183 * g + 19 * b) >> 8;
}

uint16_t tonoLetra(uint16_t f, uint16_t b, int n) {
    if (n <= 0) return b;
    if (n >= 15) return f;
    const int yf = luma(f), yb = luma(b);
    if (yf <= yb) return mezcla(f, b, n * 17);
    const int fila = (2 * pui_gamma::R_PASOS * yb + yf) / (2 * yf);   /* round(8·yb/yf) */
    return mezcla(f, b, pui_gamma::COBERTURA[fila][n]);
}

}  // namespace pui
