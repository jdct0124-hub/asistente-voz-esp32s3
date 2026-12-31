/*
 * Utf8Text.h — Texto UTF-8 -> glifos de la fuente clasica de Adafruit GFX.
 *
 * El chat guarda UTF-8 (lo que llega por serie y lo que entiende el
 * tokenizador). La fuente 6x8 de Adafruit GFX es CP437, que si tiene
 * a e i o u con tilde, n con virgulilla, u con dieresis, y los signos de
 * apertura de pregunta y exclamacion: se traduce al dibujar. Lo que no
 * existe en CP437 se pinta como su letra sin tilde o como '?'.
 *
 * Puro (sin Arduino): se prueba en el PC.
 */
#ifndef CHAT_UTF8_TEXT_H
#define CHAT_UTF8_TEXT_H

#include <stddef.h>
#include <stdint.h>

namespace text {

/* Lee un codepoint. Devuelve los bytes consumidos (>= 1 salvo en '\0').
 * Una secuencia invalida consume 1 byte y da U+FFFD. */
int decodeUtf8(const char* s, uint32_t& cp);

/* Glifo CP437 para un codepoint ('?' si no hay equivalente). */
uint8_t toGlyph(uint32_t cp);

/* Convierte a un glifo por caracter. Devuelve cuantos se escribieron. */
size_t toGlyphs(const char* utf8, char* out, size_t cap);

/* Quita el ultimo caracter completo. Devuelve la nueva longitud en bytes. */
size_t popCodepoint(char* utf8, size_t len);

/* Mayuscula de un caracter UTF-8 (ASCII y Latin-1: n con virgulilla, vocales
 * con tilde). Escribe en `out` y devuelve su longitud. */
size_t upperCase(const char* utf8, char* out, size_t cap);

struct Line {
    uint16_t start;   /* indice en la cadena de glifos */
    uint16_t len;
};

/* Ajuste de linea por palabras a `maxCols` columnas. '\n' fuerza salto; los
 * espacios del corte se descartan; una palabra mas larga que la linea se
 * parte. Devuelve el total de lineas (solo guarda las primeras maxLines). */
int wrap(const char* glyphs, size_t n, int maxCols, Line* out, int maxLines);

/* Lo mismo con letra proporcional: `width(glifo)` da su avance en pixeles y
 * la linea no pasa de maxW px (salvo un unico caracter que ya no cabe). */
using GlyphWidth = int (*)(uint8_t glyph);
int wrapPx(const char* glyphs, size_t n, int maxW, GlyphWidth width, Line* out, int maxLines);

}  // namespace text

#endif  // CHAT_UTF8_TEXT_H
