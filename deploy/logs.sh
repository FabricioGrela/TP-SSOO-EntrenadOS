#!/bin/bash
PRUEBAS=${PRUEBAS:-~/entrenados-pruebas/entregas_finales}

if [ $# -lt 1 ]; then
    echo "uso: ./deploy/logs.sh <storage|placa|planificador|core1|core2...>"
    echo "Ctrl+C para salir (el modulo sigue corriendo)"
    exit 1
fi

P=$(cat $PRUEBAS/runtime/.actual 2> /dev/null)
RUN=$("$(dirname "$0")/correr.sh" "$P" run) || { echo "no hay ninguna prueba levantada"; exit 1; }
ARCHIVO=$PRUEBAS/runtime/$RUN/$1.out
[ -f $ARCHIVO ] || { echo "no existe $ARCHIVO"; exit 1; }
tail -n +1 -f $ARCHIVO
