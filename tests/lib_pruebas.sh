#!/bin/bash
# Funciones comunes para las pruebas del TP.
# Se incluye al principio de cada prueba con:  source tests/lib_pruebas.sh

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

# AGREGADO: requiere_checkpoint <N>: si la prueba es de un check posterior, la saltea.
requiere_checkpoint() {
    if [ "$CHECKPOINT" -lt "$1" ]; then
        echo "⏭  Prueba del check $1: se saltea (CHECKPOINT=$CHECKPOINT)"
        exit 0
    fi
}

# ---------------------------------------------------------------------
# Procesos
# ---------------------------------------------------------------------

# levantar <carpeta> <comando...>: corre el comando parado en la carpeta.
# Deja el PID del proceso en ULTIMO_PID.
levantar() {
    local dir=$1; shift
    ( cd "$dir" && exec "$@" ) > /dev/null 2>&1 &
    ULTIMO_PID=$!
    PIDS+=($ULTIMO_PID)
}

compilar_todo() {
    echo "Compilando..."
    for modulo in utils storage placa planificador core; do
        make -C "$modulo" > /dev/null || { echo "❌ Falló la compilación de $modulo"; exit 1; }
    done
}

limpiar_logs() {
    rm -f "$LOG_PLANIF" "$LOG_PLACA" "$LOG_STORAGE" core/core_*.log
}

# levantar_base <config_planificador> <job_inicial>:
# Storage, Placa y Planificador, en ese orden. Los Cores los levanta cada prueba.
levantar_base() {
    levantar storage      ./bin/storage storage.config
    levantar placa        ./bin/placa placa.config
    sleep 1
    levantar planificador ./bin/planificador "$1" "$2"
    sleep 1
}

# levantar_core <id> <config>: un Core con su identificador. Su log es core/core_<id>.log
levantar_core() {
    levantar core ./bin/core "$2" "$1"
}

# ---------------------------------------------------------------------
# Configs temporales (nunca se tocan los del repo)
# ---------------------------------------------------------------------

# crear_config_planificador [CLAVE=VALOR ...]: copia el config del Planificador
# cambiando las claves indicadas. Imprime la ruta absoluta de la copia.
crear_config_planificador() {
    local destino="$TMP_DIR/planificador.config"
    cp "$CONFIG_PLANIF_BASE" "$destino"
    for par in "$@"; do
        local clave="${par%%=*}"
        sed -i "s|^${clave}=.*|${par}|" "$destino"
    done
    echo "$destino"
}

# crear_config_core <id>: copia del config del Core con el identificador en el nombre.
crear_config_core() {
    local destino="$TMP_DIR/core_$1.config"
    cp "$CONFIG_CORE_BASE" "$destino"
    echo "$destino"
}

# ---------------------------------------------------------------------
# Verificaciones
# ---------------------------------------------------------------------

# La línea tiene que aparecer
verificar() {
    if grep -qF "$2" "$1" 2>/dev/null; then
        echo "  ✅ $2"
    else
        echo "  ❌ $2"
        FALLAS=$((FALLAS + 1))
    fi
}

# La línea NO tiene que aparecer
verificar_ausente() {
    if grep -qF "$2" "$1" 2>/dev/null; then
        echo "  ❌ (no debería aparecer) $2"
        FALLAS=$((FALLAS + 1))
    else
        echo "  ✅ (no aparece) $2"
    fi
}

# La línea tiene que aparecer exactamente N veces
verificar_cantidad() {
    local cantidad
    cantidad=$(grep -cF "$2" "$1" 2>/dev/null)
    if [ "$cantidad" -eq "$3" ]; then
        echo "  ✅ $2 (aparece $cantidad veces)"
    else
        echo "  ❌ $2 (aparece $cantidad veces, se esperaban $3)"
        FALLAS=$((FALLAS + 1))
    fi
}

# verificar_orden <log> <primera> <segunda>: la primera aparición de <primera>
# tiene que estar antes que la primera aparición de <segunda>.
verificar_orden() {
    local linea_a linea_b
    linea_a=$(grep -nF "$2" "$1" 2>/dev/null | head -1 | cut -d: -f1)
    linea_b=$(grep -nF "$3" "$1" 2>/dev/null | head -1 | cut -d: -f1)
    if [ -n "$linea_a" ] && [ -n "$linea_b" ] && [ "$linea_a" -lt "$linea_b" ]; then
        echo "  ✅ \"$2\" antes que \"$3\""
    else
        echo "  ❌ \"$2\" tendría que estar antes que \"$3\""
        FALLAS=$((FALLAS + 1))
    fi
}

# Imprime el resultado y sale con 0 si no hubo fallas, 1 si hubo.
# El código de salida es lo que va a leer correr_todas.sh.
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
