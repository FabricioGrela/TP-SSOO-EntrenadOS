#!/bin/bash
PRUEBAS=${PRUEBAS:-~/entrenados-pruebas/entregas_finales}

if [ $# -lt 2 ]; then
    echo "uso: ./deploy/escribir.sh <modulo> <texto>"
    echo "  ./deploy/escribir.sh storage LS"
    echo "  ./deploy/escribir.sh storage \"CAT modelo 16\""
    echo "  ./deploy/escribir.sh planificador PERRO001"
    exit 1
fi

P=$(cat $PRUEBAS/runtime/.actual 2> /dev/null)
RUN=$("$(dirname "$0")/correr.sh" "$P" run) || { echo "no hay ninguna prueba levantada"; exit 1; }
FIFO=$PRUEBAS/runtime/$RUN/$1.in
[ -p $FIFO ] || { echo "$1 no esta levantado"; exit 1; }
M=$1
shift
echo "$*" > $FIFO
echo "enviado a $M: $*"
