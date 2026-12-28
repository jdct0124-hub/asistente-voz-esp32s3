#include "Draw.h"

#include <Fonts/TomThumb.h>
#include <math.h>
#include <string.h>

#include "../chat/Utf8Text.h"
#include "../display/Theme.h"

namespace draw {

void glyphs(Frame& f, int16_t x, int16_t y, const char* g, size_t n, uint16_t color, uint8_t size) {
    f.setFont(nullptr);
    f.cp437(true);
    const int16_t adv = 6 * size;
    for (size_t i = 0; i < n; i++) {
        if (g[i] != ' ') f.drawChar((int16_t)(x + i * adv), y, (unsigned char)g[i], color, color, size);
    }
}

int16_t text(Frame& f, int16_t x, int16_t y, const char* utf8, uint16_t color, uint8_t size, int16_t maxW) {
    char g[96];
    size_t n = text::toGlyphs(utf8, g, sizeof g);
    if (maxW > 0 && (int16_t)(n * 6 * size) > maxW) n = (size_t)(maxW / (6 * size));
    glyphs(f, x, y, g, n, color, size);
    return (int16_t)(n * 6 * size);
}

int16_t textWidth(const char* utf8, uint8_t size) {
    char g[96];
    return (int16_t)(text::toGlyphs(utf8, g, sizeof g) * 6 * size);
}

void textCentered(Frame& f, int16_t cx, int16_t y, const char* utf8, uint16_t color, uint8_t size) {
    text(f, (int16_t)(cx - textWidth(utf8, size) / 2), y, utf8, color, size);
}

void tiny(Frame& f, int16_t x, int16_t baseline, const char* ascii, uint16_t color) {
    f.setFont(&TomThumb);
    f.setTextSize(1);
    f.setTextWrap(false);
    f.setTextColor(color);
    f.setCursor(x, baseline);
    f.print(ascii);
    f.setFont(nullptr);
}

int16_t tinyWidth(const char* ascii) { return (int16_t)(strlen(ascii) * 4); }

void gear(Frame& f, int16_t cx, int16_t cy, uint16_t color, uint16_t bg) {
    /* 8 dientes alrededor de un anillo */
    static const int8_t teeth[8][2] = {{0, -8}, {6, -6}, {8, 0}, {6, 6}, {0, 8}, {-6, 6}, {-8, 0}, {-6, -6}};
    for (const auto& t : teeth) f.fillRect(cx + t[0] - 1, cy + t[1] - 1, 3, 3, color);
    f.fillCircle(cx, cy, 6, color);
    f.fillCircle(cx, cy, 2, bg);
}

void sendArrow(Frame& f, int16_t cx, int16_t cy, uint16_t color, uint16_t bg) {
    f.fillTriangle(cx - 6, cy - 7, cx - 6, cy + 7, cx + 7, cy, color);
    f.fillTriangle(cx - 6, cy - 1, cx - 6, cy + 1, cx - 1, cy, bg);   /* muesca del avion de papel */
}

void backArrow(Frame& f, int16_t cx, int16_t cy, uint16_t color) {
    f.fillRect(cx - 5, cy - 1, 12, 3, color);
    for (int i = 0; i < 6; i++) {
        f.fillRect(cx - 6 + i, cy - i - 1, 2, 2, color);
        f.fillRect(cx - 6 + i, cy + i, 2, 2, color);
    }
}

void shiftArrow(Frame& f, int16_t cx, int16_t cy, uint16_t color, bool filled, bool locked) {
    const int16_t top = cy - 7;
    if (filled) {
        f.fillTriangle(cx, top, cx - 7, top + 7, cx + 7, top + 7, color);
        f.fillRect(cx - 3, top + 7, 7, 5, color);
    } else {
        f.drawTriangle(cx, top, cx - 7, top + 7, cx + 7, top + 7, color);
        f.drawRect(cx - 3, top + 7, 7, 5, color);
        f.drawFastHLine(cx - 2, top + 7, 5, theme::KEY_SPECIAL);   /* une triangulo y tallo */
    }
    if (locked) f.fillRect(cx - 4, top + 14, 9, 2, color);
}

void backspace(Frame& f, int16_t cx, int16_t cy, uint16_t color, uint16_t bg) {
    f.fillTriangle(cx - 10, cy, cx - 4, cy - 6, cx - 4, cy + 6, color);
    f.fillRect(cx - 4, cy - 6, 14, 13, color);
    for (int i = -3; i <= 3; i++) {   /* la X */
        f.drawPixel(cx + 3 + i, cy + i, bg);
        f.drawPixel(cx + 3 + i, cy - i, bg);
        f.drawPixel(cx + 4 + i, cy + i, bg);
        f.drawPixel(cx + 4 + i, cy - i, bg);
    }
}

void chevronDown(Frame& f, int16_t cx, int16_t cy, uint16_t color) {
    for (int i = 0; i < 6; i++) {
        f.fillRect(cx - 6 + i, cy - 3 + i, 2, 2, color);
        f.fillRect(cx + 5 - i, cy - 3 + i, 2, 2, color);
    }
}

void doubleTick(Frame& f, int16_t x, int16_t baseline, uint16_t color) {
    for (int k = 0; k < 2; k++) {
        const int16_t ox = x + k * 4;
        f.drawLine(ox, baseline - 2, ox + 2, baseline, color);
        f.drawLine(ox + 2, baseline, ox + 6, baseline - 5, color);
    }
}

void toggle(Frame& f, int16_t x, int16_t y, bool on) {
    f.fillRoundRect(x, y + 3, 34, 12, 6, on ? theme::ROUND_HI : theme::SWITCH_OFF);
    const int16_t kx = on ? x + 25 : x + 9;
    f.fillCircle(kx, y + 9, 8, on ? theme::SEND : theme::PAGE);
    if (!on) f.drawCircle(kx, y + 9, 8, theme::SWITCH_OFF);
}

void roundButton(Frame& f, int16_t cx, int16_t cy, char sign, bool pressed) {
    f.fillCircle(cx, cy, 11, pressed ? theme::ROUND_HI : theme::ROUND_BTN);
    f.fillRect(cx - 5, cy - 1, 11, 3, theme::VALUE);
    if (sign == '+') f.fillRect(cx - 1, cy - 5, 3, 11, theme::VALUE);
}

void tinyCentered(Frame& f, int16_t cx, int16_t baseline, const char* ascii, uint16_t color) {
    tiny(f, (int16_t)(cx - tinyWidth(ascii) / 2), baseline, ascii, color);
}

void mic(Frame& f, int16_t cx, int16_t cy, uint16_t color, uint16_t bg) {
    f.fillRoundRect(cx - 3, cy - 8, 7, 11, 3, color);
    f.drawCircle(cx, cy - 1, 6, color);
    f.fillRect(cx - 6, cy - 8, 13, 7, bg);   /* deja solo la U de abajo */
    f.fillRoundRect(cx - 3, cy - 8, 7, 11, 3, color);
    f.drawFastVLine(cx, cy + 5, 3, color);
    f.drawFastHLine(cx - 3, cy + 8, 7, color);
}

void tabIcon(Frame& f, int i, int16_t cx, int16_t cy, uint16_t color, uint16_t bg) {
    switch (i) {
        case 0:   /* globo de chat */
            f.drawRoundRect(cx - 7, cy - 5, 15, 10, 3, color);
            f.fillTriangle(cx - 4, cy + 4, cx - 4, cy + 7, cx - 1, cy + 4, color);
            break;
        case 1:   /* bombilla */
            f.drawCircle(cx, cy - 2, 4, color);
            f.drawFastHLine(cx - 2, cy + 3, 5, color);
            f.drawFastHLine(cx - 2, cy + 5, 5, color);
            break;
        case 2:   /* barras */
            f.fillRect(cx - 6, cy + 1, 3, 4, color);
            f.fillRect(cx - 1, cy - 2, 3, 7, color);
            f.fillRect(cx + 4, cy - 5, 3, 10, color);
            break;
        default:
            gear(f, cx, cy, color, bg);
    }
}

void deviceIcon(Frame& f, uint8_t type, int16_t cx, int16_t cy, uint16_t color, uint16_t bg) {
    f.fillCircle(cx, cy, 13, bg);
    switch (type) {
        case 4:   /* motor: helice */
            for (int k = 0; k < 3; k++) {
                const float a = k * 2.0944f;
                f.fillCircle(cx + (int16_t)(5 * cosf(a)), cy + (int16_t)(5 * sinf(a)), 3, color);
            }
            f.fillCircle(cx, cy, 2, bg);
            break;
        case 5:   /* cortina */
            f.drawFastHLine(cx - 7, cy - 6, 15, color);
            for (int k = -5; k <= 5; k += 3) f.drawFastVLine(cx + k, cy - 5, 11, color);
            break;
        case 2:
        case 3:   /* rgb / tira: tres puntos de color */
            f.fillCircle(cx - 5, cy + 2, 3, rgb565(255, 60, 60));
            f.fillCircle(cx, cy - 4, 3, rgb565(60, 200, 90));
            f.fillCircle(cx + 5, cy + 2, 3, rgb565(70, 120, 255));
            break;
        case 6:   /* otro: enchufe */
            f.drawRoundRect(cx - 6, cy - 6, 13, 13, 3, color);
            f.fillRect(cx - 3, cy - 2, 2, 4, color);
            f.fillRect(cx + 2, cy - 2, 2, 4, color);
            break;
        default:  /* luz */
            f.fillCircle(cx, cy - 2, 5, color);
            f.fillRect(cx - 2, cy + 3, 5, 4, color);
    }
}

void slider(Frame& f, int16_t x, int16_t y, int16_t w, int pct, bool active) {
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    const int16_t fill = (int16_t)((w - 16) * pct / 100);
    f.fillRoundRect(x, y + 7, w, 6, 3, theme::SWITCH_OFF);
    f.fillRoundRect(x, y + 7, fill + 8, 6, 3, theme::SEND);
    f.fillCircle(x + 8 + fill, y + 10, active ? 9 : 8, theme::SEND);
    f.fillCircle(x + 8 + fill, y + 10, 4, theme::PAGE);
}

void qrIcon(Frame& f, int16_t cx, int16_t cy, uint16_t color) {
    const int16_t x = cx - 7, y = cy - 7;
    static const int8_t corners[3][2] = {{0, 0}, {10, 0}, {0, 10}};
    for (const auto& c : corners) {
        f.drawRect(x + c[0], y + c[1], 5, 5, color);
        f.drawPixel(x + c[0] + 2, y + c[1] + 2, color);
    }
    static const int8_t dots[][3] = {{7, 1, 2}, {7, 6, 2}, {1, 7, 2}, {10, 7, 2}, {7, 10, 2}, {11, 11, 4}};
    for (const auto& d : dots) f.fillRect(x + d[0], y + d[1], d[2], d[2], color);
}

}  // namespace draw
