/* pui_gamma.h — GENERADO por tools/gen_gamma.py (de la Calculadora_S3). No editar a mano.
 *
 * Cobertura corregida (0..255) de la letra suavizada CLARA sobre fondo
 * OSCURO, para que pese lo mismo que la oscura sobre clara (el tema Claro).
 * Fila: r = Y(fondo)/Y(letra) en pasos de 1/8 (0 = fondo negro).
 * Columna: nivel de cobertura del glifo, 0..15. gamma = 1.6.
 * Ver el porqué y la fórmula en el generador. */
#ifndef PUI_GAMMA_H
#define PUI_GAMMA_H

#include <stdint.h>

namespace pui_gamma {

static const int R_PASOS = 8;

static const uint8_t COBERTURA[R_PASOS + 1][16] = {
    {   0,  62,  95, 120, 142, 161, 177, 192, 205, 216, 227, 235, 243, 249, 253, 255 },
    {   0,  44,  75, 101, 123, 143, 160, 176, 190, 203, 215, 225, 235, 243, 249, 255 },
    {   0,  34,  63,  88, 109, 129, 147, 164, 179, 193, 206, 218, 228, 238, 247, 255 },
    {   0,  29,  54,  77,  99, 118, 136, 153, 169, 184, 198, 211, 223, 235, 245, 255 },
    {   0,  25,  48,  69,  90, 109, 127, 144, 161, 176, 191, 205, 219, 231, 243, 255 },
    {   0,  22,  43,  63,  83, 101, 119, 137, 153, 169, 185, 200, 214, 228, 242, 255 },
    {   0,  20,  39,  58,  77,  95, 113, 130, 147, 163, 179, 195, 211, 226, 241, 255 },
    {   0,  18,  36,  54,  72,  90, 107, 124, 141, 158, 174, 191, 207, 223, 239, 255 },
    {   0,  17,  34,  51,  68,  85, 102, 119, 136, 153, 170, 187, 204, 221, 238, 255 }
};

} /* namespace pui_gamma */

#endif /* PUI_GAMMA_H */
