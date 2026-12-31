#include "pui_icono.h"

#include "pui_color.h"

namespace pui {

void icono(Lienzo& L, Icono id, int x, int y, uint16_t color, int lado, int alfa) {
    if ((int)id >= (int)Icono::N) return;
    const uint8_t* d;
    if (lado == 24) d = iconos::DATOS24[(int)id];
    else if (lado == 16) d = iconos::DATOS16[(int)id];
    else return;
    for (int k = 0; k < lado * lado; k++) {
        const uint8_t v = d[k >> 1];
        const int a = (k & 1) ? (v & 15) : (v >> 4);
        if (a) punto(L, x + k % lado, y + k / lado, color, a * 17 * alfa / 255);
    }
}

void iconoCentrado(Lienzo& L, Icono id, int cx, int cy, uint16_t color, int lado, int alfa) {
    icono(L, id, cx - lado / 2, cy - lado / 2, color, lado, alfa);
}

}  // namespace pui
