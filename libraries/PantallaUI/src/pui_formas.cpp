#include "pui_formas.h"

#include <math.h>

#include "pui_color.h"

namespace pui {

namespace {

inline int alfaDe(float cobertura, int alfa) {
    if (cobertura <= 0.0f) return 0;
    if (cobertura >= 1.0f) return alfa;
    return (int)(cobertura * alfa + 0.5f);
}

inline int maxi(int a, int b) { return a > b ? a : b; }
inline int mini(int a, int b) { return a < b ? a : b; }

/* Fila horizontal [xa, xb) sin suavizado (el interior de las formas). */
void tramo(Lienzo& L, int y, int xa, int xb, uint16_t color, int alfa) {
    if (y < L.y0 || y >= L.y1) return;
    xa = maxi(xa, L.x0);
    xb = mini(xb, L.x1);
    uint16_t* p = L.px + (int32_t)y * L.w;
    if (alfa >= 255) for (int x = xa; x < xb; x++) p[x] = color;
    else for (int x = xa; x < xb; x++) p[x] = mezcla(color, p[x], alfa);
}

/* Distancia (con signo, negativa dentro) de (px,py) al rectángulo redondeado
 * de centro (cx,cy), semiejes (hx,hy) y radio r. */
inline float distRect(float px, float py, float cx, float cy, float hx, float hy, float r) {
    const float qx = fabsf(px - cx) - (hx - r), qy = fabsf(py - cy) - (hy - r);
    const float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
    const float fuera = sqrtf(ox * ox + oy * oy);
    const float dentro = qx > qy ? qx : qy;
    return fuera + (dentro < 0 ? dentro : 0) - r;
}

}  // namespace

void circulo(Lienzo& L, float cx, float cy, float r, uint16_t color, int alfa) {
    const int ya = maxi((int)floorf(cy - r - 1), L.y0), yb = mini((int)ceilf(cy + r + 1), L.y1 - 1);
    for (int y = ya; y <= yb; y++) {
        const float dy = y - cy;
        const float h2 = (r + 1) * (r + 1) - dy * dy;
        if (h2 <= 0) continue;
        const float h = sqrtf(h2);
        const int xa = maxi((int)floorf(cx - h), L.x0), xb = mini((int)ceilf(cx + h), L.x1 - 1);
        /* interior seguro: distancia <= r - 0,5 */
        const float hi2 = (r - 0.5f) * (r - 0.5f) - dy * dy;
        int ia = xb + 1, ib = xb;
        if (hi2 > 0) {
            const float hi = sqrtf(hi2);
            ia = (int)ceilf(cx - hi);
            ib = (int)floorf(cx + hi);
        }
        for (int x = xa; x <= xb; x++) {
            if (x >= ia && x <= ib) { tramo(L, y, x, mini(ib + 1, xb + 1), color, alfa); x = ib; continue; }
            const float dx = x - cx;
            punto(L, x, y, color, alfaDe(r + 0.5f - sqrtf(dx * dx + dy * dy), alfa));
        }
    }
}

void anillo(Lienzo& L, float cx, float cy, float r, float grosor, uint16_t color, int alfa) {
    const float ri = r - grosor;
    const int ya = maxi((int)floorf(cy - r - 1), L.y0), yb = mini((int)ceilf(cy + r + 1), L.y1 - 1);
    const int xa = maxi((int)floorf(cx - r - 1), L.x0), xb = mini((int)ceilf(cx + r + 1), L.x1 - 1);
    for (int y = ya; y <= yb; y++)
        for (int x = xa; x <= xb; x++) {
            const float dx = x - cx, dy = y - cy, d = sqrtf(dx * dx + dy * dy);
            const float fuera = r + 0.5f - d, dentro = d - ri + 0.5f;
            const float c = fuera < dentro ? fuera : dentro;
            punto(L, x, y, color, alfaDe(c, alfa));
        }
}

void rectRedondeado(Lienzo& L, int x, int y, int w, int h, int r, uint16_t color, int alfa) {
    if (w <= 0 || h <= 0) return;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    if (r <= 0) {
        for (int yy = y; yy < y + h; yy++) tramo(L, yy, x, x + w, color, alfa);
        return;
    }
    /* centros de los píxeles: x .. x+w-1 */
    const float cx = x + (w - 1) * 0.5f, cy = y + (h - 1) * 0.5f;
    const float hx = w * 0.5f, hy = h * 0.5f;
    for (int yy = maxi(y, L.y0); yy < mini(y + h, L.y1); yy++) {
        if (yy >= y + r && yy < y + h - r) {   /* franja central: recta */
            tramo(L, yy, x, x + w, color, alfa);
            continue;
        }
        for (int xx = maxi(x, L.x0); xx < mini(x + w, L.x1); xx++) {
            if (xx >= x + r && xx < x + w - r) { tramo(L, yy, xx, x + w - r, color, alfa); xx = x + w - r - 1; continue; }
            const float d = distRect((float)xx, (float)yy, cx, cy, hx, hy, (float)r);
            punto(L, xx, yy, color, alfaDe(0.5f - d, alfa));
        }
    }
}

void marcoRedondeado(Lienzo& L, int x, int y, int w, int h, int r, float grosor, uint16_t color, int alfa) {
    if (w <= 0 || h <= 0) return;
    if (r * 2 > w) r = w / 2;
    if (r * 2 > h) r = h / 2;
    const float cx = x + (w - 1) * 0.5f, cy = y + (h - 1) * 0.5f;
    const float hx = w * 0.5f, hy = h * 0.5f;
    const int g = (int)ceilf(grosor) + 1;
    for (int yy = maxi(y, L.y0); yy < mini(y + h, L.y1); yy++) {
        const bool borde = yy < y + g + r || yy >= y + h - g - r;
        for (int xx = maxi(x, L.x0); xx < mini(x + w, L.x1); xx++) {
            if (!borde && xx >= x + g && xx < x + w - g) { xx = x + w - g - 1; continue; }
            const float d = distRect((float)xx, (float)yy, cx, cy, hx, hy, (float)r);
            const float fuera = 0.5f - d, dentro = d + grosor + 0.5f;
            punto(L, xx, yy, color, alfaDe(fuera < dentro ? fuera : dentro, alfa));
        }
    }
}

void linea(Lienzo& L, float x0, float y0, float x1, float y1, uint16_t color, float grosor, int alfa) {
    const float r = grosor * 0.5f;
    const float dx = x1 - x0, dy = y1 - y0, L2 = dx * dx + dy * dy;
    const int xa = maxi((int)floorf(fminf(x0, x1) - r - 1), L.x0), xb = mini((int)ceilf(fmaxf(x0, x1) + r + 1), L.x1 - 1);
    const int ya = maxi((int)floorf(fminf(y0, y1) - r - 1), L.y0), yb = mini((int)ceilf(fmaxf(y0, y1) + r + 1), L.y1 - 1);
    for (int y = ya; y <= yb; y++)
        for (int x = xa; x <= xb; x++) {
            const float px = x - x0, py = y - y0;
            float t = L2 > 1e-6f ? (px * dx + py * dy) / L2 : 0.0f;
            t = t < 0 ? 0 : (t > 1 ? 1 : t);
            const float ex = px - t * dx, ey = py - t * dy;
            punto(L, x, y, color, alfaDe(r + 0.5f - sqrtf(ex * ex + ey * ey), alfa));
        }
}

}  // namespace pui
