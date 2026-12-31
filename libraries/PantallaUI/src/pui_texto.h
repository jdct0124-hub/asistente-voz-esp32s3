/*
 * pui_texto.h — Texto UTF-8 suavizado y proporcional (DejaVu Sans, 4 bits).
 *
 * 'y' es el borde de arriba de la celda, como en Adafruit GFX: con PEQ y
 * GRANDE la línea base cae donde la de la fuente clásica 6x8 en tamaño 1 y
 * 2, así se puede sustituir sin mover la maquetación vertical. Lo que no
 * tiene glifo sale como '?'.
 */
#ifndef PUI_TEXTO_H
#define PUI_TEXTO_H

#include <stdint.h>

#include "pui_lienzo.h"

namespace pui {

enum class Estilo : uint8_t {
    PEQ,       /* 10 px: cuerpo, como la 6x8 de tamaño 1 */
    PEQ_N,     /* 10 px negrita: etiquetas, secciones */
    MEDIO,     /* 13 px: nombres, filas de lista */
    MEDIO_N,   /* 13 px negrita */
    GRANDE,    /* 18 px: como la 6x8 de tamaño 2 */
    TITULO,    /* 17 px negrita: cabeceras */
    ENORME,    /* 24 px negrita: la tecla ampliada, cifras grandes */
    MINI,      /* 8 px: horas, etiquetas diminutas */
    RELOJ,     /* 72 px, solo cifras y ':' (el resto sale vacio): la hora en reposo */
};

/* Siguiente punto Unicode de una cadena UTF-8 (avanza s). Una secuencia
 * rota consume un byte y da U+FFFD. En '\0' devuelve 0 y no avanza. */
uint32_t siguiente(const char*& s);

/* Dibuja; devuelve la x final. maxW > 0: si no cabe, corta y acaba en "…"
 * sin pasar de x + maxW. */
int texto(Lienzo& L, int x, int y, const char* utf8, uint16_t color, Estilo e = Estilo::PEQ, int maxW = 0);
int textoCentrado(Lienzo& L, int cx, int y, const char* utf8, uint16_t color, Estilo e = Estilo::PEQ, int maxW = 0);
int textoDerecha(Lienzo& L, int xDer, int y, const char* utf8, uint16_t color, Estilo e = Estilo::PEQ);
/* Un solo carácter; devuelve su avance. */
int caracter(Lienzo& L, int x, int y, uint32_t cp, uint16_t color, Estilo e = Estilo::PEQ);

int ancho(const char* utf8, Estilo e = Estilo::PEQ);
int anchoCp(uint32_t cp, Estilo e = Estilo::PEQ);
/* Bytes de 'utf8' que caben en anchoMax px (sin partir un carácter). */
int cabe(const char* utf8, int anchoMax, Estilo e = Estilo::PEQ);
/* Alto de línea recomendado y fila de la línea base (desde arriba de la celda). */
int alto(Estilo e);
int base(Estilo e);

}  // namespace pui

#endif  // PUI_TEXTO_H
