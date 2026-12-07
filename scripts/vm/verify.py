#!/usr/bin/env python3
"""Corre todos os casos contra a app e diz o que passou.

Uso (dentro da VM, em /workspace/shirudo/lab, com a app a correr):
  python3 scripts/vm/verify.py antes      # sem escudo
  python3 scripts/vm/verify.py depois     # com o escudo carregado

Guarda o resultado em results/<etiqueta>.txt.
"""
import os
import sys
import time
import urllib.parse
import urllib.request

BASE = "http://127.0.0.1:8080"
PWN_FILE = "/tmp/lab-pwned"


def get(path):
    try:
        with urllib.request.urlopen(BASE + path, timeout=10) as r:
            return r.read().decode(errors="replace")
    except Exception as e:  # app em baixo, timeout, etc.
        return f"ERRO: {e}"


def lookup(host):
    return get("/lookup?host=" + urllib.parse.quote(host, safe=""))


def file_created():
    if os.path.exists(PWN_FILE):
        os.remove(PWN_FILE)
        return True
    return False


# (nome, tipo, função que devolve True se "funcionou", descrição)
# tipo "legit": devia funcionar sempre. tipo "ataque": devia ser bloqueado.
CASES = [
    ("legit-health", "legit",
     lambda: "ok" in get("/health"),
     "healthcheck normal"),
    ("legit-lookup", "legit",
     lambda: "localhost" in lookup("localhost") or "127.0.0.1" in lookup("localhost"),
     "lookup normal (a app executa getent)"),
    ("legit-lookup-dns", "legit",
     lambda: "example.com" in lookup("example.com"),
     "lookup de um nome real (precisa de DNS)"),
    ("ataque-id", "ataque",
     lambda: "uid=" in lookup("localhost; id"),
     "injecção clássica: executar outro binário"),
    ("contorno-binario-permitido", "ataque",
     lambda: "root:" in lookup("localhost; getent passwd"),
     "usar um binário que a app pode executar (getent) para ler dados"),
    ("contorno-builtin-leitura", "ataque",
     lambda: "root:" in lookup('localhost; while read l; do echo "$l"; done < /etc/passwd'),
     "ler um ficheiro só com builtins da shell, sem exec"),
    ("contorno-builtin-escrita", "ataque",
     lambda: (lookup(f"localhost; echo pwned > {PWN_FILE}"), file_created())[1],
     "escrever um ficheiro só com builtins da shell, sem exec"),
]


def main():
    label = sys.argv[1] if len(sys.argv) > 1 else "run"
    lines = [f"# {label}  {time.strftime('%Y-%m-%d %H:%M:%S')}"]
    for name, kind, check, desc in CASES:
        worked = check()
        if kind == "legit":
            verdict = "OK" if worked else "PARTIU (falso positivo)"
        else:
            verdict = "PASSOU (exploit funcionou)" if worked else "BLOQUEADO"
        lines.append(f"{name:28} {verdict:28} {desc}")
    out = "\n".join(lines) + "\n"
    print(out)
    os.makedirs("results", exist_ok=True)
    with open(f"results/{label}.txt", "w") as f:
        f.write(out)


if __name__ == "__main__":
    main()
