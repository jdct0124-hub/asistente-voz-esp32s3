/*
 * Draw.h — Texto, iconos y controles sobre el Frame.
 *
 * v3.3: todo pasa por PantallaUI (libreria en Arduino/libraries, el render
 * de la Calculadora_S3): texto DejaVu Sans proporcional y suavizado, iconos
 * vectoriales de 24/16 px y formas con el borde liso. El suavizado mezcla
 * con lo que ya hay en el Frame (PSRAM), asi que se dibuja de atras adelante.
 *
 * Tamanos del texto: 1 = 10 px (donde iba la 6x8), 2 = 17 px negrita
 * (titulos), 3 = 24 px negrita; o un pui::Estilo directamente.
 */
#ifndef UI_DRAW_H
#define UI_DRAW_H

#include <PantallaUI.h>
#include <stddef.h>
#include <stdint.h>

#include "../display/Frame.h"
#include "KeyboardLayout.h"

constexpr int16_t HEADER_H = 34;   /* alto de la cabecera de todas las pantallas */

namespace draw {

pui::Lienzo lienzo(Frame& f);
pui::Estilo estiloDe(uint8_t size);

/* Glifos de text::toGlyphs (uno por byte, CP437). Devuelve el ancho. */
int16_t glyphs(Frame& f, int16_t x, int16_t y, const char* g, size_t n, uint16_t color, uint8_t size = 1);
int16_t glyphsWidth(const char* g, size_t n, uint8_t size = 1);
/* Avance de un glifo en tamano 1: para text::wrapPx. */
int     glyphAdvance(uint8_t g);

/* UTF-8; con maxW > 0 corta con "…". Devuelve el ancho dibujado. */
int16_t text(Frame& f, int16_t x, int16_t y, const char* utf8, uint16_t color, uint8_t size = 1,
             int16_t maxW = 0);
int16_t text(Frame& f, int16_t x, int16_t y, const char* utf8, uint16_t color, pui::Estilo e, int16_t maxW = 0);
int16_t textWidth(const char* utf8, uint8_t size = 1);
void    textCentered(Frame& f, int16_t cx, int16_t y, const char* utf8, uint16_t color, uint8_t size = 1);
void    textCentered(Frame& f, int16_t cx, int16_t y, const char* utf8, uint16_t color, pui::Estilo e,
                     int16_t maxW = 0);

/* Letra de 8 px: `baseline` es la linea de base (no la esquina). */
void    tiny(Frame& f, int16_t x, int16_t baseline, const char* utf8, uint16_t color);
int16_t tinyWidth(const char* utf8);
void    tinyCentered(Frame& f, int16_t cx, int16_t baseline, const char* utf8, uint16_t color);

/* Iconos (centrados en cx, cy). `bg` se conserva por compatibilidad. */
void icon(Frame& f, pui::Icono id, int16_t cx, int16_t cy, uint16_t color, int lado = 24);
void gear(Frame& f, int16_t cx, int16_t cy, uint16_t color, uint16_t bg);
void sendArrow(Frame& f, int16_t cx, int16_t cy, uint16_t color, uint16_t bg);
void backArrow(Frame& f, int16_t cx, int16_t cy, uint16_t color);
void shiftArrow(Frame& f, int16_t cx, int16_t cy, uint16_t color, bool filled, bool locked);
void backspace(Frame& f, int16_t cx, int16_t cy, uint16_t color, uint16_t bg);
void chevronDown(Frame& f, int16_t cx, int16_t cy, uint16_t color);
void doubleTick(Frame& f, int16_t x, int16_t baseline, uint16_t color);
void mic(Frame& f, int16_t cx, int16_t cy, uint16_t color, uint16_t bg);
void qrIcon(Frame& f, int16_t cx, int16_t cy, uint16_t color);
/* 0 chat, 1 equipos, 2 estado, 3 ajustes */
void tabIcon(Frame& f, int i, int16_t cx, int16_t cy, uint16_t color, uint16_t bg);
/* icono por tipo de dispositivo (DevType de devices.h) */
pui::Icono deviceIconId(uint8_t type);
/* el icono en un circulo de radio 13 (lista, cabecera del detalle) */
void deviceIcon(Frame& f, uint8_t type, int16_t cx, int16_t cy, uint16_t color, uint16_t bg);

/* Controles */
void toggle(Frame& f, int16_t x, int16_t y, bool on);   /* 34 x 18 */
void roundButton(Frame& f, int16_t cx, int16_t cy, char sign, bool pressed);   /* '-' o '+' */
void slider(Frame& f, int16_t x, int16_t y, int16_t w, int pct, bool active);   /* alto 20 */
/* boton con texto (y opcionalmente icono a la izquierda); alto h */
void pill(Frame& f, int16_t x, int16_t y, int16_t w, int16_t h, const char* label, uint16_t bg, uint16_t fg,
          int iconId = -1);
/* tarjeta: rectangulo redondeado con sombra suave debajo */
void card(Frame& f, int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, uint16_t color, bool shadow = true);
void roundRect(Frame& f, int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, uint16_t color);
void circle(Frame& f, int16_t cx, int16_t cy, int16_t r, uint16_t color);
/* barras de senal WiFi (0..4 llenas), 16 x 12 con la esquina en (x, y) */
void signalBars(Frame& f, int16_t x, int16_t y, int pct, uint16_t on, uint16_t off);

/* El teclado de kb::Layout (chat y contrasena WiFi). pressed = tecla bajo el dedo. */
void keyboard(Frame& f, kb::Layout& k, int pressed, bool sendEnabled = true);

/* v5 (Q5): la cabecera de las pantallas de segundo nivel, una sola vez.
 * Antes cada pantalla tenia su renderHeader con variaciones minimas. */
struct Cabecera {
    const char* titulo;
    const char* sub = nullptr;       /* segunda linea, pequena */
    bool        atras = true;        /* flecha a la izquierda */
    const char* derecha = nullptr;   /* texto pequeno a la derecha ("paso 1 de 3") */
    bool        conIcono = false;    /* icono de accion a la derecha (+, refrescar) */
    pui::Icono  icono{};
    int         ladoIcono = 16;
};
void header(Frame& f, const Cabecera& c);

/* Aviso flotante abajo, unos segundos (Q5: antes copiado en dos pantallas). */
class Toast {
public:
    void mostrar(const char* msg, uint32_t now, uint32_t ms);
    bool vencio(uint32_t now);         /* true una vez, al desaparecer: hay que redibujar */
    bool visible() const { return hasta_ != 0; }
    void ocultar() { hasta_ = 0; }
    void render(Frame& f, int16_t yAbajo) const;

private:
    char     msg_[140] = "";
    uint32_t hasta_ = 0;
};

}  // namespace draw

#endif  // UI_DRAW_H
