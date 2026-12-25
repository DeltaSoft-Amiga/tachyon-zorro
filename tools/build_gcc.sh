#!/bin/sh
# Tachyon through C (./dash --gcc) instead of the direct compiler: the same program, 20-35 % faster reading and laying
# out pages (measured on an emulated 68040 with JIT). Same libraries as always (tools/build_{qjs,img,video}.sh first).
#
#   tools/build_gcc.sh [OUTPUT]          (default build/amiga/Tachyon.gcc; DASH, GCC, DASH_TOOLCHAIN as in the others)
#
# -fbbb without "p": with it, bebbo's gcc 6.5.0b of 2026-12-16 gets "while (*p) p++; n = p - s" one too long when p lives
# in a data register. dom_por_id did not find any id, so no page's JavaScript worked. (tools/fallo_bbb.py looks for it)
set -e
R=$(cd "$(dirname "$0")/.." && pwd)
DASH=${DASH:-$HOME/Projects/dash}
GCC=${GCC:-/opt/amiga/bin/m68k-amigaos-gcc}
S=${1:-$R/build/amiga/Tachyon.gcc}
case $S in /*) ;; *) S=$PWD/$S ;; esac
mkdir -p "$R/build/amiga"
# the C of src_c/tachyon.c takes its structs from the header of each route: leave the one of dashc as it was at the end
trap 'DASH_LINEA=dashc sh "$R/tools/build_pegamento.sh" > /dev/null' EXIT
DASH_LINEA=gcc sh "$R/tools/build_pegamento.sh" > /dev/null
$GCC -noixemul -O2 -m68020 -c "$R/src_c/gcc_falta.c" -o "$R/build/gcc_falta.o"
(cd "$DASH" && DASH_CFLAGS="$R/build/gcc_falta.o -fbbb=abcfhilmnz0 $DASH_CFLAGS" PYTHONPATH="$DASH" \
    ./dash --gcc --fpu "$R/src/dashweb.dash" -o "$S")
ls -l "$S"
