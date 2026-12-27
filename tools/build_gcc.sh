#!/bin/sh
# Tachyon through C (./dash --gcc) instead of the direct compiler: the same program, 20-35 % faster reading and laying
# out pages (measured on an emulated 68040 with JIT). Same libraries as always (tools/build_{qjs,img,video}.sh first).
#
#   tools/build_gcc.sh [OUTPUT]          (default build/amiga/Tachyon.gcc; DASH, GCC, DASH_TOOLCHAIN as in the others)
#
# -fbbb without "p": with it, bebbo's gcc 6.5.0b of 2026-12-16 gets "while (*p) p++; n = p - s" one too long when p lives
# in a data register. dom_por_id did not find any id, so no page's JavaScript worked. (tools/fallo_bbb.py looks for it)
#
# Dash 3.2.1 needs tools/dash_gcc.patch (git apply, in Dash's folder): a return inside "for a in l", with another "a"
# outside, released the element twice (test_maqueta_correr stopped the Amiga), and gcc took out checks for overflow
# (-fwrapv; test_http_malo).
#
# tools/dash_textos.patch (Dash without it works too, slower): the literals of the program once each, with their length
# and hash, and never copied. DASH_LEND: functions that only read the text they are given, whoever owns it.
#
# tools/dash_ventana.patch: the window's zoom gadget fills the screen under its bar. MUI takes that size only when the
# window is created, and without it goes to the smallest one there is.
set -e
R=$(cd "$(dirname "$0")/.." && pwd)
DASH=${DASH:-$HOME/Projects/dash}
GCC=${GCC:-/opt/amiga/bin/m68k-amigaos-gcc}
S=${1:-$R/build/amiga/Tachyon.gcc}
case $S in /*) ;; *) S=$PWD/$S ;; esac
mkdir -p "$R/build/amiga"
grep -q _loop_apart "$DASH/compiler/codegen.py" || { echo "Dash without tools/dash_gcc.patch: the program would write over freed memory"; exit 1; }
# (--allow-multiple-definition: Dash and QuickJS both bring ryu, the same numbers-to-text code)
# the C of src_c/tachyon.c takes its structs from the header of each route: leave the one of dashc as it was at the end
trap 'DASH_LINEA=dashc sh "$R/tools/build_pegamento.sh" > /dev/null' EXIT
DASH_LINEA=gcc sh "$R/tools/build_pegamento.sh" > /dev/null
$GCC -noixemul -O2 -m68020 -c "$R/src_c/gcc_falta.c" -o "$R/build/gcc_falta.o"
(cd "$DASH" && DASH_LEND=estilo_px,css_color,css_color_opaco,css_alfa,estilo_alto_linea DASH_CFLAGS="$R/build/gcc_falta.o -fbbb=abcfhilmnz0 -Wl,--allow-multiple-definition $DASH_CFLAGS" PYTHONPATH="$DASH" \
    ./dash --gcc --fpu "$R/src/dashweb.dash" -o "$S")
ls -l "$S"
