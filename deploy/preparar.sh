#!/bin/bash
cd "$(dirname "$0")/.." || exit 1

[ -d ~/entrenados-pruebas ] || git clone https://github.com/sisoputnfrba/entrenados-pruebas.git ~/entrenados-pruebas

for m in utils planificador placa storage core; do
    make -C $m || exit 1
done
echo "listo, ip de esta maquina: $(hostname -I)"
