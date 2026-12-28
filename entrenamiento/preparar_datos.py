#!/usr/bin/env python3
"""Prepara los datos de entrenamiento del asistente "Jarvis".

  1. Cuentos en espanol (tinystories_spanish, ~6000 bajados como JSON): dan
     algo de soltura con el idioma y los cuentos que cuenta Jarvis.
  2. Escenas de domotica + charla sinteticas (domotica.py, dialogos.py).
  3. Tokenizador SentencePiece BPE de 2048 piezas, con 5 piezas especiales:
        <d> dispositivos   <e> encendidos   <u> usuario   <b> bot   <c> orden
  4. Exporta el tokenizador al formato .bin de llama2.c (el que lee el firmware).
  5. Tokeniza a uint16: cuentos.bin, hogar.bin (+ _val).

Secuencia de una escena (exactamente la que construye el firmware):
    BOS <d> ▁Lampara:tira, ... \\n
        <e> ▁nada \\n <u> ▁enciende ▁la ▁lámpara \\n <b> <c> ▁enciende ▁Lampara \\n
        <e> ▁Lampara \\n <u> ... \\n <b> ▁¡De ▁nada! \\n
    EOS

    python preparar_datos.py --datos C:/Users/home/llm_train_data
"""
import argparse
import json
import os
import random
import struct

import numpy as np
import sentencepiece as spm

from dialogos import cuentos_cortos, turnos_charla
from domotica import escena

VOCAB = 2048
ESPECIALES = ["<d>", "<e>", "<u>", "<b>", "<c>"]


def leer_cuentos(ruta):
    """cuentos_es.jsonl: un cuento (texto JSON) por linea, de tinystories_spanish."""
    with open(ruta, encoding="utf-8") as f:
        return [t.strip() for t in (json.loads(l) for l in f if l.strip()) if t and t.strip()]


def entrenar_tokenizador(cuentos, escenas, prefijo):
    muestra = prefijo + "_muestra.txt"
    r = random.Random(0)
    with open(muestra, "w", encoding="utf-8") as f:
        for t in r.sample(cuentos, min(50000, len(cuentos))):
            f.write(t.replace("\n", " ") + "\n")
        for devs, turnos in escenas[:80000]:
            f.write(devs + "\n")
            for e, u, b in turnos:
                f.write(e + "\n" + u + "\n" + b.replace("<c> ", "") + "\n")
    spm.SentencePieceTrainer.train(
        input=muestra, model_prefix=prefijo, model_type="bpe", vocab_size=VOCAB,
        self_test_sample_size=0, input_format="text", character_coverage=1.0, num_threads=os.cpu_count(),
        split_digits=True, allow_whitespace_only_pieces=True, byte_fallback=True, unk_surface=r" \342\201\207 ",
        normalization_rule_name="identity", remove_extra_whitespaces=False, max_sentence_length=8192,
        user_defined_symbols=ESPECIALES, bos_id=1, eos_id=2, unk_id=0, pad_id=-1)
    os.remove(muestra)
    return spm.SentencePieceProcessor(model_file=prefijo + ".model")


def exportar_tokenizador(sp, ruta):
    """Formato de llama2.c (tokenizer.py): max_len, y por pieza: score, len, bytes."""
    tokens, scores = [], []
    for i in range(sp.get_piece_size()):
        t = sp.id_to_piece(i)
        if i == sp.bos_id():
            t = "\n<s>\n"
        elif i == sp.eos_id():
            t = "\n</s>\n"
        tokens.append(t.replace("\u2581", " ").encode("utf-8"))
        scores.append(sp.get_score(i))
    with open(ruta, "wb") as f:
        f.write(struct.pack("I", max(len(t) for t in tokens)))
        for b, s in zip(tokens, scores):
            f.write(struct.pack("fI", s, len(b)))
            f.write(b)


class Codificador:
    def __init__(self, sp):
        self.sp = sp
        self.D, self.E, self.U, self.B, self.C = (sp.piece_to_id(x) for x in ESPECIALES)
        self.NL = sp.piece_to_id("<0x0A>")

    def escena(self, devs, turnos):
        sp = self.sp
        ids = [sp.bos_id(), self.D] + sp.encode(devs) + [self.NL]
        for e, u, b in turnos:
            ids += [self.E] + sp.encode(e) + [self.NL] + [self.U] + sp.encode(u) + [self.NL] + [self.B]
            if b.startswith("<c> "):
                ids += [self.C] + sp.encode(b[4:])
            else:
                ids += sp.encode(b)
            ids.append(self.NL)
        ids.append(sp.eos_id())
        return ids


def guardar(ids, ruta):
    a = np.array(ids, dtype=np.uint16)
    a.tofile(ruta)
    print(f"  {os.path.basename(ruta)}: {len(a) / 1e6:.1f} M tokens")


def generar_escenas(n, semilla, cortos):
    r = random.Random(semilla)
    charla = lambda rr: turnos_charla(rr, cortos)
    return [escena(r, charla) for _ in range(n)]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--datos", default="C:/Users/home/llm_train_data")
    ap.add_argument("--escenas", type=int, default=600000)
    a = ap.parse_args()

    print("cuentos:")
    todos = leer_cuentos(os.path.join(a.datos, "cuentos_es.jsonl"))
    cuentos, val = todos[600:], todos[:600]   # los de validacion tambien los cuenta Jarvis
    cortos = cuentos_cortos(val, random.Random(1))
    print(f"  {len(cuentos)} de entrenamiento, {len(val)} de validacion, {len(cortos)} cortos para Jarvis")

    print("escenas de domotica...")
    escenas = generar_escenas(a.escenas, 1234, cortos)
    escenas_val = generar_escenas(4000, 987654, cortos)

    print("tokenizador...")
    prefijo = os.path.join(a.datos, "tok_hogar")
    sp = entrenar_tokenizador(cuentos, escenas, prefijo)
    exportar_tokenizador(sp, os.path.join(a.datos, "tok_hogar.bin"))
    cod = Codificador(sp)
    print(f"  especiales: d={cod.D} e={cod.E} u={cod.U} b={cod.B} c={cod.C} salto={cod.NL}")
    print("  ejemplo:", [sp.id_to_piece(i) for i in cod.escena(*escenas[0])][:60])

    print("tokenizando...")
    ids = []
    for i in range(0, len(cuentos), 20000):
        for enc in sp.encode(cuentos[i:i + 20000]):
            ids.append(sp.bos_id())
            ids.extend(enc)
    guardar(ids, os.path.join(a.datos, "cuentos.bin"))
    ids = []
    for enc in sp.encode(val):
        ids.append(sp.bos_id())
        ids.extend(enc)
    guardar(ids, os.path.join(a.datos, "cuentos_val.bin"))
    for nombre, lote in (("hogar.bin", escenas), ("hogar_val.bin", escenas_val)):
        ids = []
        for devs, turnos in lote:
            ids += cod.escena(devs, turnos)
        guardar(ids, os.path.join(a.datos, nombre))


if __name__ == "__main__":
    main()
