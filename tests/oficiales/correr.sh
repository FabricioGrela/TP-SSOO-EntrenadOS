#!/bin/bash

TP="$(cd "$(dirname "$0")/../.." && pwd)"
PRUEBAS="${PRUEBAS:-$HOME/entrenados-pruebas/entregas_finales}"
LIMITE="${LIMITE:-900}"
CASO="$1"
CFG=""

case "$CASO" in
    01_fifo)        ESC=01_planificacion; CFG=FIFO;        RUN=01_planificacion_fifo;  SCRIPT=PLANIFICACION.asm; CORES=1; JOBS=4 ;;
    01_rr)          ESC=01_planificacion; CFG=RR;          RUN=01_planificacion_rr;    SCRIPT=PLANIFICACION.asm; CORES=1; JOBS=4 ;;
    01_hrrn)        ESC=01_planificacion; CFG=HRRN;        RUN=01_planificacion_hrrn;  SCRIPT=PLANIFICACION.asm; CORES=1; JOBS=4 ;;
    02_lru)         ESC=02_memoria;       CFG=LRU;         RUN=02_memoria_lru;         SCRIPT=MEMORIA.asm;       CORES=2; JOBS=3 ;;
    02_clockm)      ESC=02_memoria;       CFG=CLOCK-M;     RUN=02_memoria_clockm;      SCRIPT=MEMORIA.asm;       CORES=2; JOBS=3 ;;
    03)             ESC=03_servicios;                      RUN=03_servicios;           SCRIPT=SERVICIOS.asm;     CORES=2; JOBS=4 ;;
    04_checkpoints) ESC=04_storage;       CFG=checkpoints; RUN=04_storage_checkpoints; SCRIPT=ST_ENTRENAR.asm;   CORES=1; JOBS=3 ;;
    04_fs_lleno)    ESC=04_storage;       CFG=fs_lleno;    RUN=04_storage_fs_lleno;    SCRIPT=FS_A.asm;          CORES=1; JOBS=3 ;;
    05_a)           ESC=05_journal;       CFG=A;           RUN=05_journal_a;           SCRIPT=JOURNAL.asm;       CORES=1; JOBS=1 ;;
    05_b)           ESC=05_journal;       CFG=B;           RUN=05_journal_b;           SCRIPT=JOURNAL.asm;       CORES=1; JOBS=1 ;;
    06)             ESC=06_estabilidad;                    RUN=06_estabilidad;         SCRIPT=ESTABILIDAD.asm;   CORES=2; JOBS=13 ;;
    *)
        echo "uso: $0 01_fifo | 01_rr | 01_hrrn | 02_lru | 02_clockm | 03 | 04_checkpoints | 04_fs_lleno | 05_a | 05_b | 06"
        echo "     VALGRIND=1 $0 <caso> corre el Planificador con valgrind"
        exit 1 ;;
esac

CONF="$PRUEBAS/escenarios/$ESC/configs"
CONF_MOD="$CONF${CFG:+/$CFG}"
OUT="$PRUEBAS/runtime/$RUN"
declare -A PID

contar() {
    local n
    n=$(grep -cE -- "$2" "$1" 2>/dev/null)
    echo "${n:-0}"
}

esperar() {
    local fin=$((SECONDS + $4))
    while [ "$(contar "$1" "$2")" -lt "$3" ]; do
        [ "$SECONDS" -ge "$fin" ] && return 1
        sleep 0.2
    done
    return 0
}

evento() {
    echo "  [$(date +%H:%M:%S)] $1" | tee -a "$OUT/eventos.txt"
}

finalizar() {
    local nombre=$1
    [ -n "${PID[$nombre]}" ] || return
    kill "${PID[$nombre]}" 2>/dev/null
    for _ in 1 2 3 4 5 6 7 8 9 10; do
        kill -0 "${PID[$nombre]}" 2>/dev/null || break
        sleep 0.2
    done
    kill -9 "${PID[$nombre]}" 2>/dev/null
    wait "${PID[$nombre]}" 2>/dev/null
    unset "PID[$nombre]"
}

matar() {
    kill -9 "${PID[$1]}" 2>/dev/null
    wait "${PID[$1]}" 2>/dev/null
    unset "PID[$1]"
}

bajar_todo() {
    for nombre in "${!PID[@]}"; do finalizar "$nombre"; done
}

levantar_storage() {
    stdbuf -oL "$TP/storage/bin/storage" "$CONF_MOD/storage.config" < "$OUT/storage.in" > "$OUT/$1" 2>&1 &
    PID[storage]=$!
    sleep 2
}

levantar_placa() {
    local config="$CONF_MOD/placa.config"
    if [ "${DEBUG_PLACA:-0}" = "1" ]; then
        sed 's/^LOG_LEVEL=.*/LOG_LEVEL=DEBUG/' "$config" > "$OUT/placa_debug.config"
        config="$OUT/placa_debug.config"
    fi
    stdbuf -oL "$TP/placa/bin/placa" "$config" < "$OUT/placa.in" > "$OUT/$1" 2>&1 &
    PID[placa]=$!
    sleep 2
}

levantar_planificador() {
    local previo=()
    if [ "${VALGRIND:-0}" = "1" ]; then
        previo=(valgrind --leak-check=full --show-leak-kinds=definite,indirect --log-file="$OUT/valgrind_${2%.out}.txt")
    fi
    "${previo[@]}" "$TP/planificador/bin/planificador" "$CONF_MOD/planificador.config" "$1" < "$OUT/planificador.in" > "$OUT/$2" 2>&1 &
    PID[planificador]=$!
    sleep 2
    [ "${VALGRIND:-0}" = "1" ] && sleep 3
}

levantar_core() {
    stdbuf -oL "$TP/core/bin/core" "$CONF/core-$1.config" "$1" > "$OUT/$2" 2>&1 &
    PID[core$1]=$!
}

[ -d "$PRUEBAS/escenarios" ] || { echo "No encuentro las pruebas en $PRUEBAS"; exit 1; }
for m in storage placa planificador core; do
    [ -x "$TP/$m/bin/$m" ] || { echo "Falta compilar $m"; exit 1; }
done
if [ "${VALGRIND:-0}" = "1" ] && ! command -v valgrind > /dev/null; then
    echo "Falta instalar valgrind: sudo apt install valgrind"
    exit 1
fi

pkill -f "$TP/(storage|placa|planificador|core)/bin/" 2>/dev/null
sleep 1

cd "$PRUEBAS" || exit 1
rm -f "$PRUEBAS"/*.log
rm -rf "$OUT" && mkdir -p "$OUT/storage"
mkfifo "$OUT/storage.in" "$OUT/placa.in" "$OUT/planificador.in"
exec 3<>"$OUT/storage.in"
exec 5<>"$OUT/placa.in"
exec 4<>"$OUT/planificador.in"
trap bajar_todo EXIT

echo "Corriendo $CASO (logs en $OUT)"

levantar_storage storage.out
levantar_placa placa.out
levantar_planificador "$SCRIPT" planificador.out
for i in $(seq 1 "$CORES"); do levantar_core "$i" "core-$i.out"; done

if [ "$CASO" = "03" ]; then
    (
        i=1
        for texto in PERRO001 GATO0002 LORO0003; do
            esperar "$OUT/planificador.out" "Ingrese" "$i" "$LIMITE" || exit 0
            sleep 2
            echo "$texto" > "$OUT/planificador.in"
            echo "  tecleado: $texto"
            i=$((i + 1))
        done
    ) &
fi

if [[ "$CASO" == 05_* ]]; then
    if [ "$CASO" = "05_a" ]; then
        MARCA="Asiento iniciado"
        DESCRIPCION="inicio del segundo asiento, antes del COMMIT"
    else
        MARCA="asiento: [0-9]+: - COMMIT"
        DESCRIPCION="COMMIT del segundo asiento, antes del APPLIED"
    fi
    if esperar "$OUT/storage.out" "$MARCA" 2 "$LIMITE"; then
        matar storage
        evento "kill -9 al Storage en el $DESCRIPCION"
    else
        evento "TIMEOUT esperando el $DESCRIPCION"
    fi
    sleep 1
    finalizar planificador
    finalizar core1
    finalizar placa

    for vuelta in 1 2; do
        levantar_storage "storage_recuperacion_$vuelta.out"
        esperar "$OUT/storage_recuperacion_$vuelta.out" "Servidor levantado" 1 120
        echo "LS" >&3
        esperar "$OUT/storage_recuperacion_$vuelta.out" "Idx" 1 30
        echo "CAT modelo 16" >&3
        esperar "$OUT/storage_recuperacion_$vuelta.out" "bytes\\):" 1 60
        sleep 1
        [ "$vuelta" = "1" ] && finalizar storage
    done

    levantar_placa placa_verificar.out
    VERIFICAR="JOURNAL_VERIFICAR_${CFG}.asm"
    levantar_planificador "$VERIFICAR" planificador_verificar.out
    levantar_core 1 core-1_verificar.out
    if esperar "$OUT/planificador_verificar.out" "Memoria m" 1 "$LIMITE"; then
        RESULTADO="TERMINÓ $VERIFICAR"
    else
        RESULTADO="TIMEOUT esperando $VERIFICAR"
    fi
    sleep 2
    bajar_todo
    trap - EXIT

    echo
    echo "===== $RESULTADO"
    for vuelta in 1 2; do
        echo
        echo "===== Storage, arranque $vuelta después del corte"
        grep -aE "Recuperaci|APPLIED" "$OUT/storage_recuperacion_$vuelta.out"
        sed -n '/LS/,$p' "$OUT/storage_recuperacion_$vuelta.out" | grep -av "Acceso"
    done
    echo
    echo "===== Fin de Job de la verificación"
    grep -a "Memoria m" "$OUT/planificador_verificar.out"
    echo
    echo "===== reportes.log"
    cat "$OUT/reportes.log" 2>/dev/null
    echo
    echo "Logs completos: $OUT"
    exit 0
fi

if [ "$CASO" = "06" ]; then
    sleep 8
    levantar_core 3 core-3.out
    evento "conectado el Core 3 con Jobs en READY ($(contar "$OUT/planificador.out" "al estado READY") pases a READY hasta ahora)"
    if esperar "$OUT/core-1.out" "FORWARD|BACKWARD" 1 120; then
        finalizar core1
        evento "finalizado el Core 1 mientras ejecutaba: $(grep -aE "FORWARD|BACKWARD" "$OUT/core-1.out" | tail -n 1)"
    else
        evento "el Core 1 no ejecutó FORWARD ni BACKWARD en 2 minutos"
    fi
    sleep 5
    levantar_core 1 core-1_reconectado.out
    evento "reconectado el Core 1"
fi

if esperar "$OUT/planificador.out" "Memoria m" "$JOBS" "$LIMITE"; then
    RESULTADO="TERMINARON LOS $JOBS JOBS"
    touch "$OUT/completa"
else
    RESULTADO="TIMEOUT: terminaron $(contar "$OUT/planificador.out" "Memoria m") de $JOBS Jobs"
fi
sleep 2

if [[ "$CASO" == 04_* ]]; then
    echo "LS" >&3
    sleep 5
    finalizar storage
    levantar_storage storage_reinicio.out
    esperar "$OUT/storage_reinicio.out" "Servidor levantado" 1 120
    echo "LS" >&3
    sleep 5
fi

if [ "$CASO" = "06" ]; then
    echo "INFO" >&5
    echo "LS" >&3
    sleep 5
fi

bajar_todo
trap - EXIT

echo
echo "===== $RESULTADO"
echo
echo "===== Fin de Jobs"
grep -a "Memoria m" "$OUT/planificador.out"
echo
echo "===== reportes.log"
cat "$OUT/reportes.log" 2>/dev/null
if [[ "$CASO" == 04_* ]]; then
    echo
    echo "===== Storage antes de reiniciar"
    sed -n '/LS/,$p' "$OUT/storage.out"
    echo
    echo "===== Storage después de reiniciar"
    grep -a "Recuperaci" "$OUT/storage_reinicio.out"
    sed -n '/LS/,$p' "$OUT/storage_reinicio.out"
fi
if [ "$CASO" = "06" ]; then
    echo
    echo "===== Eventos"
    cat "$OUT/eventos.txt"
    echo
    echo "===== Motivos de fin"
    grep -ao "motivo de [A-Z_]*" "$OUT/planificador.out" | sort | uniq -c
    echo
    echo "===== Placa INFO"
    tail -n 40 "$OUT/placa.out" | grep -av "Acceso"
    echo
    echo "===== Storage LS"
    sed -n '/LS/,$p' "$OUT/storage.out" | grep -av "Acceso"
fi
for v in "$OUT"/valgrind_*.txt; do
    [ -f "$v" ] || continue
    echo
    echo "===== $(basename "$v")"
    grep -aE "definitely lost|indirectly lost|ERROR SUMMARY" "$v"
done
echo
echo "Logs completos: $OUT"
