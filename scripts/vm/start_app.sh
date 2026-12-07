#!/bin/sh
# Dentro da VM. Arranca a app vulnerável como utilizador normal (sem root),
# em segundo plano.
cd /workspace/shirudo/lab || exit 1
(runuser -u ubuntu -- setsid python3 target/app.py >/dev/null 2>&1 &)
sleep 2
