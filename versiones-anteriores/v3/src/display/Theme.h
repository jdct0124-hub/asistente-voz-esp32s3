/*
 * Theme.h — Paleta RGB565 inspirada en WhatsApp (modo claro).
 */
#ifndef THEME_H
#define THEME_H

#include <stdint.h>

constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

namespace theme {
/* cabecera */
constexpr uint16_t HEADER      = rgb565(0x00, 0x80, 0x69);
constexpr uint16_t HEADER_TEXT = rgb565(0xFF, 0xFF, 0xFF);
constexpr uint16_t HEADER_SUB  = rgb565(0xC8, 0xEE, 0xE4);
constexpr uint16_t AVATAR      = rgb565(0xDF, 0xE5, 0xE7);
constexpr uint16_t AVATAR_FG   = rgb565(0x54, 0x65, 0x6F);
/* chat */
constexpr uint16_t CHAT_BG     = rgb565(0xEF, 0xEA, 0xE2);
constexpr uint16_t CHAT_DOODLE = rgb565(0xE6, 0xE0, 0xD6);
constexpr uint16_t BUBBLE_OUT  = rgb565(0xD9, 0xFD, 0xD3);
constexpr uint16_t BUBBLE_IN   = rgb565(0xFF, 0xFF, 0xFF);
constexpr uint16_t SHADOW      = rgb565(0xD5, 0xD0, 0xC8);
constexpr uint16_t TEXT        = rgb565(0x11, 0x1B, 0x21);
constexpr uint16_t META        = rgb565(0x66, 0x77, 0x81);
constexpr uint16_t TICK_BLUE   = rgb565(0x53, 0xBD, 0xEB);
constexpr uint16_t CHIP        = rgb565(0xFF, 0xF3, 0xC4);
constexpr uint16_t CHIP_TEXT   = rgb565(0x54, 0x65, 0x6F);
constexpr uint16_t SERIAL_TAG  = rgb565(0x02, 0x7E, 0xB5);
/* barra de escribir */
constexpr uint16_t INPUT_BAR   = rgb565(0xF0, 0xF2, 0xF5);
constexpr uint16_t INPUT_FIELD = rgb565(0xFF, 0xFF, 0xFF);
constexpr uint16_t PLACEHOLDER = rgb565(0x86, 0x96, 0xA0);
constexpr uint16_t SEND        = rgb565(0x00, 0xA8, 0x84);
constexpr uint16_t CURSOR      = rgb565(0x00, 0xA8, 0x84);
/* teclado */
constexpr uint16_t KB_BG       = rgb565(0xD1, 0xD5, 0xDB);
constexpr uint16_t KEY         = rgb565(0xFF, 0xFF, 0xFF);
constexpr uint16_t KEY_SPECIAL = rgb565(0xAC, 0xB3, 0xBC);
constexpr uint16_t KEY_PRESSED = rgb565(0xA8, 0xC8, 0xF0);
constexpr uint16_t KEY_SHADOW  = rgb565(0x89, 0x8A, 0x8D);
constexpr uint16_t KEY_TEXT    = rgb565(0x11, 0x1B, 0x21);
/* ajustes */
constexpr uint16_t PAGE        = rgb565(0xFF, 0xFF, 0xFF);
constexpr uint16_t DIVIDER     = rgb565(0xE9, 0xED, 0xEF);
constexpr uint16_t SECTION     = rgb565(0x00, 0x80, 0x69);
constexpr uint16_t VALUE       = rgb565(0x3B, 0x4A, 0x54);
constexpr uint16_t SWITCH_OFF  = rgb565(0xC5, 0xCD, 0xD2);
constexpr uint16_t DANGER      = rgb565(0xEA, 0x00, 0x38);
constexpr uint16_t ROUND_BTN   = rgb565(0xE9, 0xED, 0xEF);
constexpr uint16_t ROUND_HI    = rgb565(0xB6, 0xE8, 0xDA);
/* v3.3: tarjetas y cuadricula de Equipos */
constexpr uint16_t SURFACE     = rgb565(0xF0, 0xF2, 0xF5);   /* fondo bajo las tarjetas */
constexpr uint16_t CARD_SHADOW = rgb565(0x9A, 0xA6, 0xB0);   /* se pinta con alfa */
constexpr uint16_t TILE_ON     = rgb565(0xE1, 0xF6, 0xEF);   /* tarjeta de un equipo encendido */
constexpr uint16_t ICON_OFF    = rgb565(0x8A, 0x99, 0xA3);
constexpr uint16_t WARN        = rgb565(0xE0, 0x8A, 0x00);
/* QR: negro sobre blanco puro, el maximo contraste para la camara */
constexpr uint16_t QR_DARK     = rgb565(0x00, 0x00, 0x00);
constexpr uint16_t QR_LIGHT    = rgb565(0xFF, 0xFF, 0xFF);
}  // namespace theme

#endif  // THEME_H
