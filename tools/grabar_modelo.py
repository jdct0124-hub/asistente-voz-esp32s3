#!/usr/bin/env python3
"""Graba el modelo de Jarvis en la particion "llm" de la placa.

    python tools/grabar_modelo.py COM16
    python tools/grabar_modelo.py COM16 --solo-crear     # solo genera models/llm_particion.bin

Junta models/jarvis_q8.bin (pesos int8) y models/tok_hogar.bin (tokenizador)
con una cabecera de 16 B que lee LlmTask:
    "JVS1" | bytes del modelo (u32) | bytes del tokenizador (u32) | 0 (u32)
y lo escribe con el esptool del core de Arduino en el offset de "llm" que
diga partitions.csv. No toca la aplicacion, ni devices.json, ni WakeNet.
"""
import glob
import os
import struct
import subprocess
import sys

AQUI = os.path.dirname(os.path.abspath(__file__))
RAIZ = os.path.join(AQUI, "..")


def particion(nombre):
    for linea in open(os.path.join(RAIZ, "partitions.csv"), encoding="utf-8"):
        c = [x.strip() for x in linea.split("#")[0].split(",")]
        if len(c) >= 5 and c[0] == nombre:
            return int(c[3], 0), int(c[4], 0)
    sys.exit(f"partitions.csv no tiene la particion {nombre}")


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    puerto = sys.argv[1]
    modelo = open(os.path.join(RAIZ, "models", "jarvis_q8.bin"), "rb").read()
    tok = open(os.path.join(RAIZ, "models", "tok_hogar.bin"), "rb").read()
    blob = b"JVS1" + struct.pack("<III", len(modelo), len(tok), 0) + modelo + tok
    offset, tam = particion("llm")
    if len(blob) > tam:
        sys.exit(f"el modelo ({len(blob)} B) no cabe en la particion llm ({tam} B)")
    salida = os.path.join(RAIZ, "models", "llm_particion.bin")
    open(salida, "wb").write(blob)
    print(f"{salida}: {len(blob) / 1e6:.2f} MB -> 0x{offset:X} (particion de {tam / 1e6:.1f} MB)")
    if "--solo-crear" in sys.argv:
        return
    cands = sorted(glob.glob(os.path.join(os.environ["LOCALAPPDATA"], "Arduino15", "packages", "esp32", "tools",
                                          "esptool_py", "*", "esptool.exe")))
    if not cands:
        sys.exit("no encuentro esptool.exe del core esp32 de Arduino")
    cmd = [cands[-1], "--chip", "esp32s3", "--port", puerto, "--baud", "921600", "--before", "default_reset",
           "--after", "hard_reset", "write_flash", f"0x{offset:X}", salida]
    print(" ".join(cmd))
    sys.exit(subprocess.call(cmd))


if __name__ == "__main__":
    main()
