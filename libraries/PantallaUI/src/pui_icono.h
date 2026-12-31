/*
 * pui_icono.h — Iconos con alfa de 4 bits (gen/pui_iconos.h), teñidos al dibujar.
 */
#ifndef PUI_ICONO_H
#define PUI_ICONO_H

#include <stdint.h>

#include "gen/pui_iconos.h"
#include "pui_lienzo.h"

namespace pui {

/* Esquina en (x, y). lado: 24 o 16 (otro valor no pinta nada). */
void icono(Lienzo& L, Icono id, int x, int y, uint16_t color, int lado = 24, int alfa = 255);
void iconoCentrado(Lienzo& L, Icono id, int cx, int cy, uint16_t color, int lado = 24, int alfa = 255);

}  // namespace pui

#endif  // PUI_ICONO_H
