#!/usr/bin/env python3
"""
Convierte web/index.html en web_ui.h (gzip + array PROGMEM).

  python tools/build_web.py

Por que gzip: la pagina pesa ~40 KB en texto y ~11 KB comprimida. La placa la
sirve tal cual con "Content-Encoding: gzip" (todos los navegadores lo
descomprimen), asi ocupa menos flash y carga 4x mas rapido por WiFi.
Ejecutalo cada vez que edites index.html.
"""
import gzip, os, sys

here = os.path.dirname(os.path.abspath(__file__))
src  = os.path.join(here, "..", "web", "index.html")
dst  = os.path.join(here, "..", "web_ui.h")

with open(src, "rb") as f:
    raw = f.read()
gz = gzip.compress(raw, compresslevel=9, mtime=0)

lines = []
for i in range(0, len(gz), 16):
    lines.append("  " + ",".join("0x%02x" % b for b in gz[i:i+16]) + ",")

with open(dst, "w", encoding="utf-8") as f:
    f.write("// GENERADO por tools/build_web.py a partir de web/index.html. NO EDITAR.\n")
    f.write("// Original: %d bytes  ->  gzip: %d bytes\n" % (len(raw), len(gz)))
    f.write("#pragma once\n#include <pgmspace.h>\n\n")
    f.write("const unsigned int WEB_UI_GZ_LEN = %d;\n" % len(gz))
    f.write("const unsigned char WEB_UI_GZ[] PROGMEM = {\n")
    f.write("\n".join(lines))
    f.write("\n};\n")

print("index.html %d bytes -> web_ui.h %d bytes gzip (%.0f%%)" % (len(raw), len(gz), 100.0 * len(gz) / len(raw)))
