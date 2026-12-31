#!/usr/bin/env python3
"""Prueba de larga duracion (A5): ¿se trocea la RAM interna con los dias?

    python tools/prueba_larga.py COM5 --horas 72 [--csv prueba.csv]

Cada minuto, por el puerto serie:
  - /wit   una conexion TLS completa con api.wit.ai (lo que hace cada orden de voz)
  - una orden al motor (alterna "enciende..." / "apaga..." de --equipo)
Cada 5 minutos, /diag, y guarda en el CSV: hora, uptime, RAM interna libre, minima,
BLOQUE CONTIGUO MAYOR y PSRAM. Si el bloque mayor baja de forma sostenida, o el
uptime vuelve a 0 (reinicio), la sospecha A5 se confirma.

Criterio de aceptacion: 72 h sin reinicios, /wit siempre OK y el bloque interno
mayor por encima de 40 KB (el handshake TLS necesita unos 32 KB contiguos).
"""
import argparse
import csv
import re
import sys
import time

import serial

DIAG = re.compile(r"\[diag\] serie=(\S+) fw=(\S+) uptime=(\d+) s seguro=(\d) heap_int=(\d+) min_int=(\d+) "
                  r"bloque_int=(\d+) psram=(\d+)")


def enviar(s: serial.Serial, linea: str, espera: float = 0.3) -> str:
    s.reset_input_buffer()
    s.write((linea + "\n").encode())
    s.flush()
    fin = time.time() + espera
    out = b""
    while time.time() < fin:
        out += s.read(4096)
    return out.decode("utf-8", "replace")


def main() -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("puerto")
    p.add_argument("--horas", type=float, default=72)
    p.add_argument("--csv", default="prueba_larga.csv")
    p.add_argument("--equipo", default="luz de la sala")
    a = p.parse_args()

    s = serial.Serial()
    s.port, s.baudrate, s.timeout = a.puerto, 115200, 0.2
    s.dtr = s.rts = False  # abrir el puerto no debe reiniciar el ESP32
    s.open()
    fin = time.time() + a.horas * 3600
    vuelta, fallos_wit, ultimo_uptime = 0, 0, -1
    with open(a.csv, "a", newline="") as f:
        w = csv.writer(f)
        if f.tell() == 0:
            w.writerow(["hora", "uptime_s", "heap_int", "min_int", "bloque_int", "psram", "fallos_wit"])
        while time.time() < fin:
            t0 = time.time()
            r = enviar(s, "/wit", 20)
            if "[wit] OK" not in r:
                fallos_wit += 1
                print(time.strftime("%H:%M:%S"), "wit FALLO:", r.strip()[-120:])
            enviar(s, ("enciende " if vuelta % 2 == 0 else "apaga ") + a.equipo, 1)
            if vuelta % 5 == 0:
                m = DIAG.search(enviar(s, "/diag", 1))
                if m:
                    uptime = int(m.group(3))
                    if uptime < ultimo_uptime:
                        print(time.strftime("%H:%M:%S"), "REINICIO detectado (uptime volvio a", uptime, ")")
                    ultimo_uptime = uptime
                    w.writerow([time.strftime("%Y-%m-%d %H:%M:%S"), uptime, m.group(5), m.group(6), m.group(7),
                                m.group(8), fallos_wit])
                    f.flush()
                    print(time.strftime("%H:%M:%S"), f"uptime {uptime} s, bloque interno {m.group(7)} B, "
                          f"min {m.group(6)} B, fallos wit {fallos_wit}")
            vuelta += 1
            time.sleep(max(0.0, 60 - (time.time() - t0)))
    print(f"fin: {vuelta} vueltas, {fallos_wit} fallos de wit, CSV en {a.csv}")
    sys.exit(1 if fallos_wit else 0)


if __name__ == "__main__":
    main()
