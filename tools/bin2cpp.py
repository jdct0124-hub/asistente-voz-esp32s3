#!/usr/bin/env python3
"""Genera src/llm/ModelData.cpp con el modelo y el tokenizador embebidos.

    python tools/bin2cpp.py models/stories260K.bin models/tok512.bin

Se embeben en flash como arrays de uint32 (11 caracteres por cada 4 bytes:
el .cpp ocupa la mitad que con bytes sueltos y compila antes). Al arrancar,
el firmware copia los pesos a PSRAM alineados a 16 B para ESP-DSP.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "src", "llm", "ModelData.cpp")


def words(data: bytes) -> str:
    data += b"\0" * (-len(data) % 4)
    vals = [int.from_bytes(data[i:i + 4], "little") for i in range(0, len(data), 4)]
    lines = []
    for i in range(0, len(vals), 12):
        lines.append(",".join("0x%08X" % v for v in vals[i:i + 12]))
    return ",\n".join(lines)


def main() -> None:
    model_path, tok_path = sys.argv[1], sys.argv[2]
    model = open(model_path, "rb").read()
    tok = open(tok_path, "rb").read()
    name = os.path.splitext(os.path.basename(model_path))[0]
    with open(OUT, "w", newline="\n") as f:
        f.write("/* Generado por tools/bin2cpp.py: no editar a mano. */\n")
        f.write('#include "ModelData.h"\n\n')
        f.write("namespace {\n")
        f.write("alignas(16) const uint32_t kModelWords[] = {\n%s};\n" % words(model))
        f.write("alignas(16) const uint32_t kTokWords[] = {\n%s};\n" % words(tok))
        f.write("}  // namespace\n\n")
        f.write('const char* const kModelName = "%s";\n' % name)
        f.write("const uint8_t* const kModelData = reinterpret_cast<const uint8_t*>(kModelWords);\n")
        f.write("const size_t kModelSize = %d;\n" % len(model))
        f.write("const uint8_t* const kTokenizerData = reinterpret_cast<const uint8_t*>(kTokWords);\n")
        f.write("const size_t kTokenizerSize = %d;\n" % len(tok))
    print("%s: modelo %d B, tokenizador %d B -> %s" % (name, len(model), len(tok), os.path.normpath(OUT)))


if __name__ == "__main__":
    main()
