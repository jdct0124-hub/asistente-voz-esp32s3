/*
 * Draw.h — Texto e iconos sobre el Frame.
 *
 * Texto normal: fuente clasica 6x8 de Adafruit GFX en modo CP437 (tiene las
 * tildes y la n con virgulilla, ver Utf8Text). Texto diminuto (horas, tok/s):
 * TomThumb, 4 px por caracter, solo ASCII.
 */
#ifndef UI_DRAW_H
#define UI_DRAW_H

#include <stddef.h>
#include <stdint.h>

#include "../display/Frame.h"

namespace draw {

/* Glifos ya convertidos (uno por byte). (x, y) = esquina superior izquierda. */
void glyphs(Frame& f, int16_t x, int16_t y, const char* g, size_t n, uint16_t color, uint8_t size = 1);
/* UTF-8; recorta a maxW px si maxW > 0. Devuelve el ancho dibujado. */
int16_t text(Frame& f, int16_t x, int16_t y, const char* utf8, uint16_t color, uint8_t size = 1,
             int16_t maxW = 0);
int16_t textWidth(const char* utf8, uint8_t size = 1);
void    textCentered(Frame& f, int16_t cx, int16_t y, const char* utf8, uint16_t color, uint8_t size = 1);

/* TomThumb: `baseline` es la linea de base (no la esquina). */
void    tiny(Frame& f, int16_t x, int16_t baseline, const char* ascii, uint16_t color);
int16_t tinyWidth(const char* ascii);

/* Iconos, centrados en (cx, cy) */
void gear(Frame& f, int16_t cx, int16_t cy, uint16_t color, uint16_t bg);
void sendArrow(Frame& f, int16_t cx, int16_t cy, uint16_t color, uint16_t bg);
void backArrow(Frame& f, int16_t cx, int16_t cy, uint16_t color);
void shiftArrow(Frame& f, int16_t cx, int16_t cy, uint16_t color, bool filled, bool locked);
void backspace(Frame& f, int16_t cx, int16_t cy, uint16_t color, uint16_t bg);
void chevronDown(Frame& f, int16_t cx, int16_t cy, uint16_t color);
void doubleTick(Frame& f, int16_t x, int16_t baseline, uint16_t color);
void toggle(Frame& f, int16_t x, int16_t y, bool on);   /* 34 x 18 */
void roundButton(Frame& f, int16_t cx, int16_t cy, char sign, bool pressed);   /* '-' o '+' */
void tinyCentered(Frame& f, int16_t cx, int16_t baseline, const char* ascii, uint16_t color);
/* 0 chat, 1 equipos (bombilla), 2 estado (barras), 3 ajustes (engranaje) */
void tabIcon(Frame& f, int i, int16_t cx, int16_t cy, uint16_t color, uint16_t bg);
void mic(Frame& f, int16_t cx, int16_t cy, uint16_t color, uint16_t bg);
/* icono de "codigo QR" de 15 x 15 (tres esquinas y unos puntos) */
void qrIcon(Frame& f, int16_t cx, int16_t cy, uint16_t color);
/* icono por tipo de dispositivo (DevType de devices.h) en un circulo de radio 13 */
void deviceIcon(Frame& f, uint8_t type, int16_t cx, int16_t cy, uint16_t color, uint16_t bg);
void slider(Frame& f, int16_t x, int16_t y, int16_t w, int pct, bool active);   /* alto 20 */

}  // namespace draw

#endif  // UI_DRAW_H
