#!/usr/bin/env python3
"""Los tests de tests/ (test_*.dash) compilados para Linux x86-64 (dash --linux, Dash 3) y ejecutados aquí, sin el
emulador: en segundos lo que en FS-UAE son horas (test_maqueta_correr: 0,07 s frente a 528 s). Sirve para ver
regresiones antes de la batería del Amiga, que es la que manda (el producto es el Amiga).

Uso: tools/tests_nativo.py [FILTRO...] [-j N] [-v] [--dash RUTA] [--guardar]

Compara la salida con las líneas "# expect-out:" (sin la de memcheck, que solo da el Amiga). Arranca los servidores de
"# emu-server:" como run.py. Los que piden algo del Amiga ("# emu-needs:", "# emu-config:" que no sea solo memoria, o
"# solo-amiga") se saltan, menos los que dicen "# tambien-linux". Lo que falla aquí puede ser propio de Linux: se mira en el Amiga antes de darlo por roto.
Una línea de la salida vale en UTF-8 y en Latin-1 (Tachyon guarda los textos en Latin-1 y el Amiga los escribe así). En un
test, "# linux-out: 3 texto" es lo que se espera aquí en la línea 3 si aquí es otra cosa, y "# linux-latin1" pide que
los acentos de sus propios textos vayan en Latin-1, como los de una página (en el Amiga van siempre así). Con
"# linux-lib: SDL3" se enlaza además esa biblioteca (el sonido de los vídeos, en un test sin ventana ni sonido propios).

Los tests/test_*.py prueban el navegador entero, sin pantalla: lo compilan ellos y dicen con su código si pasan.

Los ejecutables van a ~/.cache/tachyon/tests_nativo/ (no a /tmp, que va en RAM: cada pasada son ~700 MB) y se borran
al acabar o, si se cortó, en la pasada siguiente; con --guardar se quedan y se dice dónde."""
import argparse
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import zlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import limpia_tmp
import turnos
import servidores_prueba

ROOT = Path(__file__).resolve().parent.parent
# Dash 3 (./dash --linux): ~/Projects/dash; donde aún tiene su nombre de antes, ~/Projects/FreeMEMLang
DASH_DEF = next((d for d in (Path.home() / "Projects/dash/dash", Path.home() / "Projects/FreeMEMLang/dash")
                 if d.exists()), Path.home() / "Projects/dash/dash")


def directives(src: Path, key: str):
    tag = f"# {key}:"
    return [l.split(tag, 1)[1].strip() for l in src.read_text().splitlines() if l.strip().startswith(tag)]


def solo_memoria(t: Path) -> bool:
    """¿Lo que pide del emulador es solo más memoria? Aquí sobra"""
    piezas = [x.strip() for c in directives(t, "emu-config") for x in c.replace("\\n", ";").split(";")]
    return all(not x or x.split("=")[0].strip() in ("fast_memory", "zorro_iii_memory", "chip_memory", "slow_memory") for x in piezas)


def en_latin1(texto: str) -> str:
    """Los acentos de los textos entre comillas, con str_char: así no pasan por UTF-8"""
    def uno(m):
        s = m.group(0)
        if s.isascii():
            return s
        return "(" + re.sub(r"[\x80-\xff]", lambda x: '" + str_char(%d) + "' % ord(x.group(0)), s) + ")"
    r = []
    for linea in texto.splitlines():
        r.append(linea if linea.lstrip().startswith("#") else re.sub(r'"(?:[^"\\]|\\.)*"', uno, linea))
    return "\n".join(r) + "\n"


def carpeta(salida: Path) -> Path:
    """tests/ tal cual, con enlaces, salvo cuadro.iff, que es la misma imagen en PNG con su nombre: en el Amiga los IFF los
    abre el sistema (datatypes) y aquí no hay quien; lo que miran las pruebas (tamaños, carga, fondos) es lo mismo"""
    d = salida / "tests"
    (d / "pages").mkdir(parents=True)
    (salida / "third_party").symlink_to(ROOT / "third_party")      # (servers/http.py: /signos.ttf)
    for f in (ROOT / "tests").iterdir():
        if f.name == "servers":       # (sirven los ficheros de ../pages: los de aquí)
            shutil.copytree(f, d / f.name, ignore=shutil.ignore_patterns("__pycache__"))
        elif f.name != "pages":
            (d / f.name).symlink_to(f)
    for f in (ROOT / "tests" / "pages").iterdir():
        if f.name != "cuadro.iff":
            (d / "pages" / f.name).symlink_to(f)
    b = (ROOT / "tests" / "pages" / "cuadro.iff").read_bytes()    # (8x4, un plano, dos colores)
    colores, puntos = b[b.index(b"CMAP") + 8:][:6], b[b.index(b"BODY") + 8:]

    def trozo(tipo, datos):
        return struct.pack(">I", len(datos)) + tipo + datos + struct.pack(">I", zlib.crc32(tipo + datos))
    filas = b"".join(bytes([0, puntos[y * 2]]) for y in range(4))
    (d / "pages" / "cuadro.iff").write_bytes(b"\x89PNG\r\n\x1a\n" + trozo(b"IHDR", struct.pack(">IIBBBBB", 8, 4, 1, 3, 0, 0, 0))
                                            + trozo(b"PLTE", colores) + trozo(b"IDAT", zlib.compress(filas)) + trozo(b"IEND", b""))
    return d


def lineas(b: bytes):
    r = []
    for x in b.replace(b"\r", b"").split(b"\n"):
        try:
            r.append(x.decode("utf-8"))
        except UnicodeDecodeError:
            r.append(x.decode("latin-1"))
    if r and r[-1] == "":
        r.pop()
    return r


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("filtros", nargs="*")
    ap.add_argument("-j", type=int, default=os.cpu_count() or 4)
    ap.add_argument("-v", action="store_true")
    ap.add_argument("--dash", default=os.environ.get("DASH_NATIVO", str(DASH_DEF)))
    ap.add_argument("--timeout", type=float, default=120)
    ap.add_argument("--guardar", action="store_true", help="no borrar los ejecutables al acabar")
    args = ap.parse_args()
    t0 = time.time()
    tests = sorted((ROOT / "tests").glob("test_*.dash")) + sorted((ROOT / "tests").glob("test_*.py"))
    if args.filtros:
        tests = [t for t in tests if any(f in t.stem for f in args.filtros)]
    cache = Path.home() / ".cache" / "tachyon"
    cache.mkdir(parents=True, exist_ok=True)
    # (1 GB: en el disco, y también cuando se corta la tanda hay que borrarla)
    salida = Path(tempfile.mkdtemp(prefix="tests_nativo_", dir=cache) if args.guardar else limpia_tmp.carpeta(cache / "tests_nativo"))
    try:
        return _correr(args, t0, tests, salida)
    finally:
        if args.guardar:
            print(f"ejecutables en {salida}")
        else:
            shutil.rmtree(salida, ignore_errors=True)


def _correr(args, t0, tests, salida):
    resultados = {}
    pendientes = []
    aqui = carpeta(salida)
    enteros = [t for t in tests if t.suffix == ".py"]
    for t in tests:
        if t in enteros:
            continue
        texto = t.read_text()
        esperado = [e for e in directives(t, "expect-out") if not e.startswith("memcheck:")]
        if not esperado:
            continue
        pide = directives(t, "emu-needs") and "# tambien-linux" not in texto
        if pide or not solo_memoria(t) or "# solo-amiga" in texto:
            resultados[t.stem] = ("SALTA", "pide algo del Amiga")
            continue
        for d in directives(t, "linux-out"):
            n, _, otra = d.partition(" ")
            esperado[int(n) - 1] = otra
        pendientes.append((t, esperado))

    def compilar(par):
        t, _ = par
        exe = salida / t.stem
        fuente = t
        texto, libs = t.read_text(), directives(t, "linux-lib")
        if "# linux-latin1" in texto or libs:
            fuente = t.with_name(f"zz_nativo_{os.getpid()}_{t.name}")   # (al lado: sus import son relativos)
            if "# linux-latin1" in texto:
                texto = en_latin1(texto)
            if libs:
                pide = salida / f"{t.stem}_libs.c"
                pide.write_text("".join(f'#pragma comment(lib, "{x}")\n' for x in libs))
                texto = texto.replace("\nimport ", f'\n@link "{pide}"\nimport ', 1)
            fuente.write_text(texto)
        try:
            r = subprocess.run([args.dash, "--linux", str(fuente), "-o", str(exe)], capture_output=True, text=True, cwd=ROOT)
        finally:
            if fuente != t:
                fuente.unlink()
        return r.returncode == 0 and exe.exists(), (r.stdout + r.stderr)[-600:]

    with ThreadPoolExecutor(args.j) as ex:
        compilados = list(ex.map(compilar, pendientes))
    # servidores: todos a la vez (cada test usa su puerto)
    servidores = servidores_prueba.arrancar(
        aqui / "servers", [d for (t, _), (ok, _) in zip(pendientes, compilados) if ok for d in directives(t, "emu-server")], cwd=aqui)

    # (nada de lo que abra una prueba llega al escritorio: un xdg-open que no hace nada, por delante en el PATH.
    # test_nombre_shell abría un navegador con el nombre de fichero de su prueba)
    falsos = salida / "sin_escritorio"
    falsos.mkdir(exist_ok=True)
    for orden in ("xdg-open", "gio", "x-www-browser", "sensible-browser"):
        if not (falsos / orden).exists():
            (falsos / orden).write_text("#!/bin/sh\nexit 0\n")
            (falsos / orden).chmod(0o755)

    def ejecutar(par_c):
        (t, esperado), (ok, msg) = par_c
        if not ok:
            return t.stem, ("FAIL", "no compila\n" + msg)
        env = dict(os.environ, SDL_VIDEO_DRIVER="offscreen", PATH=str(falsos) + os.pathsep + os.environ.get("PATH", ""))
        try:
            with turnos.turno() as sitio:
                r = subprocess.run([str(salida / t.stem)], capture_output=True, timeout=args.timeout, cwd=aqui, env=env, pass_fds=sitio)
        except subprocess.TimeoutExpired:
            return t.stem, ("FAIL", "TIMEOUT")
        got = [g for g in lineas(r.stdout) if not g.startswith("memcheck:")]
        if got == esperado and r.returncode == 0:
            return t.stem, ("PASS", "")
        diff = [f"  línea {i + 1}: esperaba {e!r}, sale {g!r}"
                for i, (e, g) in enumerate(zip(esperado + [None] * len(got), got + [None] * len(esperado)))
                if e != g and not (e is None and g is None)]
        return t.stem, ("FAIL", f"RC={r.returncode}\n" + "\n".join(diff[:8]) + ("\n" + r.stderr[-400:].decode(errors="replace") if args.v else ""))

    try:
        with ThreadPoolExecutor(args.j) as ex:
            for nombre, res in ex.map(ejecutar, zip(pendientes, compilados)):
                resultados[nombre] = res
    finally:
        for s in servidores:
            s.kill()
            s.wait()
    # (después, sin las demás a la vez: sus clics van por tiempo)
    for t in enteros:
        try:
            r = subprocess.run([sys.executable, str(t)], capture_output=True, text=True, errors="replace", timeout=args.timeout * 5,
                               env=dict(os.environ, DASH_NATIVO=args.dash, TMPDIR=str(salida)))
            resultados[t.stem] = ("PASS", "") if r.returncode == 0 else ("FAIL", f"RC={r.returncode}\n" + (r.stdout + r.stderr)[-1500:])
        except subprocess.TimeoutExpired:
            resultados[t.stem] = ("FAIL", "TIMEOUT")
    n_pass = n_fail = 0
    for nombre in sorted(resultados):
        estado, msg = resultados[nombre]
        n_pass += estado == "PASS"
        n_fail += estado == "FAIL"
        if estado != "PASS" or args.v:
            primera, _, resto = msg.partition("\n")
            print(f"{estado}  {nombre}: {primera}")
            if estado == "FAIL" and resto:
                print("\n".join("      " + l for l in resto.splitlines()))
    print(f"\n{n_pass}/{n_pass + n_fail} pasan en Linux ({len(resultados) - n_pass - n_fail} saltados; {time.time() - t0:.0f} s)")
    return 1 if n_fail else 0


if __name__ == "__main__":
    limpia_tmp.preparar()
    turnos.sin_dbus()
    sys.exit(main())
