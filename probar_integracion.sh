#!/bin/bash
# Prueba 3c: Planificador + Placa REAL + Core REAL con job_prueba.txt

LOG_PLANIF="planificador/planificador.log"
LOG_PLACA="placa/placa.log"
LOG_CORE="core/core_1.log"
PIDS=()

cleanup() {
    for pid in "${PIDS[@]}"; do kill "$pid" 2>/dev/null; done
    wait 2>/dev/null
}
trap cleanup EXIT

levantar() {
    local dir=$1; shift
    ( cd "$dir" && exec "$@" ) > /dev/null 2>&1 &
    PIDS+=($!)
}

verificar() {
    if grep -qF "$2" "$1"; then
        echo "  ✅ $2"
    else
        echo "  ❌ $2"
        FALLAS=$((FALLAS + 1))
    fi
}

# La línea tiene que aparecer exactamente N veces
verificar_cantidad() {
    local cantidad
    cantidad=$(grep -cF "$2" "$1")
    if [ "$cantidad" -eq "$3" ]; then
        echo "  ✅ $2 (aparece $cantidad veces)"
    else
        echo "  ❌ $2 (aparece $cantidad veces, se esperaban $3)"
        FALLAS=$((FALLAS + 1))
    fi
}

echo "Compilando..."
for modulo in utils storage placa planificador core; do
    make -C "$modulo" > /dev/null || { echo "❌ Falló la compilación de $modulo"; exit 1; }
done

rm -f "$LOG_PLANIF" "$LOG_PLACA" "$LOG_CORE" storage/storage.log

echo "Levantando módulos..."
levantar storage      ./bin/storage storage.config
levantar placa        ./bin/placa placa.config
sleep 1
levantar planificador ./bin/planificador config/planificador.config job_prueba.txt
sleep 1
levantar core         ./bin/core core.config 1
sleep 3

FALLAS=0
echo ""
echo "Planificador:"
verificar "$LOG_PLANIF" "## (0) Pasa del estado NEW al estado READY"
verificar "$LOG_PLANIF" "## (0) Pasa del estado READY al estado EXEC"
verificar "$LOG_PLANIF" "## (0) - Solicitó syscall: EXIT"
verificar "$LOG_PLANIF" "## (0) finalizó su ejecución con motivo de EXIT"

echo "Core real:"
verificar          "$LOG_CORE" "## JID: 0 - FETCH - Program Counter: 0"
verificar          "$LOG_CORE" "## JID: 0 - Ejecutando: SET - AX 3"
verificar_cantidad "$LOG_CORE" "## JID: 0 - Ejecutando: SUB - AX 1" 3
verificar_cantidad "$LOG_CORE" "## JID: 0 - Ejecutando: JNZ - AX 1" 3
verificar          "$LOG_CORE" "## JID: 0 - Ejecutando: NOOP"
verificar          "$LOG_CORE" "## JID: 0 - Ejecutando: EXIT"

echo "Placa real:"
verificar "$LOG_PLACA" "## Módulo: CORE"
verificar "$LOG_PLACA" "## JID: 0 - Obtener instrucción: 0 - Instrucción: SET AX 3"
verificar "$LOG_PLACA" "## JID: 0 - Obtener instrucción: 4 - Instrucción: EXIT"

echo ""
if [ $FALLAS -eq 0 ]; then
    echo "Todo OK"
else
    echo "$FALLAS verificación(es) fallaron."
fi

echo ""
echo "Ejecución del Core, instrucción por instrucción:"
grep -E "FETCH|Ejecutando" "$LOG_CORE"