/*
 * pui_fuentes.h — DejaVu Sans suavizada, 4 bits por píxel.
 * GENERADO por tools/gen_fuentes.py: no editar a mano.
 *
 * DejaVu Sans: Bitstream Vera Fonts Copyright (c) 2003 Bitstream, Inc.;
 * DejaVu changes are in public domain. Licencia libre (incrustar y
 * modificar): https://dejavu-fonts.github.io/License.html
 */
#ifndef PUI_FUENTES_H
#define PUI_FUENTES_H

#include <stdint.h>

namespace pui {
namespace fuentes {

/* Por glifo: desplazamiento en los datos, ancho y alto del mapa de píxeles,
 * dx desde la pluma, dy desde la línea base (negativo = arriba) y avance. */
struct Glifo { uint16_t off; uint8_t w, h; int8_t dx, dy; uint8_t avance; };
struct Fuente {
    const Glifo*   glifos;
    const uint8_t* datos;
    uint8_t        base;    /* fila de la línea base desde arriba de la celda */
    uint8_t        linea;   /* alto de línea recomendado */
    uint8_t        px;      /* tamaño de la fuente */
};

static const int N_GLIFOS = 141;
static const int N_ESTILOS = 9;
/* Puntos Unicode de los glifos, ordenados. 0..94 son ASCII 32..126. */
extern const uint16_t CPS[N_GLIFOS];
extern const Fuente   FUENTES[N_ESTILOS];

/* Índice del glifo de un punto Unicode, o -1. */
int indice(uint32_t cp);

}  // namespace fuentes
}  // namespace pui

#endif  // PUI_FUENTES_H
