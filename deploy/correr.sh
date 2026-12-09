#!/bin/bash
TP="$(cd "$(dirname "$0")/.." && pwd)"
PRUEBAS=${PRUEBAS:-~/entrenados-pruebas/entregas_finales}

if [ $# -lt 2 ]; then
    echo "uso: ./deploy/correr.sh <prueba> <storage|placa|planificador|core|limpiar> [nro de core | verificar]"
    echo "pruebas: 01_fifo 01_rr 01_hrrn 02_lru 02_clockm 03 04_checkpoints 04_fs_lleno 05_a 05_b 06"
    exit 1
fi

CFG=""
case $1 in
    01_fifo)        ESC=01_planificacion; CFG=FIFO;        RUN=01_planificacion_fifo;  JOB=PLANIFICACION.asm ;;
    01_rr)          ESC=01_planificacion; CFG=RR;          RUN=01_planificacion_rr;    JOB=PLANIFICACION.asm ;;
    01_hrrn)        ESC=01_planificacion; CFG=HRRN;        RUN=01_planificacion_hrrn;  JOB=PLANIFICACION.asm ;;
    02_lru)         ESC=02_memoria;       CFG=LRU;         RUN=02_memoria_lru;         JOB=MEMORIA.asm ;;
    02_clockm)      ESC=02_memoria;       CFG=CLOCK-M;     RUN=02_memoria_clockm;      JOB=MEMORIA.asm ;;
    03)             ESC=03_servicios;                      RUN=03_servicios;           JOB=SERVICIOS.asm ;;
    04_checkpoints) ESC=04_storage;       CFG=checkpoints; RUN=04_storage_checkpoints; JOB=ST_ENTRENAR.asm ;;
    04_fs_lleno)    ESC=04_storage;       CFG=fs_lleno;    RUN=04_storage_fs_lleno;    JOB=FS_A.asm ;;
    05_a)           ESC=05_journal;       CFG=A;           RUN=05_journal_a;           JOB=JOURNAL.asm ;;
    05_b)           ESC=05_journal;       CFG=B;           RUN=05_journal_b;           JOB=JOURNAL.asm ;;
    06)             ESC=06_estabilidad;                    RUN=06_estabilidad;         JOB=ESTABILIDAD.asm ;;
    *) echo "no existe la prueba $1"; exit 1 ;;
esac

CONF=$PRUEBAS/escenarios/$ESC/configs
CONF_MOD=$CONF${CFG:+/$CFG}
cd $PRUEBAS || exit 1

case $2 in
    run)
        echo $RUN
        exit 0 ;;
    limpiar)
        rm -rf runtime/$RUN ./*.log
        echo "borrado runtime/$RUN y los logs"
        exit 0 ;;
    storage)
        mkdir -p runtime/$RUN/storage
        ARGS="$CONF_MOD/storage.config" ;;
    placa)
        mkdir -p runtime/$RUN
        ARGS="$CONF_MOD/placa.config" ;;
    planificador)
        mkdir -p runtime/$RUN
        if [ "$3" = "verificar" ]; then
            [ "$ESC" = "05_journal" ] || { echo "verificar es solo para 05_a y 05_b"; exit 1; }
            JOB=JOURNAL_VERIFICAR_$CFG.asm
        fi
        ARGS="$CONF_MOD/planificador.config $JOB" ;;
    core)
        N=${3:-1}
        C=$CONF/core-$N.config
        [ -f $C ] || C=$CONF/core-1.config
        ARGS="$C $N" ;;
    *) echo "modulo invalido: $2"; exit 1 ;;
esac

exec $TP/$2/bin/$2 $ARGS
