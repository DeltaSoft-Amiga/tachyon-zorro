#!/bin/sh
# The Tachyon drawer that goes inside Zorro's package (Extras/Tachyon): the program made by tools/build_gcc.sh, its
# icons, catalogs and licences. No installer: Install-Zorro copies it.
#
#   tools/paquete_zorro.sh PROGRAM FOLDER        (writes FOLDER/Tachyon and FOLDER/Tachyon.info; DASH as in the others)
set -e
R=$(cd "$(dirname "$0")/.." && pwd)
DASH=${DASH:-$HOME/Projects/dash}
[ -f "$1" ] && [ -n "$2" ] || { echo "paquete_zorro.sh PROGRAM FOLDER"; exit 1; }
case $1 in /*) P=$1 ;; *) P=$PWD/$1 ;; esac
mkdir -p "$2"; B=$(cd "$2" && pwd); T=$B/Tachyon
[ -e "$T" ] && { echo "$T is there already"; exit 1; }
mkdir -p "$T/Licencias"
cp "$P" "$T/Tachyon"
# the program names its source files in full (for its error messages): not the home folder of who built it
python3 - "$T/Tachyon" "$HOME" <<X
import sys
f, h = sys.argv[1], sys.argv[2].encode()
b = open(f, "rb").read()
n = (b"/build/" + b"x" * len(h))[:len(h)]        # as long as it was: nothing moves
open(f, "wb").write(b.replace(h + b"/", n + b"/"))
X
cp -r "$R/iconos" "$T/iconos"
(cd "$T" && for ct in "$R"/catalogos/*.ct; do PYTHONPATH=$DASH python3 "$DASH/tools/catalogo.py" catalog "$ct" > /dev/null; done)
{ cat <<X
This is Tachyon as it comes with Zorro: 0.17.0-beta of FreeMEM with changes by
DeltaSoft-Amiga (all alphabets, YouTube, light pages, speed, memory; built
through C). Faults
of this version are not the author's. Its source:
https://github.com/DeltaSoft-Amiga/tachyon-zorro
The official Tachyon: https://github.com/FreeMEM/tachyon

What follows is the README of the official version.

X
  cat "$R/paquete/README"; } | iconv -f UTF-8 -t LATIN1 > "$T/README"
python3 "$R/tools/iconos_wb.py" "$B"
rm -f "$T/LEEME.info" "$T/Instalar.info"
L=$T/Licencias; t=$R/third_party
cp "$R/LICENSE" "$L/Tachyon";                       cp "$t/quickjs/LICENSE" "$L/QuickJS"
cp "$t/fdlibm/README.md" "$L/fdlibm";               cp "$t/hubbub/libhubbub/COPYING" "$L/Hubbub"
cp "$t/hubbub/libparserutils/COPYING" "$L/LibParserUtils"; cp "$t/libwebp/COPYING" "$L/libwebp"
cp "$t/nanosvg/LICENSE.txt" "$L/nanosvg";           cp "$t/mintvid/LICENSE" "$L/MintVID"
cp "$t/brotli/LICENSE" "$L/Brotli";                 cp "$t/lucide/LICENSE" "$L/Lucide"
cp "$t/ryu/LICENSE-Boost" "$L/Ryu";                 cp "$t/liberation/LICENSE" "$L/Liberation"
head -25 "$t/tjpgd/tjpgd.c" > "$L/TJpgDec"
echo "stb_image and stb_truetype (https://github.com/nothings/stb) by Sean Barrett: public domain (or MIT)." > "$L/stb"
head -4 "$R/lib/sufijos_lista.dash" | sed 's/^# *//' > "$L/PublicSuffixList"   # (MPL 2.0)
ls "$T" "$T/Catalogs"
