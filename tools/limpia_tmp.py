"""Que las pruebas y medidas no dejen restos en /tmp: la carpeta temporal de cada tanda, que es la de Dash
(tools/temporales.py de Dash: se borra al acabar, al pararla y, si murió de golpe, en la tanda siguiente).

    import limpia_tmp
    limpia_tmp.preparar()

Lo temporal de este programa y de los que lanza (./dash, el emulador, los servidores de prueba) va dentro, por $TMPDIR.
Con un Dash que aún no la trae, no hace nada. carpeta(cajón) da una con el mismo trato en otro sitio: lo que no cabe en /tmp,
que está en la memoria."""
import os
import sys
import tempfile
from pathlib import Path


def _de_dash():
    casa = Path.home() / "Projects"
    for d in (os.environ.get("DASH"), casa / "dash", casa / "FreeMEMLang"):
        if d and (Path(d) / "tools" / "temporales.py").exists():
            sys.path.insert(0, str(Path(d) / "tools"))
            import temporales
            return temporales


def preparar():
    t = _de_dash()
    if t:
        t.preparar()


def carpeta(cajon):
    t = _de_dash()
    if t:
        return t.carpeta(cajon)
    os.makedirs(cajon, exist_ok=True)
    return tempfile.mkdtemp(dir=cajon)
