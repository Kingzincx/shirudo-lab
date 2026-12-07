#!/bin/sh
# Compila e assina o escudo com as chaves de TESTE da VM, e gera logo a ordem
# de remoção assinada. Corre no Linux (fora da VM), a partir de qualquer pasta:
#   sh scripts/host/build-upatch.sh
set -e
LAB=$(cd "$(dirname "$0")/../.." && pwd)
SRC="$LAB/upatches/lab-sandbox/lab_sandbox.bpf.c"
OUT="$LAB/build/lab-sandbox.upatch"
UNLOAD="$LAB/build/lab-sandbox.unload.upatch"
KEYS=${KEYS:-/tmp/shirudo-test-vm-private-$(id -u)/operator-keys/keys}
export PATH="$LAB/shirudo:$LAB/shirudo/tools/shirudo-build:$PATH"

[ -f "$SRC" ] || { echo "Não existe $SRC."; exit 1; }
[ -d "$KEYS" ] || { echo "Não encontro as chaves de teste em $KEYS. A VM já foi criada?"; exit 1; }

mkdir -p "$LAB/build"
shirudo build "$SRC" --keys-dir "$KEYS" --vmlinux "$LAB/shirudo/vendor/linux/vmlinux.h" \
  --extra-cflags "-I$LAB/shirudo/vendor/libbpf" -o "$OUT"
INFO=$(shirudo upatch info "$OUT")
NAME=$(echo "$INFO" | awk '/^Name:/ {print $2}')
SHA=$(echo "$INFO" | awk '/^Payload sha256:/ {print $3}')
shirudo build --unload "$NAME" --payload-sha256 "$SHA" --keys-dir "$KEYS" -o "$UNLOAD"

echo
echo "Escudo:            $OUT"
echo "Ordem de remoção:  $UNLOAD"
echo "Agora: sh scripts/host/sync.sh"
