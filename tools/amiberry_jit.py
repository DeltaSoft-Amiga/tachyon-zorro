#!/usr/bin/env python3
"""Ejecuta un programa del Amiga en Amiberry, un 68040 con JIT y 128 MB (el JIT de FS-UAE no compila en este equipo).

    tools/amiberry_jit.py PROGRAMA [--sinjit] -- ARGUMENTOS [, ARGUMENTOS...]
    dash --fpu tests/bench/carga.dash -o carga; tools/amiberry_jit.py carga -- http://127.0.0.1:41200/ 25 tb

Cada grupo de argumentos (separados por una coma suelta) es un arranque. TOPE: segundos por arranque (120)."""
import os
import sys
import tempfile
import time

CASA = os.path.expanduser("~")
DASH = os.environ.get("DASH") or next(d for d in (CASA + "/Projects/dash", CASA + "/Projects/FreeMEMLang")
                                      if os.path.exists(d + "/dash"))
sys.path.insert(0, DASH + "/tools")
os.environ.setdefault("DASH_KICKSTART", CASA + "/Descargas/Telegram Desktop/ks31a1200.rom")
os.environ.setdefault("DASH_EMU_SYS", CASA + "/.cache/dash-emu/sys31")
import emu_run  # noqa: E402
import limpia_tmp  # noqa: E402

limpia_tmp.preparar()

if "--" not in sys.argv[2:]:
    sys.exit(__doc__)
corte = sys.argv.index("--")
programa, opciones = sys.argv[1], sys.argv[2:corte]
grupos = [[]]
for a in sys.argv[corte + 1:]:
    if a == ",":
        grupos.append([])
    else:
        grupos[-1].append(a)

CONFIG = ["cpu_type=68040", "cpu_model=68040", "fpu_model=68040", "cpu_compatible=false", "cpu_24bit_addressing=false",
          "cpu_cycle_exact=false", "cpu_speed=max", "cpu_throttle=0.0", "mmu_model=0", "z3mem_size=128",
          "cachesize=" + ("0" if "--sinjit" in opciones else "16384"), "compfpu=true", "comp_trustbyte=direct",
          "comp_trustword=direct", "comp_trustlong=direct", "comp_trustnaddr=direct", "comp_nf=true", "comp_constjump=true",
          "comp_flushmode=soft", "comp_catchfault=true", "immediate_blits=true", "sound_output=none"]
abrir = emu_run.subprocess.Popen

with tempfile.TemporaryDirectory(prefix="amiberry_run_") as run:   # (su socket, aparte del de otro Amiberry abierto)
    def lanzar(orden, *a, **k):
        if orden and orden[0] == "amiberry":
            for c in CONFIG:
                orden = orden + ["-s", c]
            k["env"] = dict(k.get("env") or os.environ, XDG_RUNTIME_DIR=run)
        return abrir(orden, *a, **k)

    emu_run.subprocess.Popen = lanzar
    for g in grupos:
        t0 = time.time()
        r = emu_run.run_programs([programa], timeout=float(os.environ.get("TOPE", 120)), args=[" ".join(g)], fpu=True,
                                 emulator="amiberry")[0]
        print("==", " ".join(g), f"({time.time() - t0:.0f} s de máquina)")
        print(r.output, flush=True)
