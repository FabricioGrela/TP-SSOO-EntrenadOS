#!/bin/bash

CHECKPOINT=4

LOG_PLANIF="planificador/planificador.log"
LOG_PLACA="placa/placa.log"
LOG_STORAGE="storage/storage.log"
CONFIG_PLANIF_BASE="planificador/config/planificador.config"
CONFIG_CORE_BASE="core/core.config"

PIDS=()
FALLAS=0
TMP_DIR=$(mktemp -d)

cleanup() {
    for pid in "${PIDS[@]}"; do kill "$pid" 2>/dev/null; done
    wait 2>/dev/null
    rm -rf "$TMP_DIR"
}
trap cleanup EXIT

requiere_checkpoint() {
    if [ "$CHECKPOINT" -lt "$1" ]; then
        echo "⏭  Prueba del check $1: se saltea (CHECKPOINT=$CHECKPOINT)"
        exit 0
    fi
}

levantar() {
    local dir=$1; shift
    ( cd "$dir" && exec "$@" ) > /dev/null 2>&1 &
    ULTIMO_PID=$!
    PIDS+=($ULTIMO_PID)
}

compilar_todo() {
    echo "Compilando..."
    for modulo in utils storage placa planificador core; do
        make -C "$modulo" > /dev/null || { echo "MAL Falló la compilación de $modulo"; exit 1; }
    done
}

limpiar_logs() {
    rm -f "$LOG_PLANIF" "$LOG_PLACA" "$LOG_STORAGE" core/core_*.log
}

levantar_base() {
    levantar storage      ./bin/storage storage.config
    levantar placa        ./bin/placa placa.config
    sleep 1
    levantar planificador ./bin/planificador "$1" "$2"
    sleep 1
}

levantar_core() {
    levantar core ./bin/core "$2" "$1"
}

crear_config_planificador() {
    local destino="$TMP_DIR/planificador.config"
    cp "$CONFIG_PLANIF_BASE" "$destino"
    for par in "$@"; do
        local clave="${par%%=*}"
        sed -i "s|^${clave}=.*|${par}|" "$destino"
    done
    echo "$destino"
}

crear_config_core() {
    local destino="$TMP_DIR/core_$1.config"
    cp "$CONFIG_CORE_BASE" "$destino"
    echo "$destino"
}

verificar() {
    if grep -qF "$2" "$1" 2>/dev/null; then
        echo "  ok  $2"
    else
        echo "  MAL $2"
        FALLAS=$((FALLAS + 1))
    fi
}

verificar_ausente() {
    if grep -qF "$2" "$1" 2>/dev/null; then
        echo "  MAL (no debería aparecer) $2"
        FALLAS=$((FALLAS + 1))
    else
        echo "  ok  (no aparece) $2"
    fi
}

verificar_cantidad() {
    local cantidad
    cantidad=$(grep -cF "$2" "$1" 2>/dev/null)
    if [ "$cantidad" -eq "$3" ]; then
        echo "  ok  $2 (aparece $cantidad veces)"
    else
        echo "  MAL $2 (aparece $cantidad veces, se esperaban $3)"
        FALLAS=$((FALLAS + 1))
    fi
}

verificar_orden() {
    local linea_a linea_b
    linea_a=$(grep -nF "$2" "$1" 2>/dev/null | head -1 | cut -d: -f1)
    linea_b=$(grep -nF "$3" "$1" 2>/dev/null | head -1 | cut -d: -f1)
    if [ -n "$linea_a" ] && [ -n "$linea_b" ] && [ "$linea_a" -lt "$linea_b" ]; then
        echo "  ok  \"$2\" antes que \"$3\""
    else
        echo "  MAL \"$2\" tendría que estar antes que \"$3\""
        FALLAS=$((FALLAS + 1))
    fi
}

resumen() {
    echo ""
    if [ "$FALLAS" -eq 0 ]; then
        echo "Todo OK (CHECKPOINT=$CHECKPOINT)"
        exit 0
    else
        echo "$FALLAS verificación(es) fallaron (CHECKPOINT=$CHECKPOINT)."
        exit 1
    fi
}
esperar_log() {
    local archivo=$1 texto=$2 limite=$3
    for ((i = 0; i < limite * 10; i++)); do
        grep -qF "$texto" "$archivo" 2>/dev/null && return 0
        sleep 0.1
    done
    return 1
}

bajar_modulos() {
    for pid in "${PIDS[@]}"; do kill "$pid" 2>/dev/null; done
    wait 2>/dev/null
    PIDS=()
    sleep 1
}
