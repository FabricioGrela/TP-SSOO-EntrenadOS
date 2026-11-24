#!/bin/bash
cd "$(dirname "$0")/.." || exit 1

if [ $# -lt 1 ]; then
    echo "uso: ./deploy/levantar.sh <prueba> [modulos]"
    echo "  ./deploy/levantar.sh 01_fifo"
    echo "  ./deploy/levantar.sh 06 storage placa"
    echo "  ./deploy/levantar.sh 06 core1 core2"
    exit 1
fi

command -v gnome-terminal > /dev/null || { echo "no hay gnome-terminal, levanta cada modulo con ./deploy/correr.sh"; exit 1; }

P=$1
shift
MODS="$*"
if [ -z "$MODS" ]; then
    case $P in
        02_*|03|06) MODS="storage placa planificador core1 core2" ;;
        *) MODS="storage placa planificador core1" ;;
    esac
fi

pkill -f "$PWD/(storage|placa|planificador|core)/bin/" && sleep 1
./deploy/correr.sh $P limpiar || exit 1

i=0
for m in $MODS; do
    case $m in
        core*) args="core ${m#core}" ;;
        *) args="$m" ;;
    esac
    x=$(( (i % 3) * 540 ))
    y=$(( (i / 3) * 460 ))
    gnome-terminal --title="$m" --geometry=75x22+$x+$y -- ./deploy/correr.sh $P $args
    i=$((i + 1))
    sleep 1
done
