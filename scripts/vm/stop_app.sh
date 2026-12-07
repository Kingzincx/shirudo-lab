#!/bin/sh
# Dentro da VM. Pára a app. (O padrão com [] evita que o pkill apanhe a
# própria shell que o corre.)
pkill -f "[t]arget/app[.]py"
exit 0
