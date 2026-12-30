#!/usr/bin/env python3
"""Makes third_party/signos/TachyonSignos.ttf: the pictures (check marks, stars, snowflakes, phones...) that the Liberation
fonts lack, taken from DejaVu Sans. Same units, ascent and descent as Liberation Sans, so a line does not change its
height; no hinting. Prints the code pages for lib/letras.dash (_LETRAS_DIBUJOS, _LETRAS_FLECHAS and _LETRAS_MATES): bytes
128 to 255 of each one, in hexadecimal.

    tools/signos_ttf.py /usr/share/fonts/TTF/DejaVuSans.ttf third_party/signos/TachyonSignos.ttf
"""
import struct
import sys

PAGINAS = ["""2605 2606 2600 2601 2602 2603 260E 260F 2610 2611 2612 2614 2615 261B 261D 261E 2620 2622 2623 262E 262F 2630 2638
2639 2661 2662 2664 2667 2668 266D 266E 266F 267B 2690 2691 2692 2693 2694 2696 2699 269B 26A0 26A1 2702 2706 2707 2708 2709
270C 270D 270E 270F 2710 2711 2712 2713 2714 2715 2716 2717 2718 2719 271A 271D 2720 2722 2726 2727 2729 272A 272F 2730 2731
2733 2734 2735 2736 2738 273B 273F 2740 2741 2743 2744 2745 2746 2747 274B 274F 2756 2758 2762 2763 2764 2765 2766 2767 2776
2777 2778 2779 277A 277B 277C 277D 277E 277F 2794 2798 2799 279C 279D 279E 27A1 27A2 27A4 27A8 2B05 2B06 2B07 21BA 21BB 21A9
21AA 2318 21E8""",
           """2196 2197 2198 2199 21A6 21B0 21B1 21B2 21B3 21B4 21B5 21B6 21B7 21C4 21C5 21C6 21CC 21D0 21D1 21D2 21D3 21D5 21E4
21E5 21E6 21E7 21E9 21EA 21F5 27F5 27F6 27F7 25A2 25A3 25B3 25B4 25B5 25B6 25B7 25B8 25B9 25BD 25BE 25BF 25C0 25C1 25C2 25C3
25C6 25C7 25C8 25C9 25CE 25E2 25E3 25E4 25E5 25EF 25FB 25FC 25FD 25FE 2B21 2B22 2B24 276C 276D 276E 276F 2770 2771 22EE 22EF
22F1 2303 2304 2325 2326 2327 232B 2328 2387 23CE 23CF 2654 2655 2656 2657 2658 2659 265A 265B 265C 265D 265E 265F 2680 2681
2682 2683 2684 2685 2672 267A 267E 267F 26AA 26AB 2648 2649 264A 264B 264C 264D 264E 264F 2650 2651 2652 2653 2695 26A5 262A
262C""",
           """2460 2461 2462 2463 2464 2465 2466 2467 2468 2469 2200 2203 2204 2205 2207 2208 2209 220B 2213 2217 2218 221D 2220
2225 2227 2228 222A 222C 222E 2234 2235 223C 2243 2245 226A 226B 2282 2283 2284 2286 2287 2295 2296 2297 2299 22A2 22A4 22A5
22C0 22C1 22C2 22C3 22C5 22C6 2308 2309 230A 230B 27E8 27E9 27EA 27EB 2102 210D 2115 2119 211A 211D 2124 2135 2103 2109 210F
2111 211C 2153 2154 2155 2156 2157 2158 2159 215A 2070 2071 207A 207B 207C 207D 207E 208A 208B 208C 208D 208E 20B9 20BD 2160
2161 2162 2163 2164 2165 2166 2167 2168 2169 216A 216B"""]
ASCENSO, DESCENSO, HUECO = 1854, -434, 67      # (Liberation Sans)


def main(origen, destino):
    b = open(origen, "rb").read()
    tablas = {}
    for i in range(struct.unpack(">H", b[4:6])[0]):
        t, _, o, n = struct.unpack(">4sIII", b[12 + i * 16:28 + i * 16])
        tablas[t] = b[o:o + n]
    assert struct.unpack(">H", tablas[b"head"][18:20])[0] == 2048
    largas = struct.unpack(">h", tablas[b"head"][50:52])[0]
    cuantos = struct.unpack(">H", tablas[b"maxp"][4:6])[0]
    loca = struct.unpack(">%d%s" % (cuantos + 1, "I" if largas else "H"), tablas[b"loca"][:(cuantos + 1) * (4 if largas else 2)])
    if not largas:
        loca = [x * 2 for x in loca]
    nh = struct.unpack(">H", tablas[b"hhea"][34:36])[0]

    def ancho(g):
        k = min(g, nh - 1) * 4
        lsb = tablas[b"hmtx"][k + 2:k + 4] if g < nh else tablas[b"hmtx"][nh * 4 + (g - nh) * 2:][:2]
        return tablas[b"hmtx"][k:k + 2] + lsb

    # cmap, format 4 of (3, 1)
    c, mapa = tablas[b"cmap"], {}
    for i in range(struct.unpack(">H", c[2:4])[0]):
        p, e, o = struct.unpack(">HHI", c[4 + i * 8:12 + i * 8])
        if (p, e) == (3, 1) and struct.unpack(">H", c[o:o + 2])[0] == 4:
            n = struct.unpack(">H", c[o + 6:o + 8])[0] // 2
            fin = struct.unpack(">%dH" % n, c[o + 14:o + 14 + n * 2])
            ini = struct.unpack(">%dH" % n, c[o + 16 + n * 2:o + 16 + n * 4])
            suma = struct.unpack(">%dH" % n, c[o + 16 + n * 4:o + 16 + n * 6])
            r0 = o + 16 + n * 6
            for k in range(n):
                r = struct.unpack(">H", c[r0 + k * 2:r0 + k * 2 + 2])[0]
                for x in range(ini[k], min(fin[k], 0xFFFE) + 1):
                    g = x
                    if r:
                        q = r0 + k * 2 + r + (x - ini[k]) * 2
                        g = struct.unpack(">H", c[q:q + 2])[0]
                        if not g:
                            continue
                    mapa[x] = (g + suma[k]) & 0xFFFF
    paginas = [[int(x, 16) for x in p.split()] for p in PAGINAS]
    codigos = [x for p in paginas for x in p]
    faltan = [hex(x) for x in codigos if not mapa.get(x)]
    assert not faltan, faltan
    assert len(set(codigos)) == len(codigos), len(codigos)
    assert max(len(p) for p in paginas) <= 128, [len(p) for p in paginas]

    viejos, nuevos = [0], {0: 0}

    def meter(g):
        if g not in nuevos:
            nuevos[g] = len(viejos)
            viejos.append(g)
        return nuevos[g]

    cmap = {x: meter(mapa[x]) for x in codigos}
    glyf, sitios, i = b"", [0], 0
    puntos = contornos = 0
    while i < len(viejos):
        g = tablas[b"glyf"][loca[viejos[i]]:loca[viejos[i] + 1]]
        if g:
            nc = struct.unpack(">h", g[:2])[0]
            if nc >= 0:
                p = 10 + nc * 2
                n = struct.unpack(">H", g[p:p + 2])[0]
                g = g[:p] + b"\0\0" + g[p + 2 + n:]
                contornos = max(contornos, nc)
                puntos = max(puntos, struct.unpack(">H", g[p - 2:p])[0] + 1)
            else:
                g, p = bytearray(g), 10
                while True:
                    f, comp = struct.unpack(">HH", g[p:p + 4])
                    struct.pack_into(">HH", g, p, f & ~0x100, meter(comp))
                    p += 4 + (4 if f & 1 else 2) + (2 if f & 8 else 4 if f & 0x40 else 8 if f & 0x80 else 0)
                    if not f & 0x20:
                        break
                g = bytes(g[:p])
        glyf += g + b"\0" * (-len(g) % 4)
        sitios.append(len(glyf))
        i += 1
    n = len(viejos)

    # one segment of format 4 for each run
    tramos = []
    for x in sorted(cmap):
        if tramos and x == tramos[-1][1] + 1 and cmap[x] - x == tramos[-1][2]:
            tramos[-1][1] = x
        else:
            tramos.append([x, x, cmap[x] - x])
    tramos.append([0xFFFF, 0xFFFF, 1])
    k = len(tramos)
    e = k.bit_length() - 1
    f4 = struct.pack(">HHHH", k * 2, 2 << e, e, k * 2 - (2 << e)) + b"".join(struct.pack(">H", t[1]) for t in tramos) + b"\0\0"
    f4 += b"".join(struct.pack(">H", t[0]) for t in tramos) + b"".join(struct.pack(">H", t[2] & 0xFFFF) for t in tramos) + b"\0\0" * k
    f4 = struct.pack(">HHH", 4, len(f4) + 6, 0) + f4
    head = bytearray(tablas[b"head"])
    struct.pack_into(">I", head, 8, 0)
    struct.pack_into(">h", head, 50, 1)
    hhea = bytearray(tablas[b"hhea"])
    struct.pack_into(">hhh", hhea, 4, ASCENSO, DESCENSO, HUECO)
    struct.pack_into(">H", hhea, 34, n)
    maxp = bytearray(tablas[b"maxp"])
    struct.pack_into(">HHH", maxp, 4, n, max(puntos, struct.unpack(">H", maxp[6:8])[0]), max(contornos, struct.unpack(">H", maxp[8:10])[0]))
    struct.pack_into(">H", maxp, 26, 0)
    os2 = bytearray(tablas[b"OS/2"])
    struct.pack_into(">hhhHH", os2, 68, ASCENSO, DESCENSO, HUECO, ASCENSO, -DESCENSO)
    nombres = [(0, "Glyphs from DejaVu Sans. Copyright (c) 2003 by Bitstream, Inc. DejaVu changes are in public domain."), (1, "Tachyon Signos"),
               (2, "Regular"), (3, "Tachyon Signos 1"), (4, "Tachyon Signos"), (5, "Version 1.0"), (6, "TachyonSignos")]
    reg, txt = b"", b""
    for i, s in nombres:
        s = s.encode("utf-16-be")
        reg += struct.pack(">HHHHHH", 3, 1, 0x409, i, len(s), len(txt))
        txt += s
    sal = {b"OS/2": bytes(os2), b"cmap": struct.pack(">HHHHI", 0, 1, 3, 1, 12) + f4, b"glyf": glyf, b"head": bytes(head), b"hhea": bytes(hhea),
           b"hmtx": b"".join(ancho(g) for g in viejos), b"loca": struct.pack(">%dI" % (n + 1), *sitios), b"maxp": bytes(maxp),
           b"name": struct.pack(">HHH", 0, len(nombres), 6 + len(reg)) + reg + txt, b"post": struct.pack(">IIhhIIIII", 0x30000, 0, -130, 90, 0, 0, 0, 0, 0)}

    def cuenta(d):
        d += b"\0" * (-len(d) % 4)
        return sum(struct.unpack(">%dI" % (len(d) // 4), d)) & 0xFFFFFFFF

    k = len(sal)
    e = k.bit_length() - 1
    cab, cuerpo, o = struct.pack(">IHHHH", 0x10000, k, 16 << e, e, k * 16 - (16 << e)), b"", 12 + k * 16
    for t in sorted(sal):
        cab += struct.pack(">4sIII", t, cuenta(sal[t]), o + len(cuerpo), len(sal[t]))
        cuerpo += sal[t] + b"\0" * (-len(sal[t]) % 4)
    todo = bytearray(cab + cuerpo)
    struct.pack_into(">I", todo, todo.index(bytes(head)) + 8, (0xB1B0AFBA - cuenta(bytes(todo))) & 0xFFFFFFFF)
    open(destino, "wb").write(todo)
    print("%d signs, %d glyphs, %d bytes" % (len(codigos), n, len(todo)), file=sys.stderr)
    for p in paginas:
        print("".join("%04X" % x for x in p).ljust(512, "0"))


if __name__ == "__main__":
    main(*sys.argv[1:3])
