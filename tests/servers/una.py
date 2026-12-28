"""Un servidor que atiende una sola conexión a la vez y tiene la cola llena cuando quiere: entonces a las demás no les contesta nadie,
ni al abrirlas (como cuando se pierde el primer paquete). Para test_http_tarda_abrir.
    python3 una.py PUERTO
/lenta: con la cola llena mientras siga abierta su conexión; responde a los 0,6 s. /tapar: cierra, y la cola sigue llena 1,2 s más."""
import socket, sys, time

p = int(sys.argv[1])
s = socket.socket()
s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
s.bind(("127.0.0.1", p))
s.listen(0)
tapon = []


def tapar():
    for _ in range(3):
        t = socket.socket()
        t.setblocking(False)
        t.connect_ex(("127.0.0.1", p))
        tapon.append(t)
    time.sleep(0.05)


while True:
    c, _ = s.accept()
    n, b, sigue = 0, b"", True
    while sigue:
        while b"\r\n\r\n" not in b:
            d = c.recv(4096)
            if not d:
                break
            b += d
        if b"\r\n\r\n" not in b:
            break
        q, b = b.split(b"\r\n\r\n", 1)
        ruta = q.split()[1].decode()
        n += 1
        if ruta in ("/lenta", "/tapar"):
            tapar()
        if ruta == "/lenta":
            time.sleep(0.6)
        sigue = ruta != "/tapar"
        r = ("%s, la %d" % (ruta, n)).encode()
        c.sendall(b"HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nConnection: %s\r\nContent-Length: %d\r\n\r\n%s"
                  % (b"keep-alive" if sigue else b"close", len(r), r))
    c.close()
    if not sigue:
        time.sleep(1.2)
    while tapon:
        tapon.pop().close()
