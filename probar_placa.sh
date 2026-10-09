#!/bin/bash
# Prueba 3b: Planificador + Placa REAL + Core de prueba
# Requiere en planificador.config: ALGORITMO_PLANIFICACION=RR y RR_QUANTUM=300

LOG_PLANIF="planificador/planificador.log"
LOG_PLACA="placa/placa.log"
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

verificar_ausente() {
    if grep -qF "$2" "$1"; then
        echo "  ❌ (no debería aparecer) $2"
        FALLAS=$((FALLAS + 1))
    else
        echo "  ✅ (no aparece) $2"
    fi
}

echo "Compilando..."
for modulo in utils storage placa planificador; do
    make -C "$modulo" > /dev/null || { echo "❌ Falló la compilación de $modulo"; exit 1; }
done
gcc -Wall tests/core_prueba.c utils/src/utils/*.c -Iutils/src -lcommons -lpthread -o tests/core_prueba \
    || { echo "❌ Falló la compilación del Core de prueba"; exit 1; }

rm -f "$LOG_PLANIF" "$LOG_PLACA" "$LOG_CORE" storage/storage.log

echo "Levantando módulos..."
levantar storage      ./bin/storage storage.config
levantar placa        ./bin/placa placa.config
sleep 1
levantar planificador ./bin/planificador config/planificador.config job_prueba.txt
sleep 1
levantar .            ./tests/core_prueba 127.0.0.1 8080
sleep 6

FALLAS=0
echo ""
echo "Creación de Jobs en la Placa real:"
verificar         "$LOG_PLACA"  "## Módulo: PLANIFICADOR"
verificar         "$LOG_PLACA"  "## JID: 0 - Job Creado"
verificar         "$LOG_PLACA"  "## JID: 1 - Job Creado"
verificar         "$LOG_PLACA"  "No se pudo crear el Job 2"

echo "Planificador:"
verificar         "$LOG_PLANIF" "## (0) Pasa del estado NEW al estado READY"
verificar         "$LOG_PLANIF" "## (1) Pasa del estado NEW al estado READY"
verificar         "$LOG_PLANIF" "## (2) finalizó su ejecución con motivo de ERROR_PLACA"
verificar_ausente "$LOG_PLANIF" "## (2) Pasa del estado NEW al estado READY"
verificar         "$LOG_PLANIF" "## (0) finalizó su ejecución con motivo de EXIT"
verificar         "$LOG_PLANIF" "## (1) finalizó su ejecución con motivo de EXIT"

echo "Esperado mientras la Placa no implemente FINALIZAR_JOB:"
verificar         "$LOG_PLANIF" "La Placa no pudo finalizar el Job 0"
verificar         "$LOG_PLACA"  "operación no soportada todavía: 13"

echo ""
if [ $FALLAS -eq 0 ]; then
    echo "Todo OK"
else
    echo "$FALLAS verificación(es) fallaron."
fi