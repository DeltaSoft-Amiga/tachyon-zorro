#!/usr/bin/env python3
"""tools/mira_cero.py FICHERO.o|LIB.a... : busca un fallo del gcc del Amiga (6.5, con -fbbb). A veces pone a cero un registro de
direcciones y en el mismo tramo lee o escribe con él, o sea, en la dirección 8 o cerca: no avisa y el resultado sale mal.
Sale con 1 si encuentra alguno. Los accesos con reubicación son tablas de dirección fija y no cuentan. Lo llama
tools/build_pegamento.sh. En libqjs.a da falsas alarmas en ryu.o y libunicode.o: son sus tablas, que van entre el código."""
import os
import re
import subprocess
import sys

OBJDUMP = os.environ.get("OBJDUMP", "/opt/amiga/bin/m68k-amigaos-objdump")
# (en _js_array_buffer_transfer, de QuickJS, ese camino es el de un objeto de otra clase, que ya se ha mirado antes)
SABIDOS = {"_js_array_buffer_transfer"}


def mira(donde, funcion, lineas, destinos):
    cero, malos = {}, 0
    for sitio, orden, reubicada in lineas:
        if sitio in destinos:
            cero = {}
        nombre, _, partes = orden.partition(" ")
        m = re.match(r"subal (a[0-5]),\1$", orden) or re.match(r"(?:moveal|moveaw) #0,(a[0-5])$", orden)
        if m:
            cero[m[1]] = sitio
            continue
        for r in list(cero):
            if re.search(r"\b" + r + "@", orden) and not nombre.startswith(("lea", "pea")):
                if not reubicada and funcion not in SABIDOS:
                    print(f"{donde} {funcion} {sitio:x}: {r}, a cero desde {cero[r]:x}: {orden}")
                    malos += 1
                del cero[r]
            elif (partes.split(",")[-1] == r or nombre.startswith("movem") and r in partes
                  or nombre in ("jsr", "bsrl", "bsrw", "bsrs") and r in ("a0", "a1")):
                del cero[r]
        if nombre.startswith(("bra", "jmp", "rts")):
            cero = {}
    return malos


def fichero(f):
    p = subprocess.Popen([OBJDUMP, "-dr", "--no-show-raw-insn", f], stdout=subprocess.PIPE, text=True, errors="replace")
    donde = funcion = os.path.basename(f)
    lineas, destinos, malos = [], set(), 0
    for linea in p.stdout:
        if m := re.match(r"^(\S+\.o):", linea):
            donde = m[1]
        elif m := re.match(r"^[0-9a-f]+ <(.+)>:", linea):
            malos += mira(donde, funcion, lineas, destinos)
            funcion, lineas, destinos = m[1], [], set()
        elif re.match(r"^\s+[0-9a-f]+: RELOC", linea):
            if lineas:
                lineas[-1][2] = True
        elif m := re.match(r"^\s*([0-9a-f]+):\s+(.*)$", linea):
            orden = re.sub(r"\s+", " ", m[2].strip()).replace("%", "")
            lineas.append([int(m[1], 16), orden, False])
            if x := re.match(r"(?:b|j|db|fb)\w+ .*?([0-9a-f]+) <", orden):
                destinos.add(int(x[1], 16))
    malos += mira(donde, funcion, lineas, destinos)
    if p.wait():
        sys.exit(f"mira_cero.py: {OBJDUMP} no puede con {f}")
    return malos


if __name__ == "__main__":
    n = sum(fichero(f) for f in sys.argv[1:])
    if n:
        sys.exit(f"mira_cero.py: {n} accesos con un registro a cero (fallo del compilador): cambia ese C para que no le pase")
