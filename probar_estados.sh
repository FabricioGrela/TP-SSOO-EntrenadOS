#!/bin/bash
# Prueba del flujo de estados del Planificador (Check 2 - paso 1)

LOG_PLANIF="planificador/planificador.log"
PIDS=()

cleanup() {
    for pid in "${PIDS[@]}"; do
        kill "$pid" 2>/dev/null
    done
    wait 2>/dev/null
}
trap cleanup EXIT

levantar() {
    local dir=$1
    shift
    ( cd "$dir" && exec "$@" ) > /dev/null 2>&1 &
    PIDS+=($!)
}

verificar() {
    if grep -qF "$1" "$LOG_PLANIF"; then
        echo "  ✅ $1"
    else
        echo "  ❌ $1"
        FALLAS=$((FALLAS + 1))
    fi
}

echo "Compilando..."
for modulo in utils storage placa planificador core; do
    make -C "$modulo" > /dev/null || { echo "❌ Falló la compilación de $modulo"; exit 1; }
done

rm -f "$LOG_PLANIF"

echo "Levantando módulos..."
levantar storage      ./bin/storage storage.config
levantar placa        ./bin/placa placa.config
sleep 1
levantar planificador ./bin/planificador config/planificador.config job_prueba
sleep 1
levantar core         ./bin/core core.config 1
sleep 2

echo ""
echo "Resultados:"
FALLAS=0
verificar "## (0) Se crea el Job - Estado: NEW"
verificar "## (0) Pasa del estado NEW al estado READY"
verificar "## (0) Pasa del estado READY al estado EXEC"
verificar "## (0) Pasa del estado EXEC al estado READY"

echo ""
if [ $FALLAS -eq 0 ]; then
    echo "Todo OK"
else
    echo "$FALLAS verificación(es) fallaron. Revisá $LOG_PLANIF"
fi