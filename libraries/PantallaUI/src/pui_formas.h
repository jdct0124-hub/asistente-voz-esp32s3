/*
 * pui_formas.h — Formas con el borde suavizado.
 *
 * Cobertura por distancia con 1 px de transición (r + 0,5 − d), como las
 * líneas de la Calculadora_S3. El centro de un píxel es su coordenada
 * entera, igual que en Adafruit GFX: circulo(L, cx, cy, r) ocupa lo mismo
 * que fillCircle(cx, cy, r), pero con el borde liso.
 */
#ifndef PUI_FORMAS_H
#define PUI_FORMAS_H

#include <stdint.h>

#include "pui_lienzo.h"

namespace pui {

void circulo(Lienzo& L, float cx, float cy, float r, uint16_t color, int alfa = 255);
void anillo(Lienzo& L, float cx, float cy, float r, float grosor, uint16_t color, int alfa = 255);
/* Rectángulo relleno con las esquinas redondeadas (r = 0: esquinas rectas). */
void rectRedondeado(Lienzo& L, int x, int y, int w, int h, int r, uint16_t color, int alfa = 255);
/* Solo el contorno, de 'grosor' px hacia dentro. */
void marcoRedondeado(Lienzo& L, int x, int y, int w, int h, int r, float grosor, uint16_t color, int alfa = 255);
/* Segmento de 'grosor' px con extremos redondeados. */
void linea(Lienzo& L, float x0, float y0, float x1, float y1, uint16_t color, float grosor = 1.0f, int alfa = 255);

}  // namespace pui

#endif  // PUI_FORMAS_H
