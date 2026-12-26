#!/usr/bin/env python3
"""Los textos del paquete de PowerPC, de los del Amiga de 68000: LEEME y README con lo que necesita cada sistema
(paquete/necesita_ppc.txt), el manifiesto con su procesador, y el guion del Installer, que mira otras cosas.

    python3 tools/textos_ppc.py aos4 cajón        (cajón: donde tools/paquete.sh está haciendo el paquete)"""
import re
import sys
from pathlib import Path

RAIZ = Path(__file__).resolve().parent.parent
NOMBRE = {"aos4": "AmigaOS 4.1 (PowerPC)"}
READMES = {"aos4": {"Architecture": "ppc-amigaos >= 4.1", "Requires": "AmigaOS 4.1, TCP/IP, amisslmaster.library 6.2"}}


def cambia(texto, patron, nuevo, donde):
    r, n = re.subn(patron, lambda m: nuevo, texto, count=1, flags=re.S | re.M)
    if n != 1:
        sys.exit(f"textos_ppc.py: no encuentro lo que hay que cambiar en {donde}: {patron}")
    return r


def main():
    sis, caj = sys.argv[1], Path(sys.argv[2])
    trozos = dict(re.findall(r"^\[(\w+ \w+)\]\n(.*?)(?=^\[|\Z)", (RAIZ / "paquete/necesita_ppc.txt").read_text(encoding="utf-8"), re.S | re.M))
    for f, idioma, ini, fin in (("LEEME", "es", "Necesita\n--------\n", "Instalar\n--------\n"),
                                ("README", "en", "What it needs\n-------------\n", "Installing\n----------\n")):
        t = (RAIZ / "paquete" / f).read_text(encoding="utf-8")
        t = cambia(t, r"AmigaOS 3\.x", NOMBRE[sis], f)
        t = cambia(t, re.escape(ini) + ".*?" + "(?=" + re.escape(fin) + ")", ini + trozos[f"{idioma} {sis}"].strip("\n") + "\n\n", f)
        (caj / f).write_text(t, encoding="latin-1")
    t = (caj / "Tachyon.readme").read_text(encoding="utf-8")
    for clave, valor in READMES[sis].items():
        t = cambia(t, rf"^{clave}:( +)[^\n]*$", f"{clave}:".ljust(14) + valor, "Tachyon.readme")
    t = cambia(t, "the classic Amiga", NOMBRE[sis], "Tachyon.readme")
    (caj / "Tachyon.readme").write_text(t, encoding="utf-8")
    t = (caj / "Instalar").read_text(encoding="latin-1")
    (caj / "Instalar").write_text(cambia(t, r"^\(set #ppc 0\)$", "(set #ppc 1)", "Instalar"), encoding="latin-1")


if __name__ == "__main__":
    main()
