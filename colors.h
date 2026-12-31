// ============================================================================
//  colors.h - Diccionario de colores hablados -> RGB
// ----------------------------------------------------------------------------
//  Para anadir un color basta con una fila. Las claves van normalizadas
//  (minusculas, sin tildes). Se admiten claves de dos palabras ("verde claro");
//  se evaluan primero las mas largas para que "azul claro" no caiga en "azul".
// ============================================================================
#pragma once
#include <Arduino.h>
#include "text_utils.h"

struct ColorDef { const char *nombre; uint8_t r, g, b; };

static const ColorDef COLORES[] = {
  // dos palabras primero (se evaluan antes que las de una)
  { "azul claro",     100, 180, 255 },
  { "azul cielo",     135, 206, 235 },
  { "azul marino",      0,   0, 128 },
  { "azul electrico",   0, 120, 255 },
  { "verde claro",    144, 238, 144 },
  { "verde oscuro",     0, 100,   0 },
  { "verde lima",     180, 255,   0 },
  { "verde menta",    120, 255, 190 },
  { "rojo oscuro",    139,   0,   0 },
  { "rosa claro",     255, 182, 193 },
  { "rosa fuerte",    255,  20, 147 },
  { "blanco calido",  255, 190, 120 },
  { "blanco frio",    200, 220, 255 },
  { "blanco neutro",  255, 235, 200 },
  // una palabra
  { "rojo",           255,   0,   0 },
  { "carmesi",        220,  20,  60 },
  { "coral",          255, 100,  70 },
  { "salmon",         250, 128, 114 },
  { "naranja",        255,  90,   0 },
  { "anaranjado",     255,  90,   0 },
  { "ambar",          255, 150,   0 },
  { "dorado",         255, 170,   0 },
  { "amarillo",       255, 200,   0 },
  { "durazno",        255, 180, 120 },
  { "melocoton",      255, 180, 120 },
  { "lima",           180, 255,   0 },
  { "verde",            0, 255,   0 },
  { "esmeralda",        0, 200, 120 },
  { "menta",          120, 255, 190 },
  { "oliva",          128, 160,   0 },
  { "turquesa",         0, 210, 190 },
  { "cian",             0, 255, 255 },
  { "cyan",             0, 255, 255 },
  { "celeste",        100, 180, 255 },
  { "azul",             0,   0, 255 },
  { "indigo",          75,   0, 180 },
  { "violeta",        140,   0, 255 },
  { "morado",         128,   0, 255 },
  { "purpura",        128,   0, 128 },
  { "lila",           200, 160, 255 },
  { "lavanda",        180, 170, 255 },
  { "magenta",        255,   0, 255 },
  { "fucsia",         255,   0, 150 },
  { "rosa",           255, 105, 180 },
  { "rosado",         255, 105, 180 },
  { "marfil",         255, 250, 220 },
  { "blanco",         255, 255, 255 },
  // femeninos: "la lampara roja", "la luz blanca"
  { "roja",           255,   0,   0 },
  { "anaranjada",     255,  90,   0 },
  { "dorada",         255, 170,   0 },
  { "amarilla",       255, 200,   0 },
  { "morada",         128,   0, 255 },
  { "rosada",         255, 105, 180 },
  { "blanca",         255, 255, 255 },
};
static const size_t COLORES_N = sizeof(COLORES) / sizeof(COLORES[0]);

// Busca un color en el texto normalizado. Devuelve el indice o -1.
inline int buscarColor(const String &textoNorm) {
  for (size_t i = 0; i < COLORES_N; i++) {
    const char *n = COLORES[i].nombre;
    if (strchr(n, ' ')) {                       // clave de varias palabras
      if ((" " + textoNorm + " ").indexOf(String(" ") + n + " ") >= 0) return i;
    } else if (tienePalabra(textoNorm, n)) return i;
  }
  return -1;
}
