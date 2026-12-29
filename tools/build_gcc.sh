#!/bin/sh
# Tachyon through C (./dash --gcc) instead of the direct compiler: the same program, 20-35 % faster reading and laying
# out pages (measured on an emulated 68040 with JIT). Same libraries as always (tools/build_{qjs,img,video}.sh first).
#
#   tools/build_gcc.sh [OUTPUT]          (default build/amiga/Tachyon.gcc; DASH, GCC, DASH_TOOLCHAIN as in the others)
#
# -fbbb without "i": it takes "fmove.l (a0),fp0" for a read of 8 bytes, writes (a0)+ and the next read of that array is of
# another element (a rotated box took its top for its width: test_planos, test_maqueta_girado)
# -fbbb without "p": with it, bebbo's gcc 6.5.0b of 2026-12-16 gets "while (*p) p++; n = p - s" one too long when p lives
# in a data register. dom_por_id did not find any id, so no page's JavaScript worked. (tools/fallo_bbb.py looks for it)
#
# Dash: its main branch of 2026-12-28 (f9b2aefa) or later. It has the double release of a return inside "for a in l", -fwrapv
# and the window's zoom size, which were patches here. Two are left (git apply, in Dash's folder):
#
# tools/dash_textos.patch (Dash without it works too, slower): the literals of the program once each, with their length
# and hash, and never copied. DASH_LEND: functions that only read the text they are given, whoever owns it.
# And nil given to a function stays nil when the function keeps it (it became "": form.reset() emptied the fields).
#
# tools/dash_letras.patch: fonts with the letters of any alphabet (lib/letras.dash); without it the program does not link.
set -e
R=$(cd "$(dirname "$0")/.." && pwd)
DASH=${DASH:-$HOME/Projects/dash}
GCC=${GCC:-/opt/amiga/bin/m68k-amigaos-gcc}
S=${1:-$R/build/amiga/Tachyon.gcc}
case $S in /*) ;; *) S=$PWD/$S ;; esac
mkdir -p "$R/build/amiga"
grep -q _loop_apart "$DASH/compiler/codegen.py" || { echo "Dash is too old (before the shadowed loop variable fix): the program would write over freed memory"; exit 1; }
# (--allow-multiple-definition: Dash and QuickJS both bring ryu, the same numbers-to-text code)
# the C of src_c/tachyon.c takes its structs from the header of each route: leave the one of dashc as it was at the end
trap '[ ! -x "$DASH/dashc/dashc" ] || DASH_LINEA=dashc sh "$R/tools/build_pegamento.sh" > /dev/null' EXIT
DASH_LINEA=gcc sh "$R/tools/build_pegamento.sh" > /dev/null
$GCC -noixemul -O2 -m68020 -c "$R/src_c/gcc_falta.c" -o "$R/build/gcc_falta.o"
(cd "$DASH" && DASH_LEND=estilo_px,css_color,css_color_opaco,css_alfa,estilo_alto_linea DASH_CFLAGS="$R/build/gcc_falta.o -fbbb=abcfhlmnz0 -Wl,--allow-multiple-definition $DASH_CFLAGS" PYTHONPATH="$DASH" \
    ./dash --gcc --fpu "$R/src/dashweb.dash" -o "$S")
ls -l "$S"
