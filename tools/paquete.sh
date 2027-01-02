#!/bin/sh
# El paquete de Tachyon (antes dashweb) para el Amiga: build/tachyon.lha con el navegador (MUI) y sus iconos, los
# iconos de Workbench (tools/iconos_wb.py), el guion del Installer (paquete/Instalar),
# paquete/LEEME, paquete/README (lo mismo, en inglés) y las licencias de Tachyon y de lo que lleva dentro (LHA comprimido con -lh5-: tools/lha.py; sin
# comprimir, IBrowse cortaba la descarga de 6,9 MB hacia los 3,3 MB; el visor, solo para pruebas, no va); y
# build/Tachyon.gz, el ejecutable solo con gzip, que va también en cada versión publicada: con él se actualiza Tachyon
# desde sí mismo (lib/actualizar.dash, tarea 44; no sabe abrir .lha), con build/Tachyon.gz.sig, su firma
# (tools/firmar.py): el actualizador no instala nada sin ella. Necesita el toolchain y Dash (DASH, por
# defecto ~/Projects/dash) y el SDK de MUI de Dash; `lha` (Lhasa) para comprobarlo.
#
#   tools/paquete.sh
#   tools/paquete.sh aos4       el de PowerPC para AmigaOS 4: build/tachyon-os4.lha y build/Tachyon-os4.gz, con su firma
#   tools/paquete.sh mos        el de MorphOS: build/tachyon-mos.lha y build/Tachyon-mos.gz, con su firma
set -e
R=$(cd "$(dirname "$0")/.." && pwd)
# (Dash, en ~/Projects/dash; donde aún tiene su nombre de antes, en ~/Projects/FreeMEMLang)
DASH=${DASH:-$( [ -e "$HOME/Projects/dash/dash" ] || [ ! -e "$HOME/Projects/FreeMEMLang/dash" ] && echo "$HOME/Projects/dash" || echo "$HOME/Projects/FreeMEMLang")}
SIS=$1
case $SIS in "") N=;; aos4) N=-os4;; mos) N=-mos;; *) echo "uso: tools/paquete.sh [aos4|mos]" >&2; exit 1;; esac
B=$R/build/paquete$N
rm -rf "$B"
mkdir -p "$B/Tachyon/Licencias"
if [ -n "$SIS" ]; then
    DASH=$DASH "$R/tools/build_ppc.sh" "$SIS" > /dev/null
    cd "$DASH"
    PYTHONPATH=$DASH ./dash --"$SIS" "$R/src/dashweb.dash" -o "$B/Tachyon/Tachyon"
    [ "$SIS" != aos4 ] || python3 "$R/tools/adelgaza_os4.py" "$B/Tachyon/Tachyon"
    # (Tachyon 0.17.0 y los de antes no se actualizan a un ejecutable de más de 16 MB: lib/actualizar.dash, actualizar_lleva)
    [ "$(wc -c < "$B/Tachyon/Tachyon")" -lt 16700000 ] || { echo "el ejecutable pasa de 16 MB: desde la 0.17.0 no se podrían actualizar" >&2; exit 1; }
else
    # (falta o es más vieja que su código: con las de antes de un cambio, el paquete salía sin él y sin decirlo)
    vieja() {
        L=$R/build/$1; shift
        [ ! -f "$L" ] && return 0
        (cd "$R" && [ -n "$(find "$@" -type f \( -name '*.[chS]' -o -name '*.sh' \) -newer "$L" | head -n 1)" ])
    }
    T=third_party
    ! vieja qjs-lib/libqjs.a $T/quickjs $T/ryu $T/fdlibm tools/build_qjs.sh || DASH=$DASH "$R/tools/build_qjs.sh" lib
    ! vieja img-lib/libimg.a $T/brotli $T/hubbub tools/build_img.sh || "$R/tools/build_img.sh"
    ! vieja video-lib/libvideo.a $T/mintvid tools/build_video.sh || DASH=$DASH "$R/tools/build_video.sh"
    # (el C de Tachyon, siempre: con el de otra rama o el de antes de un cambio, enlazaba con lo viejo sin decirlo)
    DASH=$DASH "$R/tools/build_pegamento.sh" > /dev/null
    cd "$DASH"
    # con --fpu, como libqjs, libimg y libvideo (-m68881): mezclar las dos formas rompe los números con decimales que
    # cruzan entre ellas (sin él, las fuentes web no salían: la escala de stb_truetype llegaba en fp0; tarea 40a)
    PYTHONPATH=$DASH ./dash --fpu "$R/src/dashweb.dash" -o "$B/Tachyon/Tachyon"
fi
python3 "$R/tools/iconos.py" >/dev/null
cp -r "$R/iconos" "$B/Tachyon/iconos"   # la barra de herramientas (PROGDIR:iconos/)
# los catálogos de idiomas (PROGDIR:Catalogs/<idioma>/Tachyon.catalog; tarea 45g): uno por catalogos/*.ct
(cd "$B/Tachyon" && for ct in "$R"/catalogos/*.ct; do python3 "$DASH/tools/catalogo.py" catalog "$ct" >/dev/null; done)
# el LEEME, el README y el guion del Installer en Latin-1 (MultiView y el Installer no leen UTF-8)
iconv -f UTF-8 -t LATIN1 "$R/paquete/LEEME" > "$B/Tachyon/LEEME"
iconv -f UTF-8 -t LATIN1 "$R/paquete/README" > "$B/Tachyon/README"
iconv -f UTF-8 -t LATIN1 "$R/paquete/Instalar" > "$B/Tachyon/Instalar"
# el manifiesto del paquete (para quien instala por él: qué procesador y qué librerías hacen falta), con la versión de
# src/dashweb.dash
V=$(sed -n 's/^const DASHWEB_VERSION = "\(.*\)"$/\1/p' "$R/src/dashweb.dash")
[ -n "$V" ] || { echo "sin DASHWEB_VERSION en src/dashweb.dash" >&2; exit 1; }
sed "s/@VERSION@/$V/" "$R/paquete/Tachyon.readme" > "$B/Tachyon/Tachyon.readme"
if [ -n "$SIS" ]; then python3 "$R/tools/textos_ppc.py" "$SIS" "$B/Tachyon"; fi
# los iconos de Workbench: el del cajón (junto a él) y los de dentro
python3 "$R/tools/iconos_wb.py" "$B" "$DASH" $SIS
cp "$R/LICENSE" "$B/Tachyon/Licencias/Tachyon"
cp "$R/third_party/quickjs/LICENSE" "$B/Tachyon/Licencias/QuickJS"
cp "$R/third_party/fdlibm/README.md" "$B/Tachyon/Licencias/fdlibm"
cp "$R/third_party/hubbub/libhubbub/COPYING" "$B/Tachyon/Licencias/Hubbub"
cp "$R/third_party/hubbub/libparserutils/COPYING" "$B/Tachyon/Licencias/LibParserUtils"
cp "$DASH/runtime/imgdec/libwebp/COPYING" "$B/Tachyon/Licencias/libwebp"
cp "$DASH/runtime/imgdec/nanosvg_LICENSE.txt" "$B/Tachyon/Licencias/nanosvg"
cp "$R/third_party/mintvid/LICENSE" "$B/Tachyon/Licencias/MintVID"
cp "$R/third_party/brotli/LICENSE" "$B/Tachyon/Licencias/Brotli"
cp "$R/third_party/lucide/LICENSE" "$B/Tachyon/Licencias/Lucide"   # los iconos de la barra
if [ -z "$SIS" ]; then
    # en el Amiga, las letras que no caben en Latin-1 (griego, cirílico, centroeuropeo, vietnamita...): las palabras que
    # las fuentes del sistema no pueden escribir van con la Liberation Sans (lib/maqueta.dash, _libres_mirar); y sus signos
    mkdir -p "$B/Tachyon/fuentes"
    cp "$R"/third_party/liberation/LiberationSans-*.ttf "$R/third_party/signos/TachyonSignos.ttf" "$B/Tachyon/fuentes/"
    cp "$R/third_party/liberation/LICENSE" "$B/Tachyon/Licencias/Liberation"
    cp "$R/third_party/signos/LICENSE" "$B/Tachyon/Licencias/DejaVu"
fi
head -4 "$R/lib/sufijos_lista.dash" | sed 's/^# *//' > "$B/Tachyon/Licencias/PublicSuffixList"   # los dominios compartidos (MPL 2.0)
cp "$R/third_party/ryu/LICENSE-Boost" "$B/Tachyon/Licencias/Ryu"   # el texto de los números (Apache 2.0 o Boost: Boost)
head -25 "$DASH/runtime/imgdec/tjpgd.c" > "$B/Tachyon/Licencias/TJpgDec"
printf '%s\n' "stb_image y stb_truetype (https://github.com/nothings/stb), de Sean Barrett: dominio público" \
    "(o MIT, a elegir; ver la cabecera de third_party/stb/*.h en el código de Tachyon)." > "$B/Tachyon/Licencias/stb"
if [ "$SIS" = aos4 ]; then
    # (la biblioteca de C con la que lo enlaza gcc)
    podman run --rm --network=none "${DASH_AOS4_IMAGEN:-docker.io/walkero/amigagccondocker:os4-gcc11}" \
        cat /opt/ppc-amigaos/ppc-amigaos/SDK/Documentation/Libs/newlib/COPYING.NEWLIB > "$B/Tachyon/Licencias/newlib"
fi
cd "$B"
rm -f "$R/build/tachyon$N.lha"
python3 "$R/tools/lha.py" "$R/build/tachyon$N.lha" Tachyon Tachyon.info   # Lhasa only extracts
ls -l "$R/build/tachyon$N.lha"
lha -l "$R/build/tachyon$N.lha" | tail -12
lha -t "$R/build/tachyon$N.lha" >/dev/null   # (el CRC de cada fichero: que lh5 descomprime bien)
gzip -9 -n -c "$B/Tachyon/Tachyon" > "$R/build/Tachyon$N.gz"
python3 "$R/tools/firmar.py" "$R/build/Tachyon$N.gz"
ls -l "$R/build/Tachyon$N.gz"
[ -z "$SIS" ] || exit 0       # (los catálogos sueltos son los mismos en todos: los hace el paquete del Amiga)
# y los catálogos sueltos, para la actualización automática (lib/actualizar.dash: Tachyon-<idioma>.catalog), con el
# idioma sin acentos ("espanol"), que GitHub los cambia: el de verdad va dentro del catálogo
rm -f "$R"/build/Tachyon-*.catalog
for c in "$B"/Tachyon/Catalogs/*/Tachyon.catalog; do
    a=$(python3 -c 'import sys, unicodedata; print(unicodedata.normalize("NFKD", sys.argv[1]).encode("ascii", "ignore").decode())' "$(basename "$(dirname "$c")")")
    [ -f "$c" ] && cp "$c" "$R/build/Tachyon-$a.catalog"
done
ls -l "$R"/build/Tachyon-*.catalog 2>/dev/null
