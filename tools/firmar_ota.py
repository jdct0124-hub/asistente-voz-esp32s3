#!/usr/bin/env python3
"""Firma un firmware para la OTA (paquete .avota) y gestiona las claves.

    python tools/firmar_ota.py claves
        Crea el par de claves ECDSA P-256 si no existe y escribe la publica en
        src/ota/ClavePublica.h. La PRIVADA queda FUERA del repositorio:
            %USERPROFILE%/.asistente-ota/clave_privada.pem   (o $ASISTENTE_OTA_CLAVE)
        Guardala como guardarias la llave de casa: quien la tenga puede
        instalar firmware en todas las placas.

    python tools/firmar_ota.py firmar build/firmware.bin --perfil voz|llm [--version 5.0.1]
        Escribe firmware-<version>-<perfil>.avota junto al .bin. La version se
        lee de config.h si no se da.

Formato (ver src/ota/Paquete.h): "AVOTA1\\0\\0" | u32 bytes | u32 perfil |
version[16] | firma r||s (64) | firmware.
"""
import argparse
import hashlib
import os
import re
import struct
import sys

from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.hazmat.primitives.asymmetric.utils import Prehashed, decode_dss_signature

RAIZ = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
CLAVE = os.environ.get("ASISTENTE_OTA_CLAVE") or os.path.join(os.path.expanduser("~"), ".asistente-ota",
                                                              "clave_privada.pem")
CABECERA_H = os.path.join(RAIZ, "src", "ota", "ClavePublica.h")


def escribir_publica(priv):
    pem = priv.public_key().public_bytes(serialization.Encoding.PEM,
                                         serialization.PublicFormat.SubjectPublicKeyInfo).decode()
    lineas = "\n".join(f'    "{l}\\n"' for l in pem.strip().splitlines())
    with open(CABECERA_H, "w", encoding="utf-8", newline="\n") as f:
        f.write("/*\n * ClavePublica.h — GENERADO por tools/firmar_ota.py claves. NO EDITAR.\n"
                " * Clave publica ECDSA P-256 que comprueba las actualizaciones (.avota).\n"
                " * Es publica: puede ir al repositorio. La privada nunca.\n */\n"
                "#pragma once\n\nstatic const char kClavePublicaPem[] =\n" + lineas + ";\n")
    print(f"clave publica -> {os.path.relpath(CABECERA_H, RAIZ)}")


def claves(_):
    if os.path.exists(CLAVE):
        priv = serialization.load_pem_private_key(open(CLAVE, "rb").read(), password=None)
        print(f"ya existe la clave privada: {CLAVE}")
    else:
        os.makedirs(os.path.dirname(CLAVE), exist_ok=True)
        priv = ec.generate_private_key(ec.SECP256R1())
        with open(CLAVE, "wb") as f:
            f.write(priv.private_bytes(serialization.Encoding.PEM, serialization.PrivateFormat.PKCS8,
                                       serialization.NoEncryption()))
        print(f"clave privada NUEVA: {CLAVE}  (fuera del repositorio; haz copia segura)")
    escribir_publica(priv)


def version_de_config():
    m = re.search(r'#define\s+FW_VERSION\s+"([0-9.]+)"', open(os.path.join(RAIZ, "config.h"), encoding="utf-8").read())
    return m.group(1) if m else sys.exit("no encuentro FW_VERSION en config.h")


def firmar(a):
    if not os.path.exists(CLAVE):
        sys.exit(f"no hay clave privada en {CLAVE}: ejecuta primero 'firmar_ota.py claves'")
    priv = serialization.load_pem_private_key(open(CLAVE, "rb").read(), password=None)
    fw = open(a.bin, "rb").read()
    if not fw or fw[0] != 0xE9:
        sys.exit("no parece una imagen de ESP32 (el primer byte no es 0xE9)")
    version = a.version or version_de_config()
    if len(version.encode()) > 15:
        sys.exit("version demasiado larga")
    digest = hashlib.sha256(fw).digest()
    r, s = decode_dss_signature(priv.sign(digest, ec.ECDSA(Prehashed(hashes.SHA256()))))
    firma = r.to_bytes(32, "big") + s.to_bytes(32, "big")
    perfil = 1 if a.perfil == "llm" else 0
    cab = b"AVOTA1\0\0" + struct.pack("<II", len(fw), perfil) + version.encode().ljust(16, b"\0") + firma
    assert len(cab) == 96
    salida = os.path.join(os.path.dirname(os.path.abspath(a.bin)), f"firmware-{version}-{a.perfil}.avota")
    with open(salida, "wb") as f:
        f.write(cab + fw)
    print(f"{salida}: v{version} {a.perfil}, {len(fw)} bytes, sha256 {digest.hex()[:16]}...")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)
    sub.add_parser("claves").set_defaults(fn=claves)
    f = sub.add_parser("firmar")
    f.add_argument("bin")
    f.add_argument("--perfil", choices=["voz", "llm"], required=True)
    f.add_argument("--version")
    f.set_defaults(fn=firmar)
    a = p.parse_args()
    a.fn(a)


if __name__ == "__main__":
    main()
