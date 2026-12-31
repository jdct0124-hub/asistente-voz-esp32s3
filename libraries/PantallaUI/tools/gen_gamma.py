#!/usr/bin/env python3
"""Genera src/gen/pui_gamma.h: la corrección de la letra suavizada CLARA
sobre fondo OSCURO (v23.48).

    python -X utf8 tools/gen_gamma.py [--vista salida.png]

El porqué. La letra viene en 16 niveles de cobertura (4 bits) y se mezcla
con el fondo en RGB565 "a lo bruto": color = fondo + a·(frente − fondo),
sobre valores que la pantalla NO muestra lineales (gamma ≈ 2,2). Eso no es
simétrico:
  · letra oscura sobre claro (tema Claro): un píxel de borde a medias sale
    MÁS oscuro de lo que tocaría → el trazo engorda y se ve firme;
  · letra clara sobre oscuro (los demás temas): el mismo píxel emite mucha
    MENOS luz (0,5 → 0,5^2,2 = 22 %) → el trazo adelgaza, los bordes se
    quedan grises y la letra se ve borrosa.
Así que el tema Claro se veía más nítido que todos los demás.

El arreglo. Para letra clara sobre fondo oscuro se sube la cobertura hasta
que el trazo pese, en luz, lo mismo que pesa el oscuro sobre claro con el
mismo contraste: el tema Claro es la referencia, porque es el que se ve
bien. Con r = Y(fondo)/Y(letra) (luma, 0 = fondo negro) y γ = GAMMA:

    peso de referencia  w = (1 − (1 − a(1−r))^γ) / (1 − r^γ)
    cobertura corregida a' = ((r^γ + w(1 − r^γ))^(1/γ) − r) / (1 − r)

Con r = 0 queda a' = (1 − (1 − a)^γ)^(1/γ); con r → 1, a' → a (sin
contraste no hay nada que corregir). La letra oscura sobre claro NO se toca.
La tabla tiene R_PASOS+1 filas de r (0, 1/8 … 1) por 16 niveles.

Por qué γ = 1,6 y no la 2,2 de la pantalla: con 2,2 la luz coincide, pero
en la vista (--vista) la letra clara salía MÁS gruesa que la del Claro; lo
claro sobre negro ya parece más gordo de por sí (irradiación). Con 1,6 el
peso a la vista es el del Claro. Es el único mando: si en la placa se ve
gruesa, bajarlo; si sigue fina, subirlo, y regenerar.
"""
import argparse
import os

RAIZ = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
SALIDA = os.path.join(RAIZ, "src", "gen", "pui_gamma.h")
GAMMA = 1.6
R_PASOS = 8


def corrige(a, r, g=GAMMA):
    """Cobertura corregida (0..1) de la cobertura a con r = Yfondo/Yletra."""
    if a <= 0.0 or a >= 1.0 or r >= 1.0:
        return a
    w = (1.0 - (1.0 - a * (1.0 - r)) ** g) / (1.0 - r ** g)
    return ((r ** g + w * (1.0 - r ** g)) ** (1.0 / g) - r) / (1.0 - r)


def tabla():
    return [[round(255 * corrige(n / 15.0, i / R_PASOS)) for n in range(16)]
            for i in range(R_PASOS + 1)]


def escribe(t):
    filas = ",\n".join("    { " + ", ".join(f"{v:3d}" for v in fila) + " }" for fila in t)
    txt = f"""/* pui_gamma.h — GENERADO por tools/gen_gamma.py (de la Calculadora_S3). No editar a mano.
 *
 * Cobertura corregida (0..255) de la letra suavizada CLARA sobre fondo
 * OSCURO, para que pese lo mismo que la oscura sobre clara (el tema Claro).
 * Fila: r = Y(fondo)/Y(letra) en pasos de 1/{R_PASOS} (0 = fondo negro).
 * Columna: nivel de cobertura del glifo, 0..15. gamma = {GAMMA}.
 * Ver el porqué y la fórmula en el generador. */
#ifndef PUI_GAMMA_H
#define PUI_GAMMA_H

#include <stdint.h>

namespace pui_gamma {{

static const int R_PASOS = {R_PASOS};

static const uint8_t COBERTURA[R_PASOS + 1][16] = {{
{filas}
}};

}} /* namespace pui_gamma */

#endif /* PUI_GAMMA_H */
"""
    with open(SALIDA, "wb") as f:
        f.write(txt.replace("\n", "\r\n").encode("utf-8"))


def vista(ruta):
    """Antes/después a 4 aumentos: Claro, y Oscuro/Ámbar/Azul sin y con."""
    import matplotlib
    from PIL import Image, ImageDraw, ImageFont
    ttf = os.path.join(os.path.dirname(matplotlib.__file__), "mpl-data", "fonts", "ttf",
                       "DejaVuSansMono.ttf")
    fuente = ImageFont.truetype(ttf, 10)
    texto = "Ajustes  sin(x)+3,14159  Gráficos"
    mascara = Image.new("L", (200, 12), 0)
    ImageDraw.Draw(mascara).text((2, 9), texto, font=fuente, fill=255, anchor="ls")
    cob = [[(mascara.getpixel((x, y)) * 15 + 127) // 255 for x in range(200)] for y in range(12)]

    def luma(c):
        return (54 * c[0] + 183 * c[1] + 19 * c[2]) / 256

    temas = [("Claro", (0, 0, 0), (255, 255, 255)),
             ("Oscuro", (255, 255, 255), (0, 0, 0)),
             ("Ambar", (255, 165, 0), (0, 0, 0)),
             ("Azul noche", (231, 231, 231), (0, 0, 66))]
    t = tabla()
    filas = []
    for nombre, fr, bg in temas:
        for corregir in (False, True):
            if nombre == "Claro" and corregir:
                continue
            im = Image.new("RGB", (200, 12), bg)
            yf, yb = luma(fr), luma(bg)
            fila_t = None
            if corregir and yf > yb:
                fila_t = t[min(R_PASOS, round(yb / yf * R_PASOS))]
            for y in range(12):
                for x in range(200):
                    n = cob[y][x]
                    if not n:
                        continue
                    a = (fila_t[n] if fila_t else n * 17) / 255
                    im.putpixel((x, y), tuple(round(b + a * (f - b)) for f, b in zip(fr, bg)))
            filas.append(im.resize((800, 48), Image.NEAREST))
    hoja = Image.new("RGB", (800, 52 * len(filas)), (128, 128, 128))
    for i, im in enumerate(filas):
        hoja.paste(im, (0, i * 52))
    hoja.save(ruta)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--vista", help="PNG de antes/después")
    args = ap.parse_args()
    t = tabla()
    escribe(t)
    for i, fila in enumerate(t):
        print(f"r={i}/{R_PASOS}: {fila}")
    if args.vista:
        vista(args.vista)


if __name__ == "__main__":
    main()
