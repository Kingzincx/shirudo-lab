#!/bin/sh
# Mede o tempo de N pedidos legítimos. Corre antes e depois do escudo.
# Uso (dentro da VM, em /workspace/shirudo/lab): sh scripts/vm/benchmark.sh antes 500
LABEL=${1:-run}
N=${2:-500}
mkdir -p results
python3 - "$LABEL" "$N" <<'EOF' | tee "results/bench-$LABEL.txt"
import sys, time, urllib.request
label, n = sys.argv[1], int(sys.argv[2])
for path in ("/health", "/lookup?host=localhost"):
    t = time.perf_counter()
    for _ in range(n):
        urllib.request.urlopen("http://127.0.0.1:8080" + path).read()
    ms = (time.perf_counter() - t) * 1000 / n
    print(f"{label}  {path:24} {ms:7.2f} ms/pedido  (n={n})")
EOF
