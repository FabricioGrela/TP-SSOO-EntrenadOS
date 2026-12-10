#!/bin/bash
cd "$(dirname "$0")/.." || exit 1
TP=$(pwd)
PRUEBAS=${PRUEBAS:-~/entrenados-pruebas/entregas_finales}

if [ $# -lt 1 ]; then
    echo "uso: ./deploy/prueba.sh <prueba> [modulos]"
    echo "  ./deploy/prueba.sh 01_fifo                      limpia y levanta todo"
    echo "  ./deploy/prueba.sh 02_lru 4                     limpia y levanta todo con 4 cores"
    echo "  ./deploy/prueba.sh 04_checkpoints storage       levanta solo ese, sin limpiar"
    echo "  ./deploy/prueba.sh 05_a planificador:verificar"
    echo "  ./deploy/prueba.sh 06 core3"
    exit 1
fi

P=$1
shift
RUN=$(./deploy/correr.sh $P run) || { echo "$RUN"; exit 1; }
DIR=$PRUEBAS/runtime/$RUN

if [ $# -eq 0 ] || [[ "$1" =~ ^[0-9]+$ ]]; then
    CORES=$1
    if [ -z "$CORES" ]; then
        case $P in
            02_*|03|06) CORES=2 ;;
            *) CORES=1 ;;
        esac
    fi
    FULL=1
    ./deploy/parar.sh > /dev/null
    ./deploy/correr.sh $P limpiar > /dev/null
    set -- storage placa planificador $(seq -f "core%g" 1 $CORES)
fi

tipear() {
    local out=$DIR/planificador.out
    local base=$(grep -ac "Ingrese" $out 2> /dev/null)
    local i=0 desde fin
    for texto in PERRO001 GATO0002 LORO0003; do
        i=$((i + 1))
        until [ "$(grep -ac "Ingrese" $out)" -ge $((base + i)) ]; do
            pgrep -f "$TP/planificador/bin/planificador" > /dev/null || return
            sleep 0.5
        done
        desde=$(grep -an "Ingrese" $out | sed -n "$((base + i))p" | cut -d: -f1)
        fin=$((SECONDS + 6))
        until tail -n +$((desde + 1)) $out | grep -aq "Loader" || [ $SECONDS -ge $fin ]; do
            sleep 0.5
        done
        sleep 1
        echo "$texto" > $DIR/planificador.in
        echo ">> tecleado: $texto" >> $out
    done
}

mkdir -p $DIR
echo $P > $PRUEBAS/runtime/.actual

for m in "$@"; do
    nombre=${m%%:*}
    extra=""
    [ "$nombre" != "$m" ] && extra=${m#*:}
    archivo=$nombre
    if [ "${nombre:0:4}" = "core" ]; then
        extra=${nombre:4}
        extra=${extra:-1}
        nombre=core
        archivo=core$extra
        patron="$TP/core/bin/core .* $extra\$"
    else
        patron="$TP/$nombre/bin/$nombre"
    fi
    if pgrep -f "$patron" > /dev/null; then
        echo "$archivo ya esta corriendo"
        continue
    fi
    [ -f $DIR/$archivo.pid ] && kill $(cat $DIR/$archivo.pid) 2> /dev/null
    rm -f $DIR/$archivo.in
    mkfifo $DIR/$archivo.in
    sleep infinity > $DIR/$archivo.in &
    echo $! > $DIR/$archivo.pid
    stdbuf -oL ./deploy/correr.sh $P $nombre $extra < $DIR/$archivo.in >> $DIR/$archivo.out 2>&1 &
    echo "$archivo levantado"
    sleep 1
    if [ "$P" = "03" ] && [ "$nombre" = "planificador" ] && [ -z "${MANUAL:-}" ]; then
        tipear > /dev/null 2>&1 &
        echo "PERRO001, GATO0002 y LORO0003 se tipean solos cuando el Labeler los pide"
    fi
done
if [ -n "${FULL:-}" ] && [ -z "${MANUAL:-}" ]; then
    exec ./deploy/automatico.sh $P
fi
echo "ver logs: ./deploy/logs.sh <modulo>"
