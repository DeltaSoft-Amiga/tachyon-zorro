# Un servidor que cierra a medias: corta.py PUERTO. /entera: 1000 bytes, y la conexión sigue abierta; /corta: dice 200000
# bytes, manda 60000 y, un momento después, cierra; /una/F: el fichero tests/pages/F, a medias la primera vez y entero las
# demás. Con "tls" detrás del puerto, ese puerto cierra todas las conexiones sin negociar, y el siguiente dice por HTTP cuántas
# hubo (/cuantas)
import socket
import sys
import threading
import time
from pathlib import Path

sys.path.pop(0)      # (aquí al lado hay un http.py)
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

PAGINAS = Path(__file__).resolve().parent.parent / "pages"
vistas = {}
conexiones = 0


class H(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def do_GET(self):
        if self.path.startswith("/una/") or self.path == "/cuantas":
            n = vistas[self.path] = vistas.get(self.path, 0) + 1
            cuerpo = str(conexiones).encode() if self.path == "/cuantas" else (PAGINAS / Path(self.path).name).read_bytes()
            a_medias = self.path != "/cuantas" and n == 1
            self.send_response(200)
            self.send_header("Content-Length", str(len(cuerpo)))
            self.end_headers()
            self.wfile.write(cuerpo[:len(cuerpo) // 2] if a_medias else cuerpo)
            self.close_connection = a_medias
            return
        corta = self.path.startswith("/corta")
        self.send_response(200)
        self.send_header("Content-Type", "application/octet-stream")
        self.send_header("Content-Length", "200000" if corta else "1000")
        self.end_headers()
        self.wfile.write(b"0123456789" * (6000 if corta else 100))
        self.wfile.flush()
        if corta:
            time.sleep(1.5)
            self.close_connection = True

    def log_message(self, *a):
        pass


def cortar(puerto):
    # (acepta y cierra: a quien negocia TLS se le va la conexión)
    global conexiones
    with socket.create_server(("0.0.0.0", puerto)) as s:
        while True:
            c, _ = s.accept()
            conexiones += 1
            c.recv(16)
            c.close()


if sys.argv[2:] == ["tls"]:
    threading.Thread(target=cortar, args=(int(sys.argv[1]),), daemon=True).start()
    sys.argv[1] = str(int(sys.argv[1]) + 1)
ThreadingHTTPServer(("0.0.0.0", int(sys.argv[1])), H).serve_forever()
