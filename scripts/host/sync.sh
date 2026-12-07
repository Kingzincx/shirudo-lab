#!/bin/sh
# Copia o lab para dentro da pasta shirudo/, que a VM de teste vê em
# /workspace/shirudo. Na VM, o lab fica em /workspace/shirudo/lab.
# Corre de novo sempre que mudares alguma coisa. Atenção: o caminho é só de
# ida. O que a VM escreve não volta para aqui.
set -e
LAB=$(cd "$(dirname "$0")/../.." && pwd)
DEST="$LAB/shirudo/lab"
rm -rf "$DEST"
mkdir -p "$DEST"
for d in target scripts upatches build; do
  [ -d "$LAB/$d" ] && cp -r "$LAB/$d" "$DEST/"
done
mkdir -p "$DEST/results"
echo "Lab copiado para $DEST (na VM: /workspace/shirudo/lab)"
