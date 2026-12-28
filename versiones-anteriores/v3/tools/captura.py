#!/usr/bin/env python3
"""Captura la pantalla de la placa por serie y la guarda en PNG.

    python tools/captura.py COM16 pantalla.png ["/toque 150 225" ...]

Envia cada orden extra (p. ej. toques simulados) antes de capturar, con una
pausa para que la UI redibuje. Necesita pyserial (pip install pyserial).
"""
import base64
import struct
import sys
import time
import zlib

import serial


def png(path, w, h, rgb):
    def chunk(tag, data):
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    raw = b"".join(b"\0" + rgb[y * w * 3:(y + 1) * w * 3] for y in range(h))
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)))
        f.write(chunk(b"IDAT", zlib.compress(raw, 9)))
        f.write(chunk(b"IEND", b""))


def main():
    port, out = sys.argv[1], sys.argv[2]
    s = serial.Serial()
    s.port, s.baudrate, s.timeout = port, 115200, 1
    s.dtr = s.rts = False   # fijar ANTES de abrir: si no, abrir el puerto reinicia el ESP32
    s.open()
    s.reset_input_buffer()
    for cmd in sys.argv[3:]:
        s.write((cmd + "\n").encode())
        time.sleep(0.6)
    s.reset_input_buffer()
    s.write(b"/captura\n")
    line = b""
    while not line.startswith(b"CAPTURA"):
        line = s.readline()
        if not line:
            sys.exit("la placa no contesta a /captura")
    w, h = map(int, line.split()[1:3])
    rgb = bytearray()
    for _ in range(h):
        row = base64.b64decode(s.readline().strip())
        for i in range(0, len(row), 2):
            v = row[i] | row[i + 1] << 8
            rgb += bytes(((v >> 11) << 3, ((v >> 5) & 63) << 2, (v & 31) << 3))
    png(out, w, h, bytes(rgb))
    print("guardada", out)


if __name__ == "__main__":
    main()
