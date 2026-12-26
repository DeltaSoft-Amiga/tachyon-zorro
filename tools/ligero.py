#!/usr/bin/env python3
"""The recipes of the light pages: lib/ligero_youtube.js -> lib/ligero_youtube.dash (a constant with its text, without
comments or indentation).

    python3 tools/ligero.py            # writes it
    python3 tools/ligero.py --check    # fails if it is out of date
"""

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PARES = [("ligero_youtube", "LIGERO_YOUTUBE")]


def cadena_dash(s: str) -> str:
    s = s.replace("\\", "\\\\").replace('"', '\\"').replace("#{", "#\" + \"{")
    return '"' + s + '\\n"'


def generar(nombre: str, constante: str) -> str:
    lineas = []
    for l in (ROOT / "lib" / f"{nombre}.js").read_text(encoding="utf-8").splitlines():
        l = l.strip()
        if not l or l.startswith("//"):
            continue
        # (solo ASCII, lo de fuera con \u: así el C lo compila sin pasarlo a UTF-8, sin otra copia de 230 KB en un A1200)
        if any(ord(c) > 127 for c in l):
            sys.exit(f"lib/{nombre}.js: carácter que no es ASCII fuera de un comentario (escríbelo con \\u): {l[:80]}")
        lineas.append(l)
    # (una sola constante, no sumas: el texto va en el ejecutable y llega a QuickJS tal cual, sin pedir memoria. Con
    # las 111 sumas de 4 KB, en el A1200 de 10 MB de los tests, una suma que no encontraba sitio dejaba el texto como
    # estaba, sin avisar, y QuickJS daba un SyntaxError en una línea correcta (test_maqueta_sola_flex); además cada
    # suma movía hasta 440 KB y troceaba la memoria del motor)
    texto = cadena_dash("\n".join(lineas)).replace(chr(10), chr(92) + "n")
    return (f"# Generado por tools/ligero.py desde lib/{nombre}.js: no editar a mano.\n\n"
            f"const {constante} = " + texto + "\n")


def main():
    for nombre, constante in PARES:
        texto = generar(nombre, constante)
        destino = ROOT / "lib" / f"{nombre}.dash"
        if "--check" in sys.argv:
            if not destino.exists() or destino.read_text(encoding="utf-8") != texto:
                sys.exit(f"lib/{nombre}.dash no está al día: python3 tools/ligero.py")
            continue
        destino.write_text(texto, encoding="utf-8")
        print(f"{destino.relative_to(ROOT)}: {texto.count(chr(10))} líneas")


if __name__ == "__main__":
    main()
