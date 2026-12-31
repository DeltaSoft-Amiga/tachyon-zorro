"""Cuántos Tachyon de prueba corren a la vez en este PC, y sin tocar el escritorio de quien lo usa.

    import turnos
    turnos.sin_dbus()
    with turnos.turno() as t:
        p = subprocess.Popen([...], pass_fds=t)      # el turno es del programa: se suelta cuando acaba, aunque muera

Cada programa con ventana abre una conexión al D-Bus de la sesión, y cada conexión gasta dos ficheros de dbus-broker, que
admite 1024: con 512 a la vez se cae y se lleva por delante el escritorio entero. Aquí van dos cosas: esas pruebas no se
conectan (la dirección "disabled:"; quitar la variable no basta, porque entonces se busca en /run/user/N/bus), y hay un tope
para todas las tandas juntas, las lance quien las lance ($TACHYON_TURNOS, 32)."""
import contextlib
import fcntl
import os
import random
import time
from pathlib import Path

TOPE = int(os.environ.get("TACHYON_TURNOS", 32))


def sin_dbus():
    os.environ["DBUS_SESSION_BUS_ADDRESS"] = "disabled:"


def _sitio():
    base = Path(os.environ.get("XDG_RUNTIME_DIR") or f"/tmp/tachyon-{os.getuid()}")
    d = base / "tachyon-turnos"
    d.mkdir(parents=True, exist_ok=True)
    return d


@contextlib.contextmanager
def turno():
    """Espera a que haya sitio y da los descriptores para pass_fds"""
    d = _sitio()
    fd = -1
    while fd < 0:
        for n in random.sample(range(TOPE), TOPE):
            f = os.open(d / str(n), os.O_RDWR | os.O_CREAT, 0o600)
            try:
                fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
                fd = f
                break
            except BlockingIOError:
                os.close(f)
        else:
            time.sleep(0.05)
    try:
        yield (fd,)
    finally:
        os.close(fd)
