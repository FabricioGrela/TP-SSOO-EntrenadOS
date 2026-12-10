#!/bin/bash
PRUEBAS=${PRUEBAS:-~/entrenados-pruebas/entregas_finales}

if [ $# -ne 1 ]; then
    echo "uso: ./deploy/consola.sh <storage|placa|planificador>"
    echo "muestra el log del modulo y lo que escribas + Enter le llega a ese modulo"
    echo "Ctrl+C para salir (el modulo sigue corriendo)"
    exit 1
fi

P=$(cat $PRUEBAS/runtime/.actual 2> /dev/null)
RUN=$("$(dirname "$0")/correr.sh" "$P" run) || { echo "no hay ninguna prueba levantada"; exit 1; }
DIR=$PRUEBAS/runtime/$RUN
FIFO=$DIR/$1.in
[ -p $FIFO ] || { echo "$1 no esta levantado"; exit 1; }

echo "consola de $1: escribi y apreta Enter para mandarselo. Ctrl+C para salir"
tail -n +1 -f $DIR/$1.out &
TAIL=$!
trap "kill $TAIL 2> /dev/null; echo; exit 0" INT TERM
while IFS= read -r linea; do
    echo "$linea" > $FIFO
done
kill $TAIL 2> /dev/null
