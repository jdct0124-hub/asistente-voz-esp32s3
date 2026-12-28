#!/usr/bin/env python3
"""Comprueba que el modelo de entrenamiento (JAX) y el C++ del firmware
calculan lo mismo: misma arquitectura, mismo orden de pesos.

Crea un modelo aleatorio pequeno, lo exporta en float (v0) y en int8 (v2),
pasa la misma secuencia por JAX y por el binario `logits` (C++) y compara:
  - float: diferencia maxima < 1e-3 (solo redondeo de float32)
  - int8:  el token mas probable coincide casi siempre (hay error de cuantizar)

    python comparar_jax.py <ruta del binario logits>
"""
import os
import struct
import subprocess
import sys
import tempfile

import jax
import numpy as np

AQUI = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(AQUI, "..", "..", "entrenamiento"))
import entrenar as E  # noqa: E402


def exportar_v0(p, c, vocab, ruta):
    """Formato float 'legacy' de llama2.c (el que lee llm::Model)."""
    capas = p["capas"]
    hs = c["dim"] // c["n_heads"]
    f = lambda x: np.asarray(x, np.float32).tobytes()
    out = struct.pack("7i", c["dim"], c["hidden_dim"], c["n_layers"], c["n_heads"], c["n_kv_heads"], vocab,
                      c["max_seq_len"])
    out += f(p["tok"])
    out += b"".join(f(l["att_norm"]) for l in capas)
    for k in ("wq", "wk", "wv", "wo"):
        out += b"".join(f(l[k]) for l in capas)
    out += b"".join(f(l["ffn_norm"]) for l in capas)
    for k in ("w1", "w2", "w3"):
        out += b"".join(f(l[k]) for l in capas)
    out += f(p["norm"])
    out += np.zeros(c["max_seq_len"] * hs, np.float32).tobytes()   # freq_cis antiguos
    open(ruta, "wb").write(out)


def main():
    exe = sys.argv[1]
    c = dict(dim=64, n_layers=2, n_heads=4, n_kv_heads=2, hidden_dim=128, max_seq_len=32)
    vocab = 96
    p = E.iniciar(jax.random.PRNGKey(7), c, vocab)
    # pesos mas grandes que los del inicio para que los errores se noten
    p = jax.tree_util.tree_map(lambda t: t * 5 if t.ndim == 2 else t + 0.3 * np.sin(np.arange(t.shape[0])), p)
    toks = [1, 5, 17, 3, 90, 44, 44, 2, 63, 8, 11, 70]
    ref = np.asarray(E.adelante(p, np.array([toks], np.int32), c))[0]
    d = tempfile.mkdtemp()
    v0, q8 = os.path.join(d, "m_v0.bin"), os.path.join(d, "m_q8.bin")
    exportar_v0(p, c, vocab, v0)
    E.exportar(p, c, vocab, q8, gs=32)
    fallos = 0
    for ruta, modo in ((v0, "v0"), (q8, "q8")):
        out = subprocess.run([exe, ruta, modo] + [str(t) for t in toks], capture_output=True, text=True)
        cpp = np.array([[float(x) for x in l.split()] for l in out.stdout.strip().splitlines()])
        if cpp.shape != ref.shape:
            print(f"{modo}: FALLO forma {cpp.shape} vs {ref.shape} (rc={out.returncode})")
            fallos += 1
            continue
        dif = np.abs(cpp - ref).max()
        top = (cpp.argmax(1) == ref.argmax(1)).mean()
        ok = dif < 1e-3 if modo == "v0" else top >= 0.8
        print(f"{modo}: dif max {dif:.2e}, mismo token mas probable {top * 100:.0f}% -> {'OK' if ok else 'FALLO'}")
        fallos += not ok
    sys.exit(1 if fallos else 0)


if __name__ == "__main__":
    main()
