"""Scripts de otro origen, sin Access-Control-Allow-Origin, para test_jsdom_script_ajeno y test_jsdom_script_ajeno_no.
    python3 guiones.py PUERTO"""
import sys, time

sys.path.pop(0)      # (tests/servers/http.py taparía al http de Python)
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

JS = "text/javascript"
QUE = {  # tipo, segundos, cuerpo, más cabeceras
    "/lento.js": (JS, 0.8, b"orden.push('lento');", {}),
    "/rapido.js": (JS, 0, b"orden.push('rapido');", {}),
    "/suelto.js": (JS, 0, b"orden.push('suelto');", {}),
    "/latin.js": (JS + "; charset=ISO-8859-1", 0, b"letra = '\xf1'.charCodeAt(0);", {}),
    "/llano.js": ("text/plain", 0, b"orden.push('llano');", {}),
    "/nosniff.js": (JS, 0, b"orden.push('nosniff');", {"X-Content-Type-Options": "nosniff"}),
    "/falla.js": (JS, 0, b"var secreto = {clave: 1}; secreto.clave.nada.x = 1;", {}),
    "/permiso.js": (JS, 0, b"orden.push('permiso');", {"Access-Control-Allow-Origin": "*"}),
    "/modulo.js": (JS, 0, b"malo = 3;", {}),
    "/sonido.mp3": ("audio/mpeg", 0, b"malo = 4;", {}),
    "/video.mp4": ("video/mp4", 0, b"malo = 5;", {}),
    "/tabla.csv": ("text/csv", 0, b"malo = 6;", {}),
    "/foto.png": ("image/png", 0, b"malo = 1;", {}),
    "/datos.txt": ("text/plain", 0, b"malo = 2;", {"X-Content-Type-Options": "nosniff"}),
}


class H(BaseHTTPRequestHandler):
    def do_GET(self):
        tipo, espera, cuerpo, mas = QUE.get(self.path, ("text/plain", 0, b"", {}))
        time.sleep(espera)
        self.send_response(200 if self.path in QUE else 404)
        self.send_header("Content-Type", tipo)
        self.send_header("Content-Length", str(len(cuerpo)))
        for k, v in mas.items():
            self.send_header(k, v)
        self.end_headers()
        self.wfile.write(cuerpo)

    def log_message(self, *a):
        pass


ThreadingHTTPServer(("127.0.0.1", int(sys.argv[1])), H).serve_forever()
