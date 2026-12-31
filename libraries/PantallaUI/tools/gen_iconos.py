#!/usr/bin/env python3
"""Genera src/gen/pui_iconos.{h,cpp}: los iconos de PantallaUI.

    python -X utf8 tools/gen_iconos.py [--vista hoja.png]

Método de la Calculadora_S3 (tools/gen_iconos.py, v23.20): cada icono se
dibuja con PRIMITIVAS vectoriales en una rejilla de 24 unidades, a 4x, y se
reduce promediando el área; el suavizado sale de ahí. Misma regla para
todos: trazo de 2 unidades con extremos redondeados, caja óptica de 20
unidades centrada, rellenos solo donde el relleno es el significado.

Se generan dos tamaños desde el mismo dibujo: 24 px (pestañas, equipos,
cabecera) y 16 px (filas de listas, avisos). Alfa a 4 bits por píxel; el
color lo pone quien dibuja (pui::icono), así un icono vale para cualquier
tema y para los estados normal, activo y pulsado.
"""
import argparse
import math
import os

from PIL import Image, ImageDraw

RAIZ = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
SALIDA_H = os.path.join(RAIZ, "src", "gen", "pui_iconos.h")
SALIDA_CPP = os.path.join(RAIZ, "src", "gen", "pui_iconos.cpp")
REJILLA = 24
ESC = 4
TRAZO = 2.0
TAMANOS = (24, 16)


class Lienzo:
    def __init__(self):
        self.im = Image.new("L", (REJILLA * ESC, REJILLA * ESC), 0)
        self.d = ImageDraw.Draw(self.im)

    def _p(self, x, y):
        return (x * ESC, y * ESC)

    def linea(self, pts, w=TRAZO, v=255):
        q = [self._p(*p) for p in pts]
        r = w * ESC / 2
        if len(q) > 1:
            self.d.line(q, fill=v, width=int(round(w * ESC)), joint="curve")
        for (x, y) in q:
            self.d.ellipse([x - r, y - r, x + r, y + r], fill=v)

    def cerrada(self, pts, w=TRAZO, v=255):
        self.linea(list(pts) + [pts[0]], w, v)

    def relleno(self, pts, v=255):
        self.d.polygon([self._p(*p) for p in pts], fill=v)

    def circulo(self, cx, cy, r, w=TRAZO, v=255, lleno=False):
        R = r * ESC
        x, y = self._p(cx, cy)
        if lleno:
            self.d.ellipse([x - R, y - R, x + R, y + R], fill=v)
        else:
            self.d.ellipse([x - R, y - R, x + R, y + R], outline=v, width=int(round(w * ESC)))

    def borra_circulo(self, cx, cy, r):
        self.circulo(cx, cy, r, v=0, lleno=True)

    def arco(self, cx, cy, r, a0, a1, w=TRAZO, v=255):
        """Arco en grados (0 = derecha, sentido horario como PIL), con extremos redondeados."""
        n = max(8, int(abs(a1 - a0) / 6))
        pts = [(cx + r * math.cos(math.radians(a0 + (a1 - a0) * k / n)),
                cy + r * math.sin(math.radians(a0 + (a1 - a0) * k / n))) for k in range(n + 1)]
        self.linea(pts, w, v)

    def caja(self, x0, y0, x1, y1, r=2.0, w=TRAZO, lleno=False, v=255):
        a, b = self._p(x0, y0), self._p(x1, y1)
        if lleno:
            self.d.rounded_rectangle([a, b], radius=r * ESC, fill=v)
        else:
            self.d.rounded_rectangle([a, b], radius=r * ESC, outline=v, width=int(round(w * ESC)))

    def borra_caja(self, x0, y0, x1, y1, r=0.0):
        self.caja(x0, y0, x1, y1, r=r, lleno=True, v=0)

    def reduce(self, lado):
        return self.im.resize((lado, lado), Image.BOX)


def bezier(p0, p1, p2, p3, n=20):
    out = []
    for k in range(n + 1):
        t = k / n
        u = 1 - t
        out.append((u ** 3 * p0[0] + 3 * u * u * t * p1[0] + 3 * u * t * t * p2[0] + t ** 3 * p3[0],
                    u ** 3 * p0[1] + 3 * u * u * t * p1[1] + 3 * u * t * t * p2[1] + t ** 3 * p3[1]))
    return out


# ── Navegación y pestañas ─────────────────────────────────────────────

def chat(L):
    L.caja(3, 4, 21, 17, r=5)
    L.relleno([(7, 15.5), (7, 21.5), (12.5, 15.5)])
    for x in (8, 12, 16):
        L.circulo(x, 10.5, 1.3, lleno=True)


def equipos(L):            # casa
    L.linea([(3, 11.5), (12, 3.5), (21, 11.5)])
    L.linea([(5.5, 9.5), (5.5, 20.5), (18.5, 20.5), (18.5, 9.5)])
    L.caja(10, 14, 14, 20.5, r=1, w=1.8)


def estado(L):             # pulso
    L.linea([(2.5, 13), (7, 13), (9.5, 6), (13.5, 19), (16, 11), (17.5, 13), (21.5, 13)])


def ajustes(L):            # engranaje de 8 dientes
    cx, cy = 12, 12
    pts = []
    for k in range(8):
        a = k * math.pi / 4
        for (da, r) in ((-0.22, 9.5), (0.22, 9.5), (0.36, 7.0), (0.79 - 0.36, 7.0)):
            pts.append((cx + r * math.cos(a + da), cy + r * math.sin(a + da)))
    L.relleno(pts)
    L.borra_circulo(cx, cy, 3.4)


def atras(L):
    L.linea([(14.5, 5), (7.5, 12), (14.5, 19)], w=2.4)


def adelante(L):
    L.linea([(9.5, 5), (16.5, 12), (9.5, 19)], w=2.4)


def abajo(L):
    L.linea([(5, 9), (12, 16), (19, 9)], w=2.4)


def cerrar(L):
    L.linea([(6, 6), (18, 18)], w=2.2)
    L.linea([(18, 6), (6, 18)], w=2.2)


def qr(L):
    for (x, y) in ((3, 3), (14, 3), (3, 14)):
        L.caja(x, y, x + 7, y + 7, r=1.2, w=1.8)
        L.caja(x + 2.6, y + 2.6, x + 4.4, y + 4.4, r=0.3, lleno=True)
    for (x, y) in ((14, 14), (18.5, 14), (14, 18.5), (18.5, 18.5), (16.2, 16.2)):
        L.caja(x, y, x + 2.4, y + 2.4, r=0.4, lleno=True)


def mic(L):
    L.caja(8.5, 2.5, 15.5, 14.5, r=3.5, lleno=True)
    L.arco(12, 11, 7, 0, 180)
    L.linea([(12, 18), (12, 21.5)])
    L.linea([(8.5, 21.5), (15.5, 21.5)])


def enviar(L):             # avión de papel
    L.relleno([(3, 4), (21.5, 12), (3, 20), (5.5, 12)])
    L.relleno([(5.5, 12), (12, 12), (5.5, 13.2)], v=0)


def borrar(L):             # tecla de borrar
    L.cerrada([(8, 5), (20.5, 5), (20.5, 19), (8, 19), (2.5, 12)], w=1.9)
    L.linea([(11.5, 9), (16.5, 15)], w=1.9)
    L.linea([(16.5, 9), (11.5, 15)], w=1.9)


def mayus(L):
    L.cerrada([(12, 3.5), (20.5, 12), (15.5, 12), (15.5, 19), (8.5, 19), (8.5, 12), (3.5, 12)], w=1.9)


def mayus_fija(L):
    L.relleno([(12, 3.5), (20.5, 12), (15.5, 12), (15.5, 16), (8.5, 16), (8.5, 12), (3.5, 12)])
    L.linea([(8.5, 20.5), (15.5, 20.5)], w=2.0)


# ── Red y seguridad ───────────────────────────────────────────────────

def wifi(L):
    for r in (15.5, 10.5, 5.5):
        L.arco(12, 19.5, r, 225, 315, w=2.2)
    L.circulo(12, 19.5, 1.8, lleno=True)


def wifi_off(L):
    for r in (15.5, 10.5, 5.5):
        L.arco(12, 19.5, r, 225, 315, w=2.2)
    L.circulo(12, 19.5, 1.8, lleno=True)
    L.linea([(4, 3.5), (20, 21)], w=4.5, v=0)
    L.linea([(4, 3.5), (20, 21)], w=2.0)


def candado(L):
    L.caja(5, 10.5, 19, 21, r=2.2, lleno=True)
    L.arco(12, 10.5, 4.8, 180, 360, w=2.2)
    L.linea([(7.2, 10.5), (7.2, 9.5)], w=2.2)
    L.linea([(16.8, 10.5), (16.8, 9.5)], w=2.2)
    L.circulo(12, 15, 1.6, v=0, lleno=True)


def ojo(L):
    L.linea(bezier((2.5, 12), (6, 5.5), (18, 5.5), (21.5, 12)) +
            bezier((21.5, 12), (18, 18.5), (6, 18.5), (2.5, 12)))
    L.circulo(12, 12, 3.2, lleno=True)


def ojo_no(L):
    ojo(L)
    L.linea([(4, 4), (20, 20)], w=4.6, v=0)
    L.linea([(4, 4), (20, 20)], w=2.0)


def refrescar(L):
    L.arco(12, 12, 7.5, -60, 230)
    L.relleno([(16.5, 2.5), (20.5, 7.5), (14.2, 8.6)])


def check(L):
    L.linea([(4.5, 12.5), (9.5, 17.5), (19.5, 6.5)], w=2.6)


def aviso(L):
    L.cerrada([(12, 3), (21.5, 20), (2.5, 20)], w=2.0)
    L.linea([(12, 9), (12, 14)], w=2.2)
    L.circulo(12, 17, 1.3, lleno=True)


def info(L):
    L.circulo(12, 12, 9)
    L.linea([(12, 11), (12, 17)], w=2.2)
    L.circulo(12, 7.5, 1.4, lleno=True)


def power(L):
    L.arco(12, 13, 8, -55, 235, w=2.2)
    L.linea([(12, 3), (12, 12)], w=2.2)


def reloj(L):
    L.circulo(12, 12, 9)
    L.linea([(12, 6.5), (12, 12), (16, 14)])


# ── Tipos de dispositivo (DevType del asistente: LED, BULB, RGB, STRIP,
#    MOTOR, CURTAIN, CUSTOM) ──────────────────────────────────────────

def bombilla(L):
    L.linea(bezier((9, 16.5), (9, 13.5), (5.5, 12.5), (5.5, 9)) +
            bezier((5.5, 9), (5.5, 1.5), (18.5, 1.5), (18.5, 9)) +
            bezier((18.5, 9), (18.5, 12.5), (15, 13.5), (15, 16.5)))
    L.linea([(9, 16.5), (15, 16.5)])
    L.linea([(9.5, 19.5), (14.5, 19.5)])
    L.linea([(11, 22), (13, 22)])


def led(L):
    L.caja(8, 5, 16, 15, r=4, lleno=True)
    L.linea([(6.5, 15), (17.5, 15)])
    L.linea([(10, 15), (10, 21.5)], w=1.6)
    L.linea([(14, 15), (14, 19)], w=1.6)


def rgb(L):
    for (x, y) in ((12, 8.5), (8.5, 14.5), (15.5, 14.5)):
        L.circulo(x, y, 5.5, w=1.8)


def tira(L):
    L.caja(2.5, 8.5, 21.5, 15.5, r=2, w=1.8)
    for x in (6.5, 12, 17.5):
        L.circulo(x, 12, 1.7, lleno=True)


def ventilador(L):
    for k in range(3):
        a = math.radians(-90 + k * 120)
        ca, sa = math.cos(a), math.sin(a)
        rot = lambda px, py: (12 + px * ca - py * sa, 12 + px * sa + py * ca)
        L.relleno([rot(*p) for p in
                   bezier((1.5, 0), (4, -3.5), (9.5, -3.5), (9.5, 0)) + bezier((9.5, 0), (9.5, 2.5), (5, 3), (1.5, 1.8))])
    L.circulo(12, 12, 2.2, lleno=True)


def persiana(L):            # persiana de lamas con su barra y su cordón
    L.linea([(3, 3.5), (21, 3.5)], w=2.4)
    for y in (7.5, 11.0, 14.5, 18.0):
        L.linea([(5.5, y), (18.5, y)], w=2.0)
    L.linea([(20.5, 3.5), (20.5, 15)], w=1.3)
    L.circulo(20.5, 16.5, 1.5, lleno=True)


def enchufe(L):
    L.caja(4, 4, 20, 20, r=4.5)
    L.circulo(9, 12, 1.7, lleno=True)
    L.circulo(15, 12, 1.7, lleno=True)


# ── Rutinas (v1.1) ───────────────────────────────────────────────────

def play(L):
    L.relleno([(8, 4.5), (20, 12), (8, 19.5)])


def mas(L):
    L.linea([(12, 4.5), (12, 19.5)], w=2.4)
    L.linea([(4.5, 12), (19.5, 12)], w=2.4)


def papelera(L):
    L.linea([(4, 6.5), (20, 6.5)], w=2.0)
    L.linea([(9.5, 6.5), (10, 3.5), (14, 3.5), (14.5, 6.5)], w=1.8)
    L.cerrada([(6.5, 6.5), (7.8, 20.5), (16.2, 20.5), (17.5, 6.5)], w=1.9)
    L.linea([(10.2, 10), (10.5, 17)], w=1.5)
    L.linea([(13.8, 10), (13.5, 17)], w=1.5)


ICONOS = [
    ("CHAT", chat), ("EQUIPOS", equipos), ("ESTADO", estado), ("AJUSTES", ajustes),
    ("ATRAS", atras), ("ADELANTE", adelante), ("ABAJO", abajo), ("CERRAR", cerrar),
    ("QR", qr), ("MIC", mic), ("ENVIAR", enviar), ("BORRAR", borrar),
    ("MAYUS", mayus), ("MAYUS_FIJA", mayus_fija),
    ("WIFI", wifi), ("WIFI_OFF", wifi_off), ("CANDADO", candado), ("OJO", ojo), ("OJO_NO", ojo_no),
    ("REFRESCAR", refrescar), ("CHECK", check), ("AVISO", aviso), ("INFO", info), ("POWER", power),
    ("RELOJ", reloj),
    ("LED", led), ("BOMBILLA", bombilla), ("RGB", rgb), ("TIRA", tira),
    ("VENTILADOR", ventilador), ("PERSIANA", persiana), ("ENCHUFE", enchufe),
    ("PLAY", play), ("MAS", mas), ("PAPELERA", papelera),
]


def nibbles(im):
    px = [(v * 15 + 127) // 255 for v in (im.get_flattened_data() if hasattr(im, 'get_flattened_data') else im.getdata())]
    if len(px) % 2:
        px.append(0)
    return [(px[k] << 4) | px[k + 1] for k in range(0, len(px), 2)]


def genera():
    res = []
    for nombre, f in ICONOS:
        L = Lienzo()
        f(L)
        res.append((nombre, {lado: L.reduce(lado) for lado in TAMANOS}))
    return res


def escribe(res):
    H = ["/*", " * pui_iconos.h — Iconos de PantallaUI, alfa de 4 bits.",
         " * GENERADO por tools/gen_iconos.py: no editar a mano.", " */",
         "#ifndef PUI_ICONOS_H", "#define PUI_ICONOS_H", "", "#include <stdint.h>", "",
         "namespace pui {", "", "enum class Icono : uint8_t {"]
    H += ["    %s," % n for n, _ in res]
    H += ["    N", "};", "", "namespace iconos {",
          "/* Datos por filas, dos píxeles por byte (el de la izquierda en el nibble alto). */"]
    for lado in TAMANOS:
        H.append("extern const uint8_t DATOS%d[(int)Icono::N][%d];" % (lado, (lado * lado + 1) // 2))
    H += ["}  // namespace iconos", "", "}  // namespace pui", "", "#endif  // PUI_ICONOS_H", ""]
    C = ["/* pui_iconos.cpp — GENERADO por tools/gen_iconos.py: no editar a mano. */",
         '#include "pui_iconos.h"', "", "namespace pui {", "namespace iconos {"]
    for lado in TAMANOS:
        C += ["", "const uint8_t DATOS%d[(int)Icono::N][%d] = {" % (lado, (lado * lado + 1) // 2)]
        for nombre, ims in res:
            d = nibbles(ims[lado])
            C.append("    {   /* %s */" % nombre)
            for k in range(0, len(d), 24):
                C.append("        " + ",".join("0x%02X" % v for v in d[k:k + 24]) + ",")
            C.append("    },")
        C.append("};")
    C += ["", "}  // namespace iconos", "}  // namespace pui", ""]
    os.makedirs(os.path.dirname(SALIDA_H), exist_ok=True)
    for ruta, lin in ((SALIDA_H, H), (SALIDA_CPP, C)):
        with open(ruta, "wb") as f:
            f.write("\n".join(lin).encode("utf-8"))
    total = sum(len(res) * ((l * l + 1) // 2) for l in TAMANOS)
    print("pui_iconos: %d iconos x %s px, %d bytes" % (len(res), TAMANOS, total))


def vista(res, ruta):
    cols = 8
    filas = (len(res) + cols - 1) // cols
    W, H, Z = 70, 58, 3
    hoja = Image.new("RGB", (cols * W, filas * H), (255, 255, 255))
    d = ImageDraw.Draw(hoja)
    for i, (nombre, ims) in enumerate(res):
        x0, y0 = (i % cols) * W, (i // cols) * H
        hoja.paste(Image.new("RGB", (24, 24), (0, 128, 105)), (x0 + 6, y0 + 6), ims[24])
        hoja.paste(Image.new("RGB", (16, 16), (17, 27, 33)), (x0 + 40, y0 + 10), ims[16])
        d.text((x0 + 4, y0 + 38), nombre.lower()[:11], fill=(90, 90, 90))
    hoja.resize((hoja.width * Z, hoja.height * Z), Image.NEAREST).save(ruta)
    print(ruta)


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--vista")
    a = ap.parse_args()
    r = genera()
    escribe(r)
    if a.vista:
        vista(r, a.vista)
