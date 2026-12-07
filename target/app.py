#!/usr/bin/env python3
"""App PROPOSITADAMENTE vulnerável, só para o lab.

O endpoint /lookup passa o parâmetro "host" para a shell sem validar
(command injection). Nunca corras isto fora da VM de teste.

Endpoints:
  GET /health                -> "ok" (uso legítimo, não executa nada)
  GET /lookup?host=<nome>    -> corre `getent hosts <nome>` (uso legítimo
                                que executa um binário, e é aqui o buraco)
"""
import subprocess
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.parse import parse_qs, urlparse

BIND = "127.0.0.1"  # só localhost, de propósito
PORT = 8080


class Handler(BaseHTTPRequestHandler):
    def _reply(self, code, body):
        data = body.encode()
        self.send_response(code)
        self.send_header("Content-Type", "text/plain; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        url = urlparse(self.path)
        if url.path == "/health":
            return self._reply(200, "ok\n")
        if url.path == "/lookup":
            host = parse_qs(url.query).get("host", [""])[0]
            # VULNERÁVEL: shell=True com input do utilizador.
            r = subprocess.run(f"getent hosts {host}", shell=True,
                               capture_output=True, text=True, timeout=5)
            return self._reply(200, r.stdout + r.stderr)
        return self._reply(404, "not found\n")

    def log_message(self, fmt, *args):
        with open("/tmp/lab-app.log", "a") as f:
            f.write("%s - %s\n" % (self.address_string(), fmt % args))


if __name__ == "__main__":
    print(f"lab app em http://{BIND}:{PORT}")
    HTTPServer((BIND, PORT), Handler).serve_forever()
