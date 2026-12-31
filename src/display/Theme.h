/*
 * Theme.h — Paleta RGB565 con temas (v3.4): modo claro (el de WhatsApp de
 * siempre), oscuro o automatico, y el color principal a elegir.
 *
 * Los nombres no cambian: theme::SEND, theme::PAGE... ahora son variables
 * que theme::aplicar() rellena. Quien las usa no se entera; tras cambiar de
 * tema basta con repintar la pantalla entera.
 *
 * Puro (sin Arduino): se prueba en el PC.
 */
#ifndef THEME_H
#define THEME_H

#include <stdint.h>

constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

namespace theme {

/* ── Elegir el tema ── */
enum class Modo : uint8_t { CLARO, OSCURO, AUTO };   /* AUTO: oscuro de 19:00 a 07:00 */
constexpr int kAcentos = 6;                          /* verde, azul, morado, naranja, rosa, turquesa */
constexpr int kReposos = 6;                          /* nunca, 30 s, 1, 2, 5, 10 min */

struct Apariencia {
    Modo    modo = Modo::CLARO;
    uint8_t acento = 0;
    uint8_t reposo = 3;                              /* indice: 2 min sin tocar -> reloj */
};
bool        sanitize(Apariencia& a);                 /* true si algo cambio */
bool        esOscuro(Modo m, uint16_t minutoDelDia);
void        aplicar(bool oscuro, uint8_t acento);    /* rellena todos los colores */
bool        oscuro();                                /* lo que hay aplicado */
uint8_t     acento();
const char* nombreAcento(uint8_t i);
uint16_t    muestraAcento(uint8_t i);                /* el color principal, para dibujarlo */
const char* nombreModo(Modo m);
uint16_t    segundosReposo(uint8_t i);               /* 0 = nunca */
const char* nombreReposo(uint8_t i);

/* cabecera */
extern uint16_t HEADER, HEADER_TEXT, HEADER_SUB, AVATAR, AVATAR_FG;
/* chat */
extern uint16_t CHAT_BG, CHAT_DOODLE, BUBBLE_OUT, BUBBLE_IN, SHADOW, TEXT, META, TICK_BLUE, CHIP, CHIP_TEXT,
    SERIAL_TAG;
/* barra de escribir */
extern uint16_t INPUT_BAR, INPUT_FIELD, PLACEHOLDER, SEND, CURSOR;
/* teclado */
extern uint16_t KB_BG, KEY, KEY_SPECIAL, KEY_PRESSED, KEY_SHADOW, KEY_TEXT;
/* ajustes */
extern uint16_t PAGE, DIVIDER, SECTION, VALUE, SWITCH_OFF, DANGER, ROUND_BTN, ROUND_HI;
/* tarjetas y cuadricula de Equipos (v3.3) */
extern uint16_t SURFACE, CARD_SHADOW, TILE_ON, ICON_OFF, WARN;
/* pomo de interruptores y deslizadores (v3.4: no es PAGE en el modo oscuro) */
extern uint16_t KNOB;
/* QR: negro sobre blanco puro en los dos modos, el maximo contraste para la camara */
extern uint16_t QR_DARK, QR_LIGHT;

}  // namespace theme

#endif  // THEME_H
