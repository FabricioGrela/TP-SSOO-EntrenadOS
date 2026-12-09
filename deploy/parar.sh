#!/bin/bash
cd "$(dirname "$0")/.." || exit 1
TP=$(pwd)
PRUEBAS=${PRUEBAS:-~/entrenados-pruebas/entregas_finales}
P=$(cat $PRUEBAS/runtime/.actual 2> /dev/null)
RUN=$(./deploy/correr.sh "$P" run 2> /dev/null)
DIR=$PRUEBAS/runtime/$RUN

SENAL=-TERM
[ "$2" = "-9" ] && SENAL=-KILL

if [ $# -eq 0 ]; then
    pkill $SENAL -f "$TP/(storage|placa|planificador|core)/bin/"
    [ -n "$RUN" ] && for f in $DIR/*.pid; do [ -f $f ] && kill $(cat $f) 2> /dev/null; done
    echo "todo cortado"
    exit 0
fi

case $1 in
    core*) n=${1:4}; patron="$TP/core/bin/core .* ${n:-1}\$" ;;
    storage|placa|planificador) patron="$TP/$1/bin/$1" ;;
    *) echo "uso: ./deploy/parar.sh [storage|placa|planificador|coreN] [-9]"; exit 1 ;;
esac
pkill $SENAL -f "$patron" && echo "$1 cortado ($SENAL)" || echo "$1 no estaba corriendo"
