#!/usr/bin/env python3
"""lib/youtube_ligera.js -> lib/youtube_ligera_js.dash: la receta de la página ligera de YouTube, en una constante de Dash
(sin comentarios ni sangrías). Hay que pasarlo cada vez que cambie la receta.

    python3 tools/youtube_ligera.py
"""
import sys
from pathlib import Path

LIB = Path(__file__).resolve().parent.parent / "lib"

lineas = [l.strip() for l in (LIB / "youtube_ligera.js").read_text(encoding="utf-8").splitlines()]
lineas = [l for l in lineas if l and not l.startswith("//")]
js = "\n".join(lineas)
if not js.isascii():
    sys.exit("lib/youtube_ligera.js: un carácter que no es ASCII fuera de un comentario (escríbelo con \\u)")
js = js.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n")
(LIB / "youtube_ligera_js.dash").write_text(
    "# Generado por tools/youtube_ligera.py desde lib/youtube_ligera.js: no editar a mano\n\n"
    f'const YOUTUBE_LIGERA_JS = "{js}"\n', encoding="utf-8")
