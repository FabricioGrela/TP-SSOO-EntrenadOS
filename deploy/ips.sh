#!/bin/bash
if [ $# -ne 3 ]; then
    echo "uso: ./deploy/ips.sh <ip planificador> <ip placa> <ip storage>"
    echo "todo en una maquina: ./deploy/ips.sh 127.0.0.1 127.0.0.1 127.0.0.1"
    exit 1
fi

DIR=~/entrenados-pruebas/entregas_finales/escenarios
find $DIR -name "*.config" -exec sed -i "s/^IP_PLANIFICADOR=.*/IP_PLANIFICADOR=$1/; s/^IP_PLACA=.*/IP_PLACA=$2/; s/^IP_STORAGE=.*/IP_STORAGE=$3/" {} +
grep -rh "^IP_" $DIR | sort | uniq -c
