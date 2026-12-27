#!/usr/bin/env python3
"""lib/sufijos_lista.dash, de la lista de sufijos públicos (publicsuffix.org, Mozilla Public License 2.0): los dominios
bajo los que cualquiera registra el suyo (com.es, github.io), para que una web no ponga cookies a las de los demás.

    tools/sufijos.py public_suffix_list.dat

La lista va dada la vuelta, para mirar poco. Por cada dominio de primer nivel, lo que cuelga de él: " com nom org gob
edu ". "*" vale por cualquiera, "!x" quita a x de ese "*", y "x." dice que de x cuelga algo más: eso va aparte, una
línea por dominio (casi nunca hace falta). Los de un solo nombre (es, com) no van: lo son todos. Los que llevan letras de
fuera del inglés, como van por la red (xn--)."""
import sys
from collections import defaultdict
from datetime import date
from pathlib import Path

origen = Path(sys.argv[1])
hijos = defaultdict(set)
for l in origen.read_text(encoding="utf-8").splitlines():
    l = l.strip().lower()
    if not l or l.startswith("//"):
        continue
    quita = "!" if l.startswith("!") else ""
    p = [x if x.isascii() else "xn--" + x.encode("punycode").decode() for x in l.lstrip("!").split(".")]
    if len(p) > 1:
        hijos[".".join(p[1:])].add(quita + p[0])
        for i in range(1, len(p) - 1):
            hijos[".".join(p[i + 1:])].add(p[i] + ".")

primeros = defaultdict(list)
hondos = defaultdict(list)
for padre in sorted(hijos):
    linea = " " + " ".join(sorted(hijos[padre])) + " "
    if "." in padre:
        hondos[padre.split(".")[-1]].append(padre + linea)
    else:
        primeros[padre].append(linea)


def funcion(nombre, que, textos):
    letras = defaultdict(list)
    for tld in sorted(textos):
        letras[tld[0]].append(tld)
    s = f"\n# {que}\nfunc {nombre}(tld: String) -> String\n    letra = tld[:1]\n"
    for i, letra in enumerate(sorted(letras)):
        s += f"    {'elif' if i else 'if'} letra == \"{letra}\"\n"
        for j, tld in enumerate(letras[letra]):
            s += f"        {'elif' if j else 'if'} tld == \"{tld}\"\n            return \"{textos[tld]}\"\n"
        s += "        end\n"
    return s + "    end\n    return \"\"\nend\n"


s = f"""# Hecho por tools/sufijos.py: no se toca a mano. La lista de sufijos públicos ({date.fromtimestamp(origen.stat().st_mtime)}), dada la vuelta.
#
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. The list: https://publicsuffix.org/list/
"""
s += funcion("sufijos_lista", "Lo que cuelga de ese dominio de primer nivel: \" com nom org gob edu \"",
             {k: v[0] for k, v in primeros.items()})
s += funcion("sufijos_hondos", "Lo que cuelga de los de debajo, una línea por dominio, entre saltos de línea",
             {k: "\\n" + "\\n".join(v) + "\\n" for k, v in hondos.items()})
destino = Path(__file__).resolve().parent.parent / "lib" / "sufijos_lista.dash"
destino.write_text(s, encoding="utf-8")
print(f"{destino}: {len(s)} bytes, {len(primeros)} de primer nivel, el más largo {max(len(v[0]) for v in primeros.values())}")
