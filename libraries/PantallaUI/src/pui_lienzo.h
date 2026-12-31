/*
 * pui_lienzo.h — Dónde se dibuja: un búfer RGB565 por filas, con recorte.
 *
 * PantallaUI no conoce el panel ni Adafruit GFX: dibuja en memoria y quien
 * la usa vuelca el búfer (p. ej. un GFXcanvas16 en PSRAM que luego se manda
 * por SPI). Así el suavizado mezcla con lo que REALMENTE hay debajo, se
 * prueba en el PC y vale para cualquier pantalla RGB565.
 *
 *     Lienzo L(canvas.getBuffer(), canvas.width(), canvas.height());
 */
#ifndef PUI_LIENZO_H
#define PUI_LIENZO_H

#include <stdint.h>

namespace pui {

struct Lienzo {
    uint16_t* px;
    int16_t   w, h;
    /* recorte [x0, x1) x [y0, y1), siempre dentro del búfer */
    int16_t   x0 = 0, y0 = 0, x1, y1;

    Lienzo(uint16_t* p, int16_t ancho, int16_t alto) : px(p), w(ancho), h(alto), x1(ancho), y1(alto) {}

    /* Limita el dibujo a un rectángulo (se intersecta con el búfer). */
    void recorta(int x, int y, int ancho, int alto) {
        x0 = (int16_t)(x < 0 ? 0 : x);
        y0 = (int16_t)(y < 0 ? 0 : y);
        x1 = (int16_t)(x + ancho > w ? w : x + ancho);
        y1 = (int16_t)(y + alto > h ? h : y + alto);
        if (x1 < x0) x1 = x0;
        if (y1 < y0) y1 = y0;
    }
    void sinRecorte() { x0 = 0; y0 = 0; x1 = w; y1 = h; }
    bool dentro(int x, int y) const { return x >= x0 && y >= y0 && x < x1 && y < y1; }
    /* Puntero al píxel, o nullptr si cae fuera del recorte. */
    uint16_t* en(int x, int y) const { return dentro(x, y) ? px + (int32_t)y * w + x : nullptr; }
};

}  // namespace pui

#endif  // PUI_LIENZO_H
