#!/bin/sh
# Dentro da VM. Pára a app e remove o escudo (com a ordem de remoção assinada).
S=/run/shirudo/runtime/usr/bin/shirudo
LAB=/workspace/shirudo/lab
sh "$LAB/scripts/vm/stop_app.sh"
if $S upatch list | grep -q lab_sandbox; then
  $S upatch unload "$LAB/build/lab-sandbox.unload.upatch" 2>&1 | grep -E "detached|error"
fi
$S upatch list
