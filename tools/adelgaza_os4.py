#!/usr/bin/env python3
"""Quita de un ejecutable de AmigaOS 4 las recolocaciones que no hacen falta: las de los saltos (R_PPC_REL24 y REL14) a un sitio
de la misma sección. El enlazador las deja todas (-q), y elf.library mueve cada sección entera, así que esos saltos ya están bien;
el enlazador de MorphOS no las deja. En Tachyon son la mitad de .rela.text, 2 MB.

    tools/adelgaza_os4.py EJECUTABLE        (lo cambia en su sitio)

Hace falta para actualizarse desde la 0.17.0 o antes: miran el programa bajado como un solo texto, y un texto de Dash no pasa
de 16 MB (lib/actualizar.dash)."""
import struct
import sys

SHT_RELA = 4
SALTOS = (10, 11)      # R_PPC_REL24, R_PPC_REL14


def adelgazar(d):
    assert d[:7] == b"\x7fELF\x01\x02\x01" and struct.unpack(">H", d[18:20])[0] == 20, "no es un ELF de PowerPC"
    shoff = struct.unpack(">I", d[32:36])[0]
    n = struct.unpack(">H", d[48:50])[0]
    assert struct.unpack(">H", d[46:48])[0] == 40
    # (nombre, tipo, opciones, dirección, desplazamiento, tamaño, enlace, info, alineación, tamaño de entrada)
    s = [list(struct.unpack_from(">10I", d, shoff + 40 * i)) for i in range(n)]
    # lo que carga el sistema (los segmentos) no se mueve: solo encoge lo de detrás
    phoff, phn = struct.unpack(">I", d[28:32])[0], struct.unpack(">H", d[44:46])[0]
    fin = max((o + t for o, t in (struct.unpack_from(">I", d, phoff + 32 * i + 4) + struct.unpack_from(">I", d, phoff + 32 * i + 16)
                                  for i in range(phn))), default=0)
    fuera = 0
    cuerpos = {}
    for i, x in enumerate(s):
        if x[1] != SHT_RELA or x[4] < fin:
            continue
        simbolos = s[x[6]][4]
        queda = bytearray()
        for k in range(x[4], x[4] + x[5], 12):
            info = struct.unpack_from(">I", d, k + 4)[0]
            if info & 255 in SALTOS and struct.unpack_from(">H", d, simbolos + 16 * (info >> 8) + 14)[0] == x[7]:
                fuera += 1
            else:
                queda += d[k:k + 12]
        cuerpos[i] = bytes(queda)
    # las secciones de detrás de los segmentos, seguidas y en su orden
    r = bytearray(d[:fin])
    for i in sorted((i for i, x in enumerate(s) if x[4] >= fin and x[1] not in (0, 8)), key=lambda i: s[i][4]):
        x = s[i]
        while len(r) % max(x[8], 1):
            r.append(0)
        cuerpo = cuerpos.get(i, d[x[4]:x[4] + x[5]])
        x[4], x[5] = len(r), len(cuerpo)
        r += cuerpo
    while len(r) % 4:
        r.append(0)
    struct.pack_into(">I", r, 32, len(r))
    for x in s:
        r += struct.pack(">10I", *x)
    return bytes(r), fuera


if __name__ == "__main__":
    antes = open(sys.argv[1], "rb").read()
    despues, fuera = adelgazar(antes)
    open(sys.argv[1], "wb").write(despues)
    print(f"{sys.argv[1]}: {len(antes)} -> {len(despues)} bytes, {fuera} recolocaciones menos")
