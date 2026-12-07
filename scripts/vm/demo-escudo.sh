#!/bin/sh
# Dentro da VM. Carrega o escudo e reinicia a app: o escudo reconhece a app
# no momento em que ela abre a porta 8080, por isso ela tem de arrancar depois.
S=/run/shirudo/runtime/usr/bin/shirudo
LAB=/workspace/shirudo/lab
$S upatch load "$LAB/build/lab-sandbox.upatch" 2>&1 | grep -E "loaded|measured|error"
sh "$LAB/scripts/vm/stop_app.sh"
sh "$LAB/scripts/vm/start_app.sh"
echo "app reiniciada, agora sob o escudo"
