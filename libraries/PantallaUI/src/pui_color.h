/*
 * pui_color.h — Mezcla alfa en RGB565 (portado de Calculadora_S3, hal/aa).
 */
#ifndef PUI_COLOR_H
#define PUI_COLOR_H

#include <stdint.h>

#include "pui_lienzo.h"

namespace pui {

constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

/* frente sobre fondo con alfa 0..255 (se satura fuera de rango). */
uint16_t mezcla(uint16_t frente, uint16_t fondo, int alfa);

/* Un píxel de LETRA con cobertura 'nivel' 0..15. Como mezcla(), salvo que la
 * letra clara sobre fondo oscuro sube la cobertura (pui_gamma.h): mezclada a
 * lo bruto adelgaza y se ve borrosa. La oscura sobre claro no cambia. */
uint16_t tonoLetra(uint16_t frente, uint16_t fondo, int nivel);

/* Un píxel con alfa 0..255 sobre lo que ya hay en el lienzo. */
inline void punto(Lienzo& L, int x, int y, uint16_t color, int alfa) {
    if (alfa <= 0) return;
    if (uint16_t* p = L.en(x, y)) *p = alfa >= 255 ? color : mezcla(color, *p, alfa);
}

}  // namespace pui

#endif  // PUI_COLOR_H
