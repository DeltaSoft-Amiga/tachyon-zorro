#!/usr/bin/env python3
"""Test HTTP server for test_http: one route per case (length, chunked, close, UTF-8,
redirects, loop, 404). Usage: http.py PORT [tls|tls-lento|autofirmado]  (tls: HTTPS with a certificate
for 127.0.0.1 signed by the test CA of Dash's tools/emu_sys_amissl.sh; tls-lento: the same, waiting 4 s (or
$TLS_LENTO_S) before the handshake; autofirmado: HTTPS with the self-signed certificate of Dash's
tests/certs/autofirmado_a.pem, which nobody can verify: the accept-after-warning pages)"""
import socketserver
import sys
import threading
import time

PORT = int(sys.argv[1])
CAFE = "café".encode("utf-8")
LARGO = ("".join(f"linea {i} de dashweb\n" for i in range(3000)) + "café").encode("utf-8")
BINARIO = bytes(i * 7 % 256 for i in range(20000))     # every byte value, 0 included


def reply(status, headers, body=b"", raw=None):
    head = f"HTTP/1.1 {status}\r\n" + "".join(f"{k}: {v}\r\n" for k, v in headers) + "\r\n"
    return head.encode("latin-1") + (raw if raw is not None else body)


ROUTES = {
    "/hola": reply("200 OK", [("Content-Type", "text/plain"), ("Content-Length", "4")], b"hola"),
    "/chunked": reply("200 OK", [("Content-Type", "text/html; charset=UTF-8"), ("Transfer-Encoding", "chunked")],
                      raw=b"3\r\nuno\r\n3\r\ndos\r\nA\r\ntres-cuatr\r\n0\r\nX-Fin: si\r\n\r\n"),
    "/utf8": reply("200 OK", [("Content-Type", 'text/html; charset="utf-8"'), ("Content-Length", str(len(CAFE)))], CAFE),
    "/redir": reply("302 Found", [("Location", "/hola"), ("Content-Length", "0")]),
    "/redir2": reply("301 Moved", [("Location", f"http://127.0.0.1:{PORT}/redir"), ("Content-Length", "0")]),
    "/bucle": reply("302 Found", [("Location", "/bucle"), ("Content-Length", "0")]),
    "/estilo.css": reply("200 OK", [("Content-Type", "text/css"), ("Content-Length", "37")],
                         b'@import "imp.css"; p { color: teal }\n'),
    "/imp.css": reply("200 OK", [("Content-Type", "text/css"), ("Content-Length", "20")], b"em { color: olive }\n"),
    "/binario": reply("200 OK", [("Content-Type", "application/octet-stream"),
                                 ("Content-Length", str(len(BINARIO)))], BINARIO),
    "/binario_chunked": reply("200 OK", [("Content-Type", "application/octet-stream"),
                                         ("Transfer-Encoding", "chunked")],
                              raw=b"".join(b"%X\r\n" % len(BINARIO[i:i + 3000]) + BINARIO[i:i + 3000] + b"\r\n"
                                           for i in range(0, len(BINARIO), 3000)) + b"0\r\n\r\n"),
    "/no": reply("404 Not Found", [("Content-Type", "text/plain"), ("Content-Length", "2"),
                                   ("Set-Cookie", "a=1"), ("Set-Cookie", "b=2")], b"no"),
}


CONEXIONES = [0]     # connections served so far (for /conexion)
DATOS = []
MODULOS = []          # /mod/: the ones asked
TARDA = [0, 0, 0]    # /tarda/: being served now, asked, and the most at the same time
CERROJO = threading.Lock()
FRENADAS = {}        # /frenada/: the ones already refused once
CACHE = {}           # /cache/: [times served whole, times "304", the last request headers seen] of each name


def hinchado(nombre, n, hechos={}):
    import os
    import struct
    if (nombre, n) not in hechos:
        raiz = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "pages")
        with open(os.path.join(raiz, os.path.basename(nombre)), "rb") as f:
            b = f.read()
        r, p = [], 0
        while p < len(b):
            largo, tipo = struct.unpack(">I4s", b[p:p + 8])
            atomo = bytearray(b[p:p + largo])
            if tipo == b"moof":
                r.append(struct.pack(">I4s", n, b"free") + bytes(n - 8))
            if tipo == b"sidx":     # (each of its entries is one fragment)
                q = 8 + (28 if atomo[8] else 20)
                for k in range(struct.unpack(">H", atomo[q + 2:q + 4])[0]):
                    e = q + 4 + k * 12
                    atomo[e:e + 4] = struct.pack(">I", struct.unpack(">I", atomo[e:e + 4])[0] + n)
            r.append(bytes(atomo))
            p += largo
        hechos[nombre, n] = b"".join(r)
    return hechos[nombre, n]


class Handler(socketserver.StreamRequestHandler):
    def handle(self):
        # several requests on one connection while the client asks for it (Connection: keep-alive)
        CONEXIONES[0] += 1
        self.conexion = CONEXIONES[0]
        self.peticiones = 0
        self.desde = time.monotonic()       # (when the connection was accepted: /pronto)
        while self.una():
            pass

    def una(self):
        line = self.rfile.readline().decode("latin-1")
        if not line:
            return False
        self.tardo = time.monotonic() - self.desde
        self.peticiones += 1
        length = 0
        seguir = False
        self.acepta = ""
        self.galletas = ""
        self.origen = ""
        self.prueba = ""
        self.tipo = ""
        self.idiomas = "-"
        self.referente = "-"
        self.condicion = "-"
        self.todas = []
        while True:
            header = self.rfile.readline()
            self.todas.append(header)
            if header in (b"\r\n", b"\n", b""):
                break
            if header.lower().startswith(b"content-length:"):
                length = int(header.split(b":", 1)[1])
            if header.lower().startswith(b"cookie:"):
                self.galletas = header.split(b":", 1)[1].strip().decode("latin-1")
            if header.lower().startswith(b"origin:"):
                self.origen = header.split(b":", 1)[1].strip().decode("latin-1")
            if header.lower().startswith(b"if-none-match:"):
                self.condicion = header.split(b":", 1)[1].strip().decode("latin-1")
            if header.lower().startswith(b"x-prueba:"):
                self.prueba = header.split(b":", 1)[1].strip().decode("latin-1")
            if header.lower().startswith(b"content-type:"):
                self.tipo = header.split(b":", 1)[1].strip().decode("latin-1")
            if header.lower().startswith(b"accept-language:"):
                self.idiomas = header.split(b":", 1)[1].strip().decode("latin-1")
            if header.lower().startswith(b"referer:"):
                self.referente = header.split(b":", 1)[1].strip().decode("latin-1")
            if header.lower().startswith(b"accept-encoding:"):
                self.acepta = header.split(b":", 1)[1].strip().decode("latin-1")
            if header.lower().replace(b" ", b"").startswith(b"connection:keep-alive"):
                seguir = True
        body = self.rfile.read(length) if length else b""
        path = line.split(" ")[1] if " " in line else "/"
        if path == "/conexion":     # which connection and which request on it: "c2 r3"
            data = f"c{self.conexion} r{self.peticiones}".encode()
            self.wfile.write(reply("200 OK", [("Content-Length", str(len(data)))], data))
            self.wfile.flush()
            return seguir
        if path == "/cerrar_tras":  # a length-delimited answer and then the server closes (an idle keep-alive)
            self.wfile.write(reply("200 OK", [("Content-Length", "2")], b"ok"))
            self.wfile.flush()
            return False
        self.responder(line, path, body)
        self.wfile.flush()
        return seguir and path != "/cerrar"     # (its body ends when the connection closes)

    def responder(self, line, path, body):
        if path in ("/r307", "/r308", "/r303"):   # una redirección que guarda el método (307, 308) o pasa a GET (303)
            codigo = path[2:]
            self.wfile.write(reply(codigo + " Redirect", [("Location", "/eco"), ("Content-Length", "0")]))
            return
        if path in ("/signos.ttf", "/liberation.ttf"):
            import os
            t = ("signos", "TachyonSignos.ttf") if path == "/signos.ttf" else ("liberation", "LiberationSans-Regular.ttf")
            with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "third_party", *t), "rb") as f:
                b = f.read()
            self.wfile.write(reply("200 OK", [("Content-Type", "font/ttf"), ("Content-Length", str(len(b)))], b))
            return
        if path.startswith("/frenada/"):   # /frenada/S/CSS: 429 with Retry-After: S the first time, then that sheet
            from urllib.parse import unquote
            _, _, s, css = path.split("/", 3)
            if path not in FRENADAS:
                FRENADAS[path] = 1
                self.wfile.write(reply("429 Too Many Requests", [("Retry-After", s), ("Content-Length", "0")]))
                return
            css = unquote(css).encode()
            self.wfile.write(reply("200 OK", [("Content-Type", "text/css"), ("Content-Length", str(len(css)))], css))
            return
        if path.startswith("/hinchado/"):  # /hinchado/N/NAME?...&range=A-B (as YouTube): that fragmented MP4 of tests/pages
            # with N bytes of nothing (a free atom) before each fragment; without a range, only its size
            import re
            _, _, n, nombre = path.split("?")[0].split("/")
            datos = hinchado(nombre, int(n))
            r = re.search(r"[?&]range=(\d+)-(\d+)", path)
            datos = datos[int(r[1]):int(r[2]) + 1] if r else str(len(datos)).encode()
            self.wfile.write(reply("200 OK", [("Content-Length", str(len(datos)))], datos))
            return
        if path.startswith("/cache/"):     # /cache/NAME?h=Header:+value&h=...&estado=200&cuerpo=x: those headers and the body
            # "NAME v1", "NAME v2"... (each time it is served whole; binary with &bin=1); 304 when its ETag is the asked
            # one. /cache_cuenta/NAME: "whole not_modified"
            import time
            import urllib.parse
            from email.utils import formatdate
            nombre, _, q = path[7:].partition("?")
            q = urllib.parse.parse_qs(q)
            c = CACHE.setdefault(nombre, [0, 0])
            cab = [tuple(x.split(": ", 1)) for x in q.get("h", [])]
            cab = [(k, formatdate(time.time() + int(v[1:]), usegmt=True) if v[:1] == "@" else v) for k, v in cab]
            etag = [v for k, v in cab if k.lower() == "etag"]
            if etag and etag[0] == self.condicion:
                c[1] += 1
                self.wfile.write(reply("304 Not Modified", cab + [("X-Vez", str(c[1]))]))
                return
            c[0] += 1
            cuerpo = f"{nombre} v{c[0]}".encode()
            if "bin" in q:
                cuerpo += bytes(range(256)) * 4
            if "fich" in q:        # (&fich=NAME: that file of tests/pages)
                import os
                raiz = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "pages")
                with open(os.path.join(raiz, os.path.basename(q["fich"][0])), "rb") as f:
                    cuerpo = f.read()
            self.wfile.write(reply(q.get("estado", ["200"])[0] + " X", cab + [("Content-Length", str(len(cuerpo)))], cuerpo))
            return
        if path.startswith("/cache_cuenta/"):
            c = CACHE.get(path[14:], [0, 0])
            cuerpo = f"{c[0]} {c[1]}".encode()
            self.wfile.write(reply("200 OK", [("Content-Type", "text/plain"), ("Cache-Control", "no-store"),
                                              ("Content-Length", str(len(cuerpo)))], cuerpo))
            return
        if path == "/cerrar":       # no length: the body ends when the connection closes
            self.wfile.write(b"HTTP/1.0 200 OK\r\nContent-Type: text/plain\r\n\r\n" + b"z" * 5000)
            return
        if path == "/lento":        # half the body, a pause, the other half: progress can be seen
            import time
            self.wfile.write(b"HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: 2000\r\n\r\n" + b"a" * 1000)
            self.wfile.flush()
            time.sleep(1.5)
            self.wfile.write(b"b" * 1000)
            return
        if path.startswith("/tarda/"):     # N.css and N.js after 1.5 s; varios.js imports four of them; cuenta: how many
            import time                    # were asked and how many at the same time, and starts again
            nombre = path[7:].split("?")[0]
            if nombre == "cuenta":
                data = f"{TARDA[1]} pedidas, {TARDA[2]} a la vez".encode()
                TARDA[:] = [0, 0, 0]
                self.wfile.write(reply("200 OK", [("Content-Type", "text/plain"), ("Content-Length", str(len(data)))], data))
                return
            with CERROJO:
                TARDA[0] += 1
                TARDA[1] += 1
                TARDA[2] = max(TARDA[2], TARDA[0])
            time.sleep(1.5)                # (0.3 was not enough for a slow Amiga to ask for the four)
            with CERROJO:
                TARDA[0] -= 1
            n, _, tipo = nombre.partition(".")
            if nombre == "varios.js":
                data = "".join(f"import {{ n as n{i} }} from './{i}.js'; " for i in range(1, 5)) + "export default n1 + n2 + n3 + n4;"
            elif tipo == "css":
                data = f"#c{n} {{ z-index: {n} }}"
            else:
                data = f"export const n = {n};"
            data = data.encode()
            self.wfile.write(reply("200 OK", [("Content-Type", "text/css" if tipo == "css" else "text/javascript"),
                                              ("Content-Length", str(len(data)))], data))
            return
        if path.startswith("/pronto"):     # did the request come as soon as the connection opened, or after the client
            data = b"pronto" if self.tardo < 0.4 else b"tarde"       # looked at it again? (test_http_pronto)
            self.wfile.write(reply("200 OK", [("Content-Length", str(len(data)))], data))
            return
        if path.startswith("/mudo"):       # accepts the request and never answers (a stuck one; tarea 68)
            import time
            time.sleep(20)
            return
        if path.startswith("/gotas"):      # a body that comes a byte at a time, every 0.5 s (tarea 68)
            import time
            self.wfile.write(b"HTTP/1.1 200 OK\r\nContent-Type: text/css\r\nContent-Length: 100000\r\n\r\n")
            self.wfile.flush()
            for _ in range(40):
                time.sleep(0.5)
                self.wfile.write(b"a")
                self.wfile.flush()
            return
        if path.startswith("/goteo/"):     # a file of tests/pages: 64 KB, a pause, the rest (a video that starts
            import os                      # playing while it downloads; GOTEO_S seconds, 3 by default)
            import time
            f = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "pages", os.path.basename(path))
            if os.path.isfile(f):
                data = open(f, "rb").read()
                self.wfile.write(reply("200 OK", [("Content-Type", "video/mp4"), ("Content-Length", str(len(data)))],
                                       data[:65536]))
                self.wfile.flush()
                time.sleep(float(os.environ.get("GOTEO_S", "3")))
                self.wfile.write(data[65536:])
                return
        if path.startswith("/act/"):       # a pretend GitHub for the updater (lib/actualizar.dash): the releases
            import gzip, os                    # (v9.9.0-alfa first) and its Tachyon.gz, a tiny hunk file with a $VER;
            exe = b"\x00\x00\x03\xf3" + b"\x00" * 60 + b"$VER: Tachyon 9.9.0-alfa (1.1.2030)\x00" + b"x" * 200
            if "-os4" in path or "-mos" in path:   # (the PowerPC ones: Tachyon-os4.gz, Tachyon-mos.gz, an ELF)
                exe = b"\x7fELF\x01\x02\x01" + b"\x00" * 9 + b"\x00\x02\x00\x14" + b"\x00" * 44 + exe[64:]
            if os.environ.get("ACT_EXE"):          # (or a real one, to try Reiniciar)
                exe = open(os.environ["ACT_EXE"], "rb").read()
            # each Tachyon.gz with its Tachyon.gz.sig, signed with the test key (seed 11...11; tests/test_actualizar.dash)
            def gz_de(p):
                d = bytearray(gzip.compress(exe, mtime=0))
                if "roto" in p:
                    d[-6] ^= 0x55
                return bytes(d)
            if path in ("/act/releases", "/act/roto/releases", "/act/falsa/releases"):   # roto: bad CRC; falsa: bad signature
                base = f"http://127.0.0.1:{PORT}" + ("/act/roto" if "roto" in path else "/act/falsa" if "falsa" in path else "/act")
                data = ('[{"url":"x","tag_name":"v9.9.0-alfa","draft":false,"prerelease":true,"assets":['
                        '{"name":"tachyon.lha","browser_download_url":"' + base + '/tachyon.lha"},'
                        '{"name":"Tachyon.gz","browser_download_url":"' + base + '/Tachyon.gz"},'
                        '{"name":"Tachyon.gz.sig","browser_download_url":"' + base + '/Tachyon.gz.sig"},'
                        '{"name":"Tachyon-os4.gz","browser_download_url":"' + base + '/Tachyon-os4.gz"},'
                        '{"name":"Tachyon-os4.gz.sig","browser_download_url":"' + base + '/Tachyon-os4.gz.sig"},'
                        '{"name":"Tachyon-mos.gz","browser_download_url":"' + base + '/Tachyon-mos.gz"},'
                        '{"name":"Tachyon-mos.gz.sig","browser_download_url":"' + base + '/Tachyon-mos.gz.sig"},'
                        '{"name":"Tachyon-espanol.catalog","browser_download_url":"' + base + '/Tachyon-espanol.catalog"}],"body":"a"},'
                        '{"url":"y","tag_name":"v0.4.0-alfa","assets":[]}]').encode()
                kind = "application/json; charset=utf-8"
            elif path.endswith("/Tachyon-espanol.catalog"):     # (a catalog: an IFF FORM CTLG with its LANG, as GitHub
                import struct                                  # names it: without accents; also /act/v<version>/...)
                lang = "español".encode("latin-1") + b"\0"
                body = b"CTLG" + b"LANG" + struct.pack(">I", len(lang)) + lang
                data, kind = b"FORM" + struct.pack(">I", len(body)) + body, "application/octet-stream"
            elif path.endswith(".catalog"):
                self.wfile.write(reply("404 Not Found", [("Content-Length", "0")], b""))
                return
            elif path.endswith(".gz"):
                data, kind = gz_de(path), "application/octet-stream"
            elif path.endswith(".gz.sig"):
                from cryptography.hazmat.primitives.asymmetric import ed25519
                k = ed25519.Ed25519PrivateKey.from_private_bytes(bytes.fromhex("11" * 32))
                firmado = gz_de(path) if "falsa" not in path else b"otra cosa"
                data, kind = (k.sign(firmado).hex() + "\n").encode(), "text/plain"
            else:
                data, kind = b"", "text/plain"
            self.wfile.write(reply("200 OK", [("Content-Type", kind), ("Content-Length", str(len(data)))], data))
            return
        if path.startswith("/acid3/"):     # tests/pages/acid3 (Acid3, tarea 41c) con los tipos de acid3.acidtests.org
            import os
            nombre = os.path.basename(path.split("?")[0]) or "index.html"
            f = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "pages", "acid3", nombre)
            if os.path.isfile(f):
                data = open(f, "rb").read()
                tipos = {"empty.png": "image/png", "support-c.png": "image/png", "empty.txt": "text/plain; charset=utf-8",
                         "empty.xml": "application/xml;charset=utf-8", "svg.xml": "image/svg+xml", "xhtml.1": "text/xml",
                         "xhtml.2": "text/xml", "xhtml.3": "text/xml", "font.svg": "image/svg+xml",
                         "font.ttf": "application/x-truetype-font"}
                kind = tipos.get(nombre, "text/html; charset=utf-8")
                self.wfile.write(reply("200 OK", [("Content-Type", kind), ("Content-Length", str(len(data)))], data))
                return
        if path.startswith("/scr/"):       # small scripts and modules (test_scripts_avisos)
            js, nombre = "text/javascript", path[5:]
            cosas = {"a.js": (js, "f('corre a')"), "x.js": ("application/x-javascript", "f('corre x')"),
                     "roto.js": (js, "f('corre roto'); throw new Error('fallo')"), "sintaxis.js": (js, "esto no es js"),
                     "vacio.js": (js, ""), "m1.js": (js, "f('modulo 1 ' + (this === undefined)); export const n = 1;"),
                     "m2.js": (js, "import { n } from './m1.js'; f('modulo 2 ' + n);"),
                     "m3.js": (js, "import './nohay.js'; f('modulo 3');"), "m4.js": (js, "throw new Error('fallo de modulo')"),
                     "pagina.js": ("text/html", "<p>no es un modulo"), "d.json": ("application/json", "\ufeff{\"a\": \"\u00f1\"}"),
                     "e.css": ("text/css", "p { color: red }"), "t.txt": ("text/plain", "hola")}
            if nombre in cosas:
                data = cosas[nombre][1].encode("utf-8")
                self.wfile.write(reply("200 OK", [("Content-Type", cosas[nombre][0]), ("Content-Length", str(len(data)))], data))
            else:
                self.wfile.write(reply("404 Not Found", [("Content-Type", "text/html"), ("Content-Length", "2")], b"no"))
            return
        if path.startswith("/pages/"):     # files of tests/pages
            import os
            f = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "pages", os.path.basename(path))
            if os.path.isfile(f):
                data = open(f, "rb").read()
                kinds = {".css": "text/css", ".png": "image/png", ".gif": "image/gif", ".iff": "image/x-ilbm",
                         ".jpg": "image/jpeg", ".txt": "text/plain", ".ttf": "font/ttf",
                         ".readme": "text/plain"}
                kind = kinds.get(os.path.splitext(f)[1], "text/html; charset=utf-8")
                self.wfile.write(reply("200 OK", [("Content-Type", kind), ("Content-Length", str(len(data)))], data))
                return
        if path == "/sin_signos.ttf":      # VeraMono without "-", ".", "," and the hard space, as the icon fonts
            import os
            f = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "pages", "VeraMono.ttf")
            data = sin_letras(open(f, "rb").read(), (44, 45, 46, 160))
            self.wfile.write(reply("200 OK", [("Content-Type", "font/ttf"), ("Content-Length", str(len(data)))], data))
            return
        if path.startswith("/woff/"):      # the .ttf of tests/pages as WOFF 1.0, made now (not kept in the repo)
            import os
            f = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "pages",
                             os.path.splitext(os.path.basename(path))[0] + ".ttf")
            if os.path.isfile(f):
                data = woff(open(f, "rb").read())
                self.wfile.write(reply("200 OK", [("Content-Type", "font/woff"), ("Content-Length", str(len(data)))], data))
                return
        if path == "/eco_idioma":   # the Accept-Language it sent ("-" without one)
            data = self.idiomas.encode("latin-1")
            self.wfile.write(reply("200 OK", [("Content-Length", str(len(data)))], data))
            return
        if path == "/eco_referente":   # the Referer it sent ("-" without one)
            data = self.referente.encode("latin-1")
            self.wfile.write(reply("200 OK", [("Content-Length", str(len(data)))], data))
            return
        if path == "/salto_referente":   # a redirect to it
            self.wfile.write(reply("302 Found", [("Location", "/eco_referente"), ("Content-Length", "0")]))
            return
        if path.split("?")[0] == "/eco":   # what the client sent, to check the request (and a POST's body)
            data = line.encode("latin-1") + body
            self.wfile.write(reply("200 OK", [("Content-Length", str(len(data)))], data))
            return
        if path.startswith("/comprimido/"):     # LARGO compressed as asked (gzip, gzip_chunked, deflate,
            import gzip                         # deflate_crudo) if the request accepts gzip; if not, as is
            import zlib
            modo = path.split("/")[2]
            data, cabeceras = LARGO, [("Content-Type", "text/plain; charset=utf-8")]
            if modo == "gzip_grande":           # 600 KB que comprimidos ocupan mucho menos de su cuarta parte
                data = b"linea de dashweb\n" * 36000 + "café".encode("utf-8")
            if "gzip" in self.acepta:
                if modo.startswith("gzip"):
                    data = gzip.compress(data, mtime=0)
                    data = data[:3] + bytes([data[3] | 8]) + data[4:10] + b"largo.txt\0" + data[10:]   # with FNAME
                    cabeceras.append(("Content-Encoding", "gzip"))
                elif modo == "deflate":
                    data = zlib.compress(LARGO)
                    cabeceras.append(("Content-Encoding", "deflate"))
                else:
                    o = zlib.compressobj(wbits=-15)
                    data = o.compress(LARGO) + o.flush()
                    cabeceras.append(("Content-Encoding", "deflate"))
            if modo == "gzip_chunked":
                cabeceras.append(("Transfer-Encoding", "chunked"))
                raw = b"".join(b"%X\r\n" % len(data[i:i + 700]) + data[i:i + 700] + b"\r\n"
                               for i in range(0, len(data), 700)) + b"0\r\n\r\n"
                self.wfile.write(reply("200 OK", cabeceras, raw=raw))
            else:
                self.wfile.write(reply("200 OK", cabeceras + [("Content-Length", str(len(data)))], data))
            return
        if path == "/galletas/dar":     # cookies: one for the session, one that lasts, one for another path, a
            cab = [("Content-Length", "2"),  # Secure one (not over http) and a redirect that sets one more
                   ("Set-Cookie", "sesion=abc; Path=/"),
                   ("Set-Cookie", "dura=1; Path=/; Expires=Wed, 21 Oct 2099 07:28:00 GMT; HttpOnly"),
                   ("Set-Cookie", "otra=2; Path=/otra"),
                   ("Set-Cookie", "segura=3; Path=/; Secure")]
            self.wfile.write(reply("200 OK", cab, b"ok"))
            return
        if path == "/galletas/corta":   # half an hour by the server's clock, 25 years behind: kept (and one already
            self.wfile.write(reply("200 OK", [("Content-Length", "2"),      # expired by that same clock: not)
                                              ("Date", "Tue, 02 Jan 2001 10:00:00 GMT"),
                                              ("Set-Cookie", "corta=1; Path=/corta; Expires=Tue, 02 Jan 2001 10:30:00 GMT"),
                                              ("Set-Cookie", "vieja=1; Path=/corta; Expires=Tue, 02 Jan 2001 09:59:00 GMT")], b"ok"))
            return
        if path == "/galletas/borrar":  # Max-Age=0 removes one
            self.wfile.write(reply("200 OK", [("Content-Length", "2"), ("Set-Cookie", "sesion=; Max-Age=0; Path=/")], b"ok"))
            return
        if path == "/galletas/salto":   # a redirect that sets a cookie on the way
            self.wfile.write(reply("302 Found", [("Location", "/galletas/ver"), ("Content-Length", "0"),
                                                 ("Set-Cookie", "salto=si; Path=/")]))
            return
        if path.startswith("/galletas/ver") or path.startswith("/otra"):     # the Cookie header the client sent
            data = self.galletas.encode("latin-1")
            self.wfile.write(reply("200 OK", [("Content-Length", str(len(data)))], data))
            return
        if path == "/eco_js":       # what the JavaScript sent (XMLHttpRequest, fetch), as JSON (with a non-ASCII letter)
            import json
            data = json.dumps({"metodo": line.split(" ")[0], "prueba": self.prueba, "tipo": self.tipo,
                               "cuerpo": body.decode("utf-8", "replace"), "letra": "ñ"}, ensure_ascii=False).encode("utf-8")
            self.wfile.write(reply("200 OK", [("Content-Type", "application/json; charset=utf-8"),
                                              ("X-Respuesta", "si"), ("Content-Length", str(len(data)))], data))
            return
        if path.startswith("/eco_crudo"):   # the headers that came, as they came, and the body, byte by byte (test_fetch_red)
            data = b"".join(self.todas) + body
            self.wfile.write(reply("200 OK", [("Content-Type", "application/octet-stream"),
                                              ("Content-Length", str(len(data)))], data))
            return
        if path == "/imagen.js":            # a script that says it is an image: it does not run (test_fetch_red)
            data = b"corrio = true;"
            self.wfile.write(reply("200 OK", [("Content-Type", "image/gif"), ("Content-Length", str(len(data)))], data))
            return
        if path == "/salto_eco":            # a redirect to /eco_crudo
            self.wfile.write(reply("302 Found", [("Location", "/eco_crudo"), ("Content-Length", "0")], b""))
            return
        if path in ("/cors_eco", "/sin_cors_eco"):   # the cookies that came, with or without Access-Control-Allow-Origin: *
            data = ("galletas=" + self.galletas).encode("latin-1")    # (tests/test_seguridad.dash)
            cab = [("Content-Length", str(len(data)))]
            if path == "/cors_eco":
                cab.append(("Access-Control-Allow-Origin", "*"))
            self.wfile.write(reply("200 OK", cab, data))
            return
        if path.startswith("/datos/"):      # (test_datos_red) what each request carried: "GET /datos/x [cookies] [Origin] [X-Prueba]"
            nombre = path[7:].split("?")[0]     # /datos/pedidos: all of them, and starts again
            if nombre == "pedidos":
                data = "\n".join(DATOS).encode("latin-1")
                DATOS.clear()
                self.wfile.write(reply("200 OK", [("Content-Type", "text/plain"), ("Content-Length", str(len(data)))], data))
                return
            DATOS.append(f"{line.split(' ')[0]} {nombre} [{self.galletas}] [{self.origen}] [{self.prueba}]")
            cab = [("Set-Cookie", "oculta=1; HttpOnly; Path=/oculta"), ("X-Suya", "a"), ("X-Expuesta", "b"), ("Content-Type", "text/plain")]
            if nombre.startswith("pone"):       # one without SameSite and one that says None without being Secure
                cab = [("Set-Cookie", "ajena=1; Path=/"), ("Set-Cookie", "todas=1; Path=/; SameSite=None"), ("Content-Type", "text/css")]
            if not nombre.startswith("cerrado"):
                cab += [("Access-Control-Allow-Origin", "*"), ("Access-Control-Expose-Headers", "X-Expuesta")]
            if line.startswith("OPTIONS") and nombre.startswith("deja"):
                cab += [("Access-Control-Allow-Methods", "PUT"), ("Access-Control-Allow-Headers", "x-prueba")]
            data = b"1;" if nombre == "script" else b"ok"
            if nombre.startswith("marco"):
                cab[3] = ("Content-Type", "text/html")
                data = (b"<body onstorage=\"top.corrio += ' storage'\"><p id=p onclick=\"top.corrio += ' onclick'\">x</p>"
                        b"<a id=a href=\"javascript:top.corrio += ' enlace'\">y</a><script>top.corrio += ' script'</script>"
                        b"<iframe srcdoc=\"<script>top.corrio += ' dentro'</script>\"></iframe></body>")
            if nombre.startswith("lleno"):      # (test_marcos_red) /datos/lleno?http://.../datos/xx-: a page with a bit of everything from there
                cab[3] = ("Content-Type", "text/html")
                data = ("<!DOCTYPE html><link rel=stylesheet href='{0}hoja'><style>@import url('{0}import'); div {{ background: url('{0}fondo'); "
                        "width: 9px; height: 9px }}</style><div></div><img src='{0}img' width=9 height=9><iframe src='{0}dentro'></iframe>"
                        "<a href='{0}enlace'>x</a>").format(path.split("?", 1)[1]).encode("latin-1")
            if nombre.endswith(("-dentro", "-enlace", "-pagina")):
                cab[3] = ("Content-Type", "text/html")
            elif nombre.endswith(("-hoja", "-import")):
                cab[3] = ("Content-Type", "text/css")
            self.wfile.write(reply("200 OK", cab + [("Content-Length", str(len(data)))], data))
            return
        if path.startswith("/mod/"):        # JavaScript modules that export the cookies and the Origin they were asked with:
            nombre = path[5:].split("?")[0]     # libre (Access-Control-Allow-Origin: *), eco (the one of the page) and
            if nombre == "pedidos":             # cerrado (none); pedidos: which were asked, and starts again
                data = (" ".join(sorted(MODULOS)) or "ninguno").encode()
                MODULOS.clear()
                self.wfile.write(reply("200 OK", [("Content-Type", "text/plain"), ("Content-Length", str(len(data)))], data))
                return
            MODULOS.append(nombre)
            data = (f"export const v = '{nombre} [{self.galletas}] [{self.origen}]'; globalThis.corrio = (globalThis.corrio || '')"
                    f" + ' {nombre}';").encode("latin-1")
            if nombre.startswith("clasico"):
                data = b"globalThis.clasico = 1;"
            cab = [("Content-Type", "text/javascript"), ("Content-Length", str(len(data)))]
            if nombre.startswith("libre"):
                cab.append(("Access-Control-Allow-Origin", "*"))
            if nombre.startswith("eco") and self.origen:
                cab.append(("Access-Control-Allow-Origin", self.origen))
            self.wfile.write(reply("200 OK", cab, data))
            return
        if path.startswith("/trozo/"):      # a chunk that says it has <hex> bytes and does not (test_http_malo)
            self.wfile.write(reply("200 OK", [("Transfer-Encoding", "chunked"), ("Connection", "close")],
                                   raw=b"5\r\nhola \r\n" + path[7:].encode() + b"\r\nadios"))
            return False
        if path == "/grande":       # 300 KB without Content-Length (test_http_malo, with a small red_max_bytes)
            try:
                self.wfile.write(reply("200 OK", [("Connection", "close")], b"x" * 307200))
            except OSError:
                pass
            return False
        if path == "/bomba":        # 512 KB of zeros in 500 bytes of gzip (test_http_malo, with a small red_max_bytes)
            import gzip
            data = gzip.compress(bytes(512 << 10))
            self.wfile.write(reply("200 OK", [("Content-Encoding", "gzip"), ("Content-Length", str(len(data)))], data))
            return
        if path == "/acepta":       # the Accept-Encoding the client sent
            data = self.acepta.encode("latin-1")
            self.wfile.write(reply("200 OK", [("Content-Length", str(len(data)))], data))
            return
        if path == "/tras_post" and line.startswith("POST"):   # 303 to a GET, as after a form
            self.wfile.write(reply("303 See Other", [("Location", "/eco?visto=1"), ("Content-Length", "0")]))
            return
        self.wfile.write(ROUTES.get(path, ROUTES["/no"]))


def sin_letras(data, quitar):
    """The TrueType with another cmap: a (3, 1) format 4 table, one segment per letter of Latin-1, without those."""
    import struct
    tabla = {}
    n = struct.unpack(">H", data[4:6])[0]
    for i in range(n):
        tag, _, pos, _ = struct.unpack(">4sIII", data[12 + 16 * i:28 + 16 * i])
        if tag == b"cmap":
            entrada, cmap = 12 + 16 * i, pos
    for i in range(struct.unpack(">H", data[cmap + 2:cmap + 4])[0]):
        plat, enc, off = struct.unpack(">HHI", data[cmap + 4 + 8 * i:cmap + 12 + 8 * i])
        if (plat, enc) == (3, 1):
            s = cmap + off
    x2 = struct.unpack(">H", data[s + 6:s + 8])[0]
    w = lambda p: struct.unpack(">H", data[p:p + 2])[0]
    for i in range(0, x2, 2):
        fin, ini, suma, en = w(s + 14 + i), w(s + 16 + x2 + i), w(s + 16 + 2 * x2 + i), s + 16 + 3 * x2 + i
        for c in range(ini, min(fin, 255) + 1):
            g = (c + suma) % 65536 if w(en) == 0 else w(en + w(en) + 2 * (c - ini))
            if g and w(en):
                g = (g + suma) % 65536
            if g and c not in quitar:
                tabla[c] = g
    cs = sorted(tabla) + [65535]
    sub = struct.pack(">%dH" % len(cs), *cs) + b"\0\0" + struct.pack(">%dH" % len(cs), *cs)
    sub += struct.pack(">%dH" % len(cs), *[(tabla.get(c, 0) - c) % 65536 for c in cs]) + b"\0\0" * len(cs)
    sub = struct.pack(">7H", 4, 14 + len(sub), 0, 2 * len(cs), 0, 0, 0) + sub
    nueva = struct.pack(">HHHHI", 0, 1, 3, 1, 12) + sub
    data += b"\0" * (-len(data) % 4)
    return data[:entrada + 8] + struct.pack(">II", len(data), len(nueva)) + data[entrada + 16:] + nueva


def woff(ttf: bytes) -> bytes:
    """A TrueType font as WOFF 1.0: the same tables, each one with zlib if that makes it smaller"""
    import struct, zlib
    flavor, n = struct.unpack(">IH", ttf[:6])
    tablas = []
    for i in range(n):
        tag, suma, off, largo = struct.unpack(">4sIII", ttf[12 + 16 * i:28 + 16 * i])
        tablas.append((tag, suma, ttf[off:off + largo]))
    pad = lambda b: b + b"\0" * (-len(b) % 4)
    total = 12 + 16 * n + sum(len(pad(t[2])) for t in tablas)
    cuerpo, directorio = b"", b""
    inicio = 44 + 20 * n
    for tag, suma, datos in tablas:
        z = zlib.compress(datos)
        guardado = z if len(z) < len(datos) else datos
        directorio += struct.pack(">4sIIII", tag, inicio + len(cuerpo), len(guardado), len(datos), suma)
        cuerpo += pad(guardado)
    largo = inicio + len(cuerpo)
    return struct.pack(">4sIIHHIHHIIIII", b"wOFF", flavor, largo, n, 0, total, 1, 0, 0, 0, 0, 0, 0) + directorio + cuerpo


def tls_context():
    import os
    import ssl
    import subprocess
    import tempfile
    from pathlib import Path
    ca = Path(os.path.expanduser("~/.cache/dash-amissl/testca"))
    # (el certificado y su clave ya no hacen falta en el disco una vez leídos)
    with tempfile.TemporaryDirectory(prefix="dashweb_tls_") as d:
        tmp = Path(d)
        subprocess.run(["openssl", "req", "-newkey", "rsa:2048", "-nodes", "-subj", "/CN=localhost",
                        "-keyout", tmp / "srv.key", "-out", tmp / "srv.csr"], check=True, capture_output=True)
        (tmp / "ext.cnf").write_text("subjectAltName=DNS:localhost,IP:127.0.0.1\n")
        subprocess.run(["openssl", "x509", "-req", "-in", tmp / "srv.csr", "-CA", ca / "ca.pem", "-CAkey", ca / "ca.key",
                        "-CAcreateserial", "-CAserial", tmp / "ca.srl", "-days", "2", "-extfile", tmp / "ext.cnf",
                        "-out", tmp / "srv.pem"], check=True, capture_output=True)
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.load_cert_chain(tmp / "srv.pem", tmp / "srv.key")
    return context


def tls_autofirmado():
    """the self-signed certificate (and key) of Dash's tests: always the same fingerprint, 92:86:4C:..."""
    import os
    import ssl
    from pathlib import Path
    # (Dash en ~/Projects/dash, o en ~/Projects/FreeMEMLang donde aún tiene su nombre de antes, como tests/run.py)
    dirs = [Path.home() / "Projects" / d for d in ("dash", "FreeMEMLang")]
    dash = Path(os.environ.get("DASH", next((d for d in dirs if (d / "dash").exists()), dirs[0])))
    pem = dash / "tests" / "certs" / "autofirmado_a.pem"
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(pem)
    return context


class TLSServer(socketserver.ThreadingTCPServer):
    # the handshake goes in the connection's thread: with "tls-lento" it waits TLS_LENTO seconds first
    def get_request(self):
        sock, addr = super().get_request()
        return CONTEXT.wrap_socket(sock, server_side=True, do_handshake_on_connect=False), addr

    def handle_error(self, request, client_address):
        pass


class TLSHandler(Handler):
    def setup(self):
        if TLS_LENTO:
            time.sleep(TLS_LENTO)
        self.request.do_handshake()
        super().setup()


socketserver.ThreadingTCPServer.allow_reuse_address = True
if len(sys.argv) > 2 and sys.argv[2] in ("tls", "tls-lento", "autofirmado"):
    import time
    import os
    TLS_LENTO = float(os.environ.get("TLS_LENTO_S", "4")) if sys.argv[2] == "tls-lento" else 0
    CONTEXT = tls_autofirmado() if sys.argv[2] == "autofirmado" else tls_context()
    TLSServer(("127.0.0.1", PORT), TLSHandler).serve_forever()
else:
    socketserver.ThreadingTCPServer(("127.0.0.1", PORT), Handler).serve_forever()
