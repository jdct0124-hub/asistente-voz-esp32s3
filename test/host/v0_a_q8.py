#!/usr/bin/env python3
"""Convierte un checkpoint float de llama2.c (formato v0, p. ej. stories260K.bin)
al formato int8 v2 (el de runq.c y export.py version2_export), con numpy.

Solo para las pruebas: da un modelo Q8 real con el que comparar ModelQ8
contra runq.c sin necesitar PyTorch.

    python v0_a_q8.py stories260K.bin stories260K_q8.bin [gs]
"""
import struct
import sys

import numpy as np


def main():
    src, dst = sys.argv[1], sys.argv[2]
    gs = int(sys.argv[3]) if len(sys.argv) > 3 else 4
    raw = open(src, "rb").read()
    dim, hid, L, nh, nkv, vocab, seq = struct.unpack("7i", raw[:28])
    shared = vocab > 0
    vocab = abs(vocab)
    w = np.frombuffer(raw[28:], dtype=np.float32)
    hs = dim // nh
    kv = nkv * hs
    o = 0

    def take(*shape):
        nonlocal o
        n = int(np.prod(shape))
        t = w[o:o + n].reshape(shape)
        o += n
        return t

    tok = take(vocab, dim)
    rms_att = take(L, dim)
    wq, wk, wv, wo = take(L, dim, dim), take(L, kv, dim), take(L, kv, dim), take(L, dim, dim)
    rms_ffn = take(L, dim)
    w1, w2, w3 = take(L, hid, dim), take(L, dim, hid), take(L, hid, dim)
    rms_final = take(dim)
    take(seq * hs)                      # freq_cis antiguos
    wcls = tok if shared else take(vocab, dim)

    def q80(t):
        g = t.astype(np.float32).reshape(-1, gs)
        s = np.abs(g).max(axis=1) / 127.0
        q = np.round(g / s[:, None]).astype(np.int8)
        return q.tobytes() + s.astype(np.float32).tobytes()

    out = bytearray()
    out += struct.pack("I", 0x616B3432) + struct.pack("i", 2)
    out += struct.pack("7i", dim, hid, L, nh, nkv, vocab, seq)
    out += struct.pack("B", int(shared)) + struct.pack("i", gs)
    out += b"\0" * (256 - len(out))
    out += rms_att.tobytes() + rms_ffn.tobytes() + rms_final.tobytes()
    out += q80(tok)
    for t in (wq, wk, wv, wo, w1, w2, w3):
        for l in range(L):
            out += q80(t[l])
    if not shared:
        out += q80(wcls)
    open(dst, "wb").write(out)
    print(f"{dst}: {len(out)} bytes, gs={gs}")


if __name__ == "__main__":
    main()
