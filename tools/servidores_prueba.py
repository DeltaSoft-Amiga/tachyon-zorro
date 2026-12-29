"""Los servidores de "# emu-server: script.py PUERTO" de las pruebas (tests/run.py y tools/tests_nativo.py).

Sus puertos (40600-40999) están en el rango que Linux da a las conexiones que salen: con el navegador abriendo webs a la vez,
alguno puede estar cogido un momento y el servidor no arranca. Aquí se espera a que cada uno escuche y, si se cae, se vuelve
a lanzar.
"""

import os
import subprocess
import sys
import time


def _escucha(proceso, puerto):
    """¿Es ese proceso el que escucha en el puerto? (sin conectar: una.py solo atiende una conexión)"""
    suyos = set()
    try:
        for f in os.scandir(f"/proc/{proceso.pid}/fd"):
            suyos.add(os.readlink(f.path))
    except OSError:
        return False
    for f in ("/proc/net/tcp", "/proc/net/tcp6"):
        try:
            lineas = open(f).read().splitlines()[1:]
        except OSError:
            continue
        for l in lineas:
            c = l.split()
            if c[3] == "0A" and int(c[1].rsplit(":", 1)[1], 16) == puerto and f"socket:[{c[9]}]" in suyos:
                return True
    return False


def arrancar(carpeta, ordenes, cwd=None, espera=20):
    """Lanza cada orden ("http.py 40600 ...") y vuelve cuando todos escuchan. Da los procesos. (Las repetidas, una vez: hay
    pruebas que comparten servidor.)"""
    def lanzar(o):
        return subprocess.Popen([sys.executable, str(carpeta / o[0])] + o[1:], stdout=subprocess.DEVNULL,
                                stderr=subprocess.DEVNULL, cwd=cwd)

    ordenes = [o.split() for o in dict.fromkeys(ordenes)]
    if not ordenes:
        return []
    procesos = [lanzar(o) for o in ordenes]
    if not sys.platform.startswith("linux"):
        time.sleep(1)
        return procesos
    fin = time.time() + espera
    while True:
        faltan = [i for i, o in enumerate(ordenes) if not _escucha(procesos[i], int(o[1]))]
        if not faltan:
            return procesos
        if time.time() > fin:
            break
        for i in faltan:
            if procesos[i].poll() is not None:
                procesos[i] = lanzar(ordenes[i])
        time.sleep(0.2)
    for i in faltan:
        print(f"aviso: el servidor {' '.join(ordenes[i])} no arranca (¿puerto cogido?)", file=sys.stderr)
    return procesos
