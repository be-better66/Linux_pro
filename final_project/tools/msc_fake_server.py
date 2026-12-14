import argparse
import socket

ap = argparse.ArgumentParser()
ap.add_argument("--host", default="0.0.0.0")
ap.add_argument("--port", type=int, default=15432)
ap.add_argument("--ids", default="50,51")
args = ap.parse_args()
IDS = [int(x) for x in args.ids.split(",") if x.strip()]

srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
srv.bind((args.host, args.port))
srv.listen(4)
print("fake MSC server on %s:%d ids=%s" % (args.host, args.port, IDS), flush=True)

for i, cid in enumerate(IDS):
    conn, addr = srv.accept()
    print("accept", addr, flush=True)
    total = 0
    while True:
        d = conn.recv(4096)
        if not d:
            break
        total += len(d)
    xml = '<nlp><result><object><cmd id="%d">test</cmd></object></result></nlp>' % cid
    conn.sendall(xml.encode("utf-8"))
    conn.close()
    print("conn %d: %d bytes -> id %d" % (i, total, cid), flush=True)

srv.close()
print("done", flush=True)
