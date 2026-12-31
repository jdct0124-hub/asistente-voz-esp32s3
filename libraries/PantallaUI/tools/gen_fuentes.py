#!/usr/bin/env python3
"""Genera src/gen/pui_fuentes.{h,cpp}: la letra suavizada de PantallaUI.

    python -X utf8 tools/gen_fuentes.py [--vista muestra.png]

Portado de la Calculadora_S3 (tools/gen_letra_aa.py, v23.19/v23.20): la
misma técnica, pero indexada por Unicode (sin CP437) y con varios estilos.

Cada glifo se rasteriza con FreeType (PIL) al tamaño final y se guarda su
cobertura a 4 bits por píxel (dos píxeles por byte, el de la izquierda en
el nibble alto). Las métricas (dx, dy desde la línea base, avance) salen
de la propia fuente, así el texto es proporcional y con su kerning básico.

Los estilos 0 (PEQ) y 4 (GRANDE) tienen la línea base donde la tenía la
fuente clásica 6x8 de Adafruit GFX en tamaño 1 y 2 (fila 7 y 14 de la
celda): sustituyen a esa fuente sin mover la maquetación vertical.

DejaVu Sans: Bitstream Vera Fonts Copyright (c) 2003 Bitstream, Inc.;
DejaVu changes are in public domain. Licencia libre que permite
incrustarla y modificarla (https://dejavu-fonts.github.io/License.html).
Se toma la copia que trae matplotlib.
"""
import argparse
import os

import matplotlib
from PIL import Image, ImageDraw, ImageFont

DIR_TTF = os.path.join(os.path.dirname(matplotlib.__file__), "mpl-data", "fonts", "ttf")
RAIZ = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
SALIDA_H = os.path.join(RAIZ, "src", "gen", "pui_fuentes.h")
SALIDA_CPP = os.path.join(RAIZ, "src", "gen", "pui_fuentes.cpp")

# (nombre, archivo, tamaño en px, línea base desde arriba de la celda, alto de línea[, solo])
# "solo": si está, únicamente esos caracteres llevan píxeles (los demás quedan
# vacíos, con su avance): así un estilo enorme para el reloj ocupa poco.
ESTILOS = [
    ("PEQ",     "DejaVuSans.ttf",      10, 7,  10),
    ("PEQ_N",   "DejaVuSans-Bold.ttf", 10, 7,  10),
    ("MEDIO",   "DejaVuSans.ttf",      13, 10, 14),
    ("MEDIO_N", "DejaVuSans-Bold.ttf", 13, 10, 14),
    ("GRANDE",  "DejaVuSans.ttf",      18, 14, 18),
    ("TITULO",  "DejaVuSans-Bold.ttf", 17, 13, 18),
    ("ENORME",  "DejaVuSans-Bold.ttf", 24, 19, 26),
    ("MINI",    "DejaVuSans.ttf",       8, 6,  8),
    ("RELOJ",   "DejaVuSans.ttf",      72, 56, 76, "0123456789:"),
]

EXTRA = "áéíóúñÁÉÍÓÚÑüÜçÇ¿¡°·×÷±²³ºª«»…–—‘’“”€✓✗▸◂←→↑↓•"


def caracteres():
    cs = [chr(c) for c in range(32, 127)]
    for ch in EXTRA:
        if ch not in cs:
            cs.append(ch)
    return cs


def glifo(fuente, ch):
    """(ancho, alto, dx, dy, avance, píxeles 0..15)."""
    P, B = 12, 96
    im = Image.new("L", (160, 128), 0)
    ImageDraw.Draw(im).text((P, B), ch, font=fuente, fill=255, anchor="ls")
    avance = int(round(fuente.getlength(ch)))
    caja = im.getbbox()
    if caja is None:
        return 0, 0, 0, 0, avance, []
    x0, y0, x1, y1 = caja
    px = [(im.getpixel((x, y)) * 15 + 127) // 255 for y in range(y0, y1) for x in range(x0, x1)]
    return x1 - x0, y1 - y0, x0 - P, y0 - B, avance, px


def genera(cs):
    tablas = []
    for estilo in ESTILOS:
        nombre, ttf, tam, base, linea = estilo[:5]
        solo = estilo[5] if len(estilo) > 5 else None
        f = ImageFont.truetype(os.path.join(DIR_TTF, ttf), tam)
        datos, meta = [], []
        for ch in cs:
            w, h, dx, dy, av, px = glifo(f, ch)
            if solo is not None and ch not in solo:
                w, h, dx, dy, px = 0, 0, 0, 0, []
            off = len(datos)
            for k in range(0, len(px), 2):
                hi = px[k]
                lo = px[k + 1] if k + 1 < len(px) else 0
                datos.append((hi << 4) | lo)
            meta.append((off, w, h, dx, dy, av))
        assert len(datos) < 65536, nombre
        tablas.append((nombre, ttf, tam, base, linea, datos, meta))
    return tablas


CABECERA = """/*
 * pui_fuentes.%s — DejaVu Sans suavizada, 4 bits por píxel.
 * GENERADO por tools/gen_fuentes.py: no editar a mano.
 *
 * DejaVu Sans: Bitstream Vera Fonts Copyright (c) 2003 Bitstream, Inc.;
 * DejaVu changes are in public domain. Licencia libre (incrustar y
 * modificar): https://dejavu-fonts.github.io/License.html
 */"""


def escribe(cs, tablas):
    n = len(cs)
    H = [CABECERA % "h", "#ifndef PUI_FUENTES_H", "#define PUI_FUENTES_H", "",
         "#include <stdint.h>", "", "namespace pui {", "namespace fuentes {", "",
         "/* Por glifo: desplazamiento en los datos, ancho y alto del mapa de píxeles,",
         " * dx desde la pluma, dy desde la línea base (negativo = arriba) y avance. */",
         "struct Glifo { uint16_t off; uint8_t w, h; int8_t dx, dy; uint8_t avance; };",
         "struct Fuente {",
         "    const Glifo*   glifos;",
         "    const uint8_t* datos;",
         "    uint8_t        base;    /* fila de la línea base desde arriba de la celda */",
         "    uint8_t        linea;   /* alto de línea recomendado */",
         "    uint8_t        px;      /* tamaño de la fuente */",
         "};", "",
         "static const int N_GLIFOS = %d;" % n,
         "static const int N_ESTILOS = %d;" % len(tablas),
         "/* Puntos Unicode de los glifos, ordenados. 0..94 son ASCII 32..126. */",
         "extern const uint16_t CPS[N_GLIFOS];",
         "extern const Fuente   FUENTES[N_ESTILOS];", "",
         "/* Índice del glifo de un punto Unicode, o -1. */",
         "int indice(uint32_t cp);", "",
         "}  // namespace fuentes", "}  // namespace pui", "", "#endif  // PUI_FUENTES_H", ""]

    orden = sorted(range(n), key=lambda i: ord(cs[i]))
    assert orden[:95] == list(range(95))
    C = [CABECERA % "cpp", '#include "pui_fuentes.h"', "", "namespace pui {", "namespace fuentes {", "",
         "const uint16_t CPS[N_GLIFOS] = {"]
    for k in range(0, n, 12):
        C.append("    " + ", ".join("0x%04X" % ord(cs[orden[i]]) for i in range(k, min(n, k + 12))) + ",")
    C.append("};")
    for nombre, ttf, tam, base, linea, datos, meta in tablas:
        C += ["", "/* %s: %s %d px */" % (nombre, ttf, tam), "static const Glifo G_%s[N_GLIFOS] = {" % nombre]
        for i in orden:
            C.append("    { %5d, %2d, %2d, %3d, %3d, %2d },   /* U+%04X */" % (meta[i] + (ord(cs[i]),)))
        C += ["};", "static const uint8_t D_%s[%d] = {" % (nombre, max(1, len(datos)))]
        for k in range(0, len(datos), 20):
            C.append("    " + ",".join("0x%02X" % v for v in datos[k:k + 20]) + ",")
        C.append("};")
    C += ["", "const Fuente FUENTES[N_ESTILOS] = {"]
    for nombre, ttf, tam, base, linea, datos, meta in tablas:
        C.append("    { G_%s, D_%s, %d, %d, %d }," % (nombre, nombre, base, linea, tam))
    C += ["};", "",
          "int indice(uint32_t cp) {",
          "    if (cp >= 32 && cp < 127) return (int)cp - 32;",
          "    int lo = 95, hi = N_GLIFOS - 1;",
          "    while (lo <= hi) {",
          "        const int m = (lo + hi) / 2;",
          "        if (CPS[m] == cp) return m;",
          "        if (CPS[m] < cp) lo = m + 1; else hi = m - 1;",
          "    }",
          "    return -1;",
          "}", "",
          "}  // namespace fuentes", "}  // namespace pui", ""]
    os.makedirs(os.path.dirname(SALIDA_H), exist_ok=True)
    for ruta, lin in ((SALIDA_H, H), (SALIDA_CPP, C)):
        with open(ruta, "wb") as f:
            f.write("\n".join(lin).encode("utf-8"))
    total = sum(len(t[5]) + 8 * n for t in tablas) + 2 * n
    print("pui_fuentes: %d glifos x %d estilos, %d bytes de flash" % (n, len(tablas), total))


def vista(cs, tablas, ruta):
    texto = "Encendido · 40%  ¿Qué tal? Lámpara Cocina ñ ✓ ✗"
    pos = {ch: i for i, ch in enumerate(cs)}
    W = 420
    im = Image.new("RGB", (W, 20 + sum(t[4] + 8 for t in tablas)), (255, 255, 255))
    pon = im.load()
    y = 6
    for nombre, ttf, tam, base, linea, datos, meta in tablas:
        x = 6
        for ch in texto:
            off, w, h, dx, dy, av = meta[pos.get(ch, pos["?"])]
            for r in range(h):
                for q in range(w):
                    k = r * w + q
                    b = datos[off + k // 2]
                    a = (b >> 4) if k % 2 == 0 else (b & 15)
                    X, Y = x + dx + q, y + base + dy + r
                    if a and 0 <= X < im.width and 0 <= Y < im.height:
                        v = int(255 - 238 * a / 15)
                        pon[X, Y] = (v, v, v)
            x += av
        y += linea + 8
    im.resize((im.width * 2, im.height * 2), Image.NEAREST).save(ruta)
    print(ruta)


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--vista")
    a = ap.parse_args()
    c = caracteres()
    t = genera(c)
    escribe(c, t)
    if a.vista:
        vista(c, t, a.vista)
