#!/usr/bin/env python3
"""Los textos del paquete de PowerPC, de los del Amiga de 68000: LEEME y README con lo que necesita cada sistema
(paquete/necesita_ppc.txt), el manifiesto con su procesador, y el guion del Installer, que mira otras cosas.

    python3 tools/textos_ppc.py aos4|mos cajón        (cajón: donde tools/paquete.sh está haciendo el paquete)"""
import re
import sys
from pathlib import Path

RAIZ = Path(__file__).resolve().parent.parent
NOMBRE = {"aos4": "AmigaOS 4.1 (PowerPC)", "mos": "MorphOS (PowerPC)"}
READMES = {"aos4": {"Architecture": "ppc-amigaos >= 4.1", "Requires": "AmigaOS 4.1, TCP/IP, amisslmaster.library 6.2"},
           "mos": {"Architecture": "ppc-morphos >= 3.20", "Requires": "MorphOS 3.20, TCP/IP"}}
# El guion del Installer: su #ppc, y el nombre de su paquete
INSTALAR = {"aos4": ("1", "tachyon-os4.lha"), "mos": ("2", "tachyon-mos.lha")}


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
        if sis == "mos":        # (allí el HTTPS lo pone el OpenSSL del sistema)
            t = cambia(t, r"HTTPS \(AmiSSL\)", "HTTPS (OpenSSL)", f)
        t = cambia(t, re.escape(ini) + ".*?" + "(?=" + re.escape(fin) + ")", ini + trozos[f"{idioma} {sis}"].strip("\n") + "\n\n", f)
        (caj / f).write_text(t, encoding="latin-1")
    t = (caj / "Tachyon.readme").read_text(encoding="utf-8")
    for clave, valor in READMES[sis].items():
        t = cambia(t, rf"^{clave}:( +)[^\n]*$", f"{clave}:".ljust(14) + valor, "Tachyon.readme")
    t = cambia(t, "the classic Amiga", NOMBRE[sis], "Tachyon.readme")
    (caj / "Tachyon.readme").write_text(t, encoding="utf-8")
    t = (caj / "Instalar").read_text(encoding="latin-1")
    ppc, paquete = INSTALAR[sis]
    t = cambia(t, r"^\(set #ppc 0\)$", f"(set #ppc {ppc})", "Instalar").replace("tachyon.lha", paquete)
    if sis == "mos":        # (el saludo, que dice para qué sistema es, en todos los idiomas)
        t, n = re.subn(r'(?m)^ +"[^"]*Dash[^"]*"\)*$', lambda m: m[0].replace("AmigaOS", "MorphOS"), t)
        if n != 11:
            sys.exit(f"textos_ppc.py: el saludo de Instalar ha cambiado ({n})")
        # (su Installer da el cajón con la barra del final, y el icono del cajón se quedaba sin copiar)
        origen = "(set #origen (pathonly @icon))"
        t = cambia(t, "^" + re.escape(origen) + "$", origen + """
(if (= (substr #origen (- (strlen #origen) 1)) "/")
    (set #origen (substr #origen 0 (- (strlen #origen) 1))))""", "Instalar")
    (caj / "Instalar").write_text(t, encoding="latin-1")


if __name__ == "__main__":
    main()
