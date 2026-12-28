#!/bin/bash
# tools/chrome.sh OPCIONES... URL: Chrome sin ventana con un perfil temporal que se borra al acabar, también si se corta.
#
#     tools/chrome.sh --dump-dom file:///ruta/pagina.html
#     tools/chrome.sh --hide-scrollbars --window-size=940,700 --screenshot=/ruta/foto.png https://ejemplo.org/
#
# Con --user-data-dir=$(mktemp -d) a mano, cada perfil (4-6 MB) se queda en /tmp, que vive en la memoria. TMPDIR va dentro
# también: ahí deja Chrome sus .com.google.Chrome.*. Como mucho $SEGUNDOS (60). Otro Chrome: $CHROME.
B=${TMPDIR:-/tmp}
[ ${#B} -gt 32 ] && B=/tmp        # (con una ruta larga no le cabe el nombre de su socket, y Chrome se cae al arrancar)
P=$(mktemp -d "$B/chrome-sh.XXXXXX") || exit 1
trap 'rm -rf "$P" 2>/dev/null || { sleep 1; rm -rf "$P"; }' EXIT
trap 'kill "$pid" 2>/dev/null; wait "$pid"; exit 143' TERM INT HUP
# los de una vez anterior que murió de golpe (el nombre no dice de quién son: solo los de más de un día)
find "$B" -maxdepth 1 -name 'chrome-sh.??????' -user "$(id -un)" -mmin +1440 -exec rm -rf {} + 2>/dev/null
exe=${CHROME:-$(command -v google-chrome-stable || command -v chromium)}
[ -n "$exe" ] || { echo "sin Chrome (google-chrome-stable, chromium o \$CHROME)" >&2; exit 1; }
TMPDIR=$P timeout -k 5 "${SEGUNDOS:-60}" "$exe" --headless=new --no-first-run --no-default-browser-check --user-data-dir="$P/perfil" "$@" &
pid=$!
wait "$pid"
