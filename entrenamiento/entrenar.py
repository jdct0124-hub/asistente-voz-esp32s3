#!/usr/bin/env python3
"""Entrena el modelo de Jarvis con JAX (en CPU) y lo exporta a int8 para la placa.

    python entrenar.py                          # ~2 M parametros
    python entrenar.py --tamano mini --iters 200  # prueba rapida de todo el proceso

La arquitectura es la de llama2.c (model.py de Karpathy, MIT) escrita en JAX:
RMSNorm, RoPE por pares (x[2i], x[2i+1]), atencion con cabezas KV
compartidas, FFN SwiGLU y embeddings atados al clasificador. Por eso el
fichero exportado (formato v2 de llama2.c: int8 por grupos de 64) lo lee tal
cual llm::ModelQ8 en el ESP32.

Mezcla escenas de domotica (hogar.bin) y cuentos (cuentos.bin). Las ventanas
de hogar empiezan en un BOS, como en la placa. Cada --eval iteraciones mide la
perdida y el ACIERTO EXACTO de las respuestas del bot (generadas sin azar)
sobre escenas que el modelo nunca vio.

Salida: ../models/jarvis_q8.bin, ../models/tok_hogar.bin, ckpt_<tamano>.npz
"""
import argparse
import math
import os
import random
import shutil
import struct
import sys
import time

import jax
import jax.numpy as jnp
import numpy as np
import sentencepiece as spm

AQUI = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, AQUI)

TAMANOS = {
    "mini": dict(dim=64, n_layers=2, n_heads=4, n_kv_heads=2, hidden_dim=192, max_seq_len=256),
    "normal": dict(dim=192, n_layers=4, n_heads=6, n_kv_heads=2, hidden_dim=512, max_seq_len=256),
    "grande": dict(dim=256, n_layers=5, n_heads=8, n_kv_heads=2, hidden_dim=704, max_seq_len=256),
}


# ── modelo ────────────────────────────────────────────────────────────────

def iniciar(key, c, vocab):
    """Como llama2.c: normal(0, 0.02); wo y w3 con 0.02/sqrt(2*capas)."""
    dim, hid, L = c["dim"], c["hidden_dim"], c["n_layers"]
    kv = c["n_kv_heads"] * (dim // c["n_heads"])
    std, std_res = 0.02, 0.02 / math.sqrt(2 * L)
    ks = iter(jax.random.split(key, 1 + 7 * L))
    n = lambda shape, s=std: s * jax.random.normal(next(ks), shape, jnp.float32)
    capas = [dict(att_norm=jnp.ones(dim), wq=n((dim, dim)), wk=n((kv, dim)), wv=n((kv, dim)),
                  wo=n((dim, dim), std_res), ffn_norm=jnp.ones(dim), w1=n((hid, dim)),
                  w2=n((dim, hid)), w3=n((hid, dim), std_res)) for _ in range(L)]
    return dict(tok=n((vocab, dim)), capas=capas, norm=jnp.ones(dim))


def rmsnorm(x, w):
    return w * (x * jax.lax.rsqrt(jnp.mean(x * x, axis=-1, keepdims=True) + 1e-5))


def rope_tablas(hs, T):
    freqs = 1.0 / (10000.0 ** (np.arange(0, hs, 2, dtype=np.float32) / hs))
    ang = np.outer(np.arange(T, dtype=np.float32), freqs)
    return jnp.asarray(np.cos(ang)), jnp.asarray(np.sin(ang))


def rope(x, cos, sin):
    """x: (B, T, H, hs). Rota los pares (x[2i], x[2i+1]) como run.c."""
    x0, x1 = x[..., 0::2], x[..., 1::2]
    c, s = cos[None, :, None, :], sin[None, :, None, :]
    return jnp.stack([x0 * c - x1 * s, x0 * s + x1 * c], axis=-1).reshape(x.shape)


def adelante(p, tokens, c):
    B, T = tokens.shape
    dim, H, KV = c["dim"], c["n_heads"], c["n_kv_heads"]
    hs = dim // H
    cos, sin = rope_tablas(hs, T)
    mask = jnp.tril(jnp.ones((T, T), bool))
    x = p["tok"][tokens]
    for l in p["capas"]:
        h = rmsnorm(x, l["att_norm"])
        q = (h @ l["wq"].T).reshape(B, T, H, hs)
        k = (h @ l["wk"].T).reshape(B, T, KV, hs)
        v = (h @ l["wv"].T).reshape(B, T, KV, hs)
        q, k = rope(q, cos, sin), rope(k, cos, sin)
        k, v = jnp.repeat(k, H // KV, axis=2), jnp.repeat(v, H // KV, axis=2)   # cabeza h -> kv h // (H/KV)
        att = jnp.einsum("bthd,bshd->bhts", q, k) / math.sqrt(hs)
        att = jax.nn.softmax(jnp.where(mask, att, -1e30), axis=-1)
        o = jnp.einsum("bhts,bshd->bthd", att, v).reshape(B, T, dim)
        x = x + o @ l["wo"].T
        h = rmsnorm(x, l["ffn_norm"])
        x = x + (jax.nn.silu(h @ l["w1"].T) * (h @ l["w3"].T)) @ l["w2"].T
    x = rmsnorm(x, p["norm"])
    return x @ p["tok"].T


def perdida(p, x, y, c):
    logits = adelante(p, x, c)
    logp = jax.nn.log_softmax(logits, axis=-1)
    return -jnp.mean(jnp.take_along_axis(logp, y[..., None], axis=-1))


# ── AdamW (como torch.optim.AdamW de llama2.c: decay solo en matrices) ───

def adam_iniciar(p):
    z = jax.tree_util.tree_map(jnp.zeros_like, p)
    return dict(m=z, v=jax.tree_util.tree_map(jnp.zeros_like, p), t=jnp.zeros((), jnp.int32))


def hacer_paso(c, b1=0.9, b2=0.95, wd=0.1, clip=1.0):
    @jax.jit
    def paso(p, opt, x, y, lr):
        loss, g = jax.value_and_grad(perdida)(p, x, y, c)
        norma = jnp.sqrt(sum(jnp.sum(t * t) for t in jax.tree_util.tree_leaves(g)))
        g = jax.tree_util.tree_map(lambda t: t * jnp.minimum(1.0, clip / (norma + 1e-6)), g)
        t = opt["t"] + 1
        m = jax.tree_util.tree_map(lambda m, g: b1 * m + (1 - b1) * g, opt["m"], g)
        v = jax.tree_util.tree_map(lambda v, g: b2 * v + (1 - b2) * g * g, opt["v"], g)
        bc1, bc2 = 1 - b1 ** t, 1 - b2 ** t

        def upd(w, m, v):
            w = w - lr * wd * w if w.ndim >= 2 else w
            return w - lr * (m / bc1) / (jnp.sqrt(v / bc2) + 1e-8)

        p = jax.tree_util.tree_map(upd, p, m, v)
        return p, dict(m=m, v=v, t=t), loss

    return paso


# ── datos ────────────────────────────────────────────────────────────────

class Datos:
    def __init__(self, ruta, bos, alinear):
        self.d = np.memmap(ruta, dtype=np.uint16, mode="r")
        self.inicios = np.nonzero(self.d == bos)[0] if alinear else None

    def ventana(self, r, T):
        if self.inicios is not None:
            i = min(int(self.inicios[r.randrange(len(self.inicios))]), len(self.d) - T - 1)
        else:
            i = r.randrange(len(self.d) - T - 1)
        return self.d[i:i + T + 1]


def lote(fuentes, pesos, r, B, T):
    a = np.stack([r.choices(fuentes, pesos)[0].ventana(r, T) for _ in range(B)]).astype(np.int32)
    return jnp.asarray(a[:, :-1]), jnp.asarray(a[:, 1:])


def casos_eval(sp, n, semilla):
    """Escenas nuevas: (contexto hasta <b> incluido, respuesta esperada hasta el salto)."""
    from dialogos import turnos_charla
    from domotica import escena
    from preparar_datos import Codificador
    cod = Codificador(sp)
    r = random.Random(semilla)
    casos = []
    while len(casos) < n:
        devs, turnos = escena(r, lambda rr: turnos_charla(rr, ["Érase una vez un gato que vivía en una casa."]))
        ids = cod.escena(devs, turnos)
        for i, t in enumerate(ids):
            if t == cod.B and len(casos) < n:
                j = ids.index(cod.NL, i)
                if j < 250:
                    casos.append((ids[:i + 1], ids[i + 1:j]))
    return casos, cod.NL


def acierto(p, c, casos, nl, eos, T):
    """Generacion voraz con entrada de tamano fijo (una sola compilacion)."""
    @jax.jit
    def logits_en(p, toks, pos):
        return adelante(p, toks[None, :], c)[0, pos]

    ok = 0
    for ctx, esperado in casos:
        toks = list(ctx)
        salida = []
        for _ in range(len(esperado) + 3):
            if len(toks) >= T:
                break
            buf = np.zeros(T, np.int32)
            buf[:len(toks)] = toks
            t = int(jnp.argmax(logits_en(p, jnp.asarray(buf), len(toks) - 1)))
            if t in (nl, eos):
                break
            salida.append(t)
            toks.append(t)
        ok += salida == esperado
    return ok / max(1, len(casos))


# ── exportar (formato v2 de llama2.c, como export.py version2_export) ────

def q80(w, gs):
    g = np.asarray(w, np.float32).reshape(-1, gs)
    s = np.abs(g).max(axis=1) / 127.0
    s = np.where(s == 0, 1e-12, s)
    q = np.round(g / s[:, None]).astype(np.int8)
    return q.tobytes() + s.astype(np.float32).tobytes()


def exportar(p, c, vocab, ruta, gs=64):
    capas = p["capas"]
    out = bytearray(struct.pack("I", 0x616B3432) + struct.pack("i", 2))
    out += struct.pack("7i", c["dim"], c["hidden_dim"], c["n_layers"], c["n_heads"], c["n_kv_heads"], vocab,
                       c["max_seq_len"])
    out += struct.pack("B", 1) + struct.pack("i", gs)
    out += b"\0" * (256 - len(out))
    for k in ("att_norm", "ffn_norm"):
        for l in capas:
            out += np.asarray(l[k], np.float32).tobytes()
    out += np.asarray(p["norm"], np.float32).tobytes()
    out += q80(p["tok"], gs)
    for k in ("wq", "wk", "wv", "wo", "w1", "w2", "w3"):
        for l in capas:
            out += q80(l[k], gs)
    with open(ruta, "wb") as f:
        f.write(out)
    return len(out)


def guardar_ckpt(p, it, ruta):
    plano = {f"{k}": np.asarray(v) for k, v in [("tok", p["tok"]), ("norm", p["norm"])]}
    for i, l in enumerate(p["capas"]):
        for k, v in l.items():
            plano[f"c{i}_{k}"] = np.asarray(v)
    np.savez(ruta, iter=it, **plano)


def cargar_ckpt(ruta, c):
    z = np.load(ruta)
    capas = [{k: jnp.asarray(z[f"c{i}_{k}"]) for k in ("att_norm", "wq", "wk", "wv", "wo", "ffn_norm", "w1", "w2", "w3")}
             for i in range(c["n_layers"])]
    return dict(tok=jnp.asarray(z["tok"]), capas=capas, norm=jnp.asarray(z["norm"])), int(z["iter"])


# ── bucle ────────────────────────────────────────────────────────────────

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--datos", default="C:/Users/home/llm_train_data")
    ap.add_argument("--tamano", default="normal", choices=TAMANOS)
    ap.add_argument("--iters", type=int, default=8000)
    ap.add_argument("--lote", type=int, default=16)
    ap.add_argument("--lr", type=float, default=2e-3)
    ap.add_argument("--warmup", type=int, default=200)
    ap.add_argument("--peso-hogar", type=float, default=0.9)
    ap.add_argument("--eval", type=int, default=500)
    ap.add_argument("--casos", type=int, default=120)
    ap.add_argument("--continuar", action="store_true")
    ap.add_argument("--salida", default=os.path.join(AQUI, "..", "models"))
    a = ap.parse_args()

    c = TAMANOS[a.tamano]
    T = c["max_seq_len"]
    sp = spm.SentencePieceProcessor(model_file=os.path.join(a.datos, "tok_hogar.model"))
    vocab, bos = sp.get_piece_size(), sp.bos_id()
    r = random.Random(1337)
    hogar = Datos(os.path.join(a.datos, "hogar.bin"), bos, True)
    cuentos = Datos(os.path.join(a.datos, "cuentos.bin"), bos, False)
    hogar_val = Datos(os.path.join(a.datos, "hogar_val.bin"), bos, True)
    cuentos_val = Datos(os.path.join(a.datos, "cuentos_val.bin"), bos, False)
    fuentes, pesos = [hogar, cuentos], [a.peso_hogar, 1 - a.peso_hogar]

    ckpt = os.path.join(a.datos, f"ckpt_{a.tamano}.npz")
    it0 = 0
    if a.continuar and os.path.exists(ckpt):
        p, it0 = cargar_ckpt(ckpt, c)
    else:
        p = iniciar(jax.random.PRNGKey(1337), c, vocab)
    opt = adam_iniciar(p)
    n_params = sum(int(np.prod(t.shape)) for t in jax.tree_util.tree_leaves(p))
    print(f"{jax.devices()[0]} | {a.tamano}: {n_params / 1e6:.2f} M parametros | lote {a.lote}x{T}", flush=True)

    paso = hacer_paso(c)
    val_loss = jax.jit(lambda p, x, y: perdida(p, x, y, c))
    casos, nl = casos_eval(sp, a.casos, 4242)

    def lr_en(it):
        if it < a.warmup:
            return a.lr * (it + 1) / a.warmup
        f = (it - a.warmup) / max(1, a.iters - a.warmup)
        return a.lr * (0.05 + 0.95 * 0.5 * (1 + math.cos(math.pi * min(1.0, f))))

    t0, tok_hechos = time.time(), 0
    for it in range(it0, a.iters + 1):
        if it % a.eval == 0 or it == a.iters:
            lh = np.mean([float(val_loss(p, *lote([hogar_val], [1], r, a.lote, T))) for _ in range(4)])
            lc = np.mean([float(val_loss(p, *lote([cuentos_val], [1], r, a.lote, T))) for _ in range(2)])
            acc = acierto(p, c, casos, nl, sp.eos_id(), T)
            print(f"[eval {it}] perdida hogar {lh:.3f} cuentos {lc:.3f} | acierto exacto {acc * 100:.1f}%", flush=True)
            guardar_ckpt(p, it, ckpt)
        if it == a.iters:
            break
        x, y = lote(fuentes, pesos, r, a.lote, T)
        p, opt, loss = paso(p, opt, x, y, lr_en(it))
        tok_hechos += a.lote * T
        if it % 50 == 0:
            loss = float(loss)
            dt = time.time() - t0
            print(f"it {it} perdida {loss:.3f} lr {lr_en(it):.2e} | {tok_hechos / dt / 1000:.1f} k tok/s", flush=True)
            t0, tok_hechos = time.time(), 0

    os.makedirs(a.salida, exist_ok=True)
    n = exportar(p, c, vocab, os.path.join(a.salida, "jarvis_q8.bin"))
    for f in ("tok_hogar.bin", "tok_hogar.model"):
        shutil.copy(os.path.join(a.datos, f), os.path.join(a.salida, f))
    print(f"exportado: jarvis_q8.bin {n / 1e6:.2f} MB -> {os.path.normpath(a.salida)}")


if __name__ == "__main__":
    main()
