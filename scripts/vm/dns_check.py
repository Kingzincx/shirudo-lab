#!/usr/bin/env python3
"""Dentro da VM. Faz /lookup de nomes reais, que precisam de DNS.
Foi assim que apareceu o falso positivo da volta 4."""
import urllib.request

for h in ("example.com", "github.com"):
    body = urllib.request.urlopen("http://127.0.0.1:8080/lookup?host=" + h).read().decode()
    print(h, "->", repr(body[:80]))
