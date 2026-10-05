#!/bin/bash
# Prueba del cambio de contexto con el Core de prueba (Check 2 - paso 3)

LOG_PLANIF="planificador/planificador.log"
LOG_CORE="core_prueba.log"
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

echo "Compilando..."
for modulo in utils storage placa planificador; do
    make -C "$modulo" > /dev/null || { echo "❌ Falló la compilación de $modulo"; exit 1; }
done
gcc -Wall tests/core_prueba.c utils/src/utils/*.c -Iutils/src -lcommons -lpthread -o tests/core_prueba \
    || { echo "❌ Falló la compilación del Core de prueba"; exit 1; }

rm -f "$LOG_PLANIF" "$LOG_CORE"

echo "Levantando módulos..."
levantar storage      ./bin/storage storage.config
levantar placa        ./bin/placa placa.config
sleep 1
levantar planificador ./bin/planificador config/planificador.config job_prueba
sleep 1
levantar .            ./tests/core_prueba 127.0.0.1 8080
sleep 3

echo ""
echo "Planificador:"
FALLAS=0
verificar "$LOG_PLANIF" "## (0) Pasa del estado READY al estado EXEC"
verificar "$LOG_PLANIF" "## (0) Pasa del estado EXEC al estado READY"

echo "Core de prueba (el contexto viaja y vuelve):"
verificar "$LOG_CORE" "Recibí Job 0 con PC = 0"
verificar "$LOG_CORE" "Recibí Job 0 con PC = 1"
verificar "$LOG_CORE" "Recibí Job 0 con PC = 2"
verificar "$LOG_PLANIF" "## (0) - Solicitó syscall: EXIT"
verificar "$LOG_PLANIF" "## (0) Pasa del estado EXEC al estado EXIT"
verificar "$LOG_PLANIF" "## (0) finalizó su ejecución con motivo de EXIT"

echo ""
if [ $FALLAS -eq 0 ]; then
    echo "Todo OK"
else
    echo "$FALLAS verificación(es) fallaron."
fi