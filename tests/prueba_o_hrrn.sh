#!/bin/bash
cd "$(dirname "$0")/.." || exit 1
source tests/lib_pruebas.sh

compilar_todo
echo "Compilando los módulos de prueba..."
for modulo in core_prueba placa_prueba; do
    gcc -Wall tests/$modulo.c utils/src/utils/*.c -Iutils/src -lcommons -lpthread -o tests/$modulo \
        || { echo "MAL Falló la compilación de $modulo"; exit 1; }
done

limpiar_logs
rm -f core_prueba.log placa_prueba.log

CONFIG=$(crear_config_planificador "ALGORITMO_PLANIFICACION=HRRN" "ESTIMACION_INICIAL=100" "HRRN_ALFA=0.8")

echo "Levantando módulos..."
levantar storage      ./bin/storage storage.config
levantar .            ./tests/placa_prueba 8081
sleep 1
levantar planificador ./bin/planificador "$CONFIG" job_prueba
sleep 1
levantar .            ./tests/core_prueba 127.0.0.1 8080 hrrn
for jid in 0 1 2; do
    esperar_log "$LOG_PLANIF" "## ($jid) finalizó su ejecución" 30
done

RESULTADO=$(grep -E "Prioridad HRRN calculada|Pasa del estado READY al estado EXEC" "$LOG_PLANIF" | awk '
BEGIN { n = 0; max = -1 }
/Prioridad HRRN calculada/ {
    jid = $0; sub(/.*## \(/, "", jid); sub(/\).*/, "", jid)
    p = $0; sub(/.*calculada: /, "", p); sub(/ -.*/, "", p)
    n++; cand[n] = jid; prio[jid] = p + 0
    if (p + 0 > max) max = p + 0
    next
}
{
    jid = $0; sub(/.*## \(/, "", jid); sub(/\).*/, "", jid)
    if (n > 0) {
        elecciones++
        if (prio[jid] < max - 0.005) mal++
        if (n >= 2 && jid != cand[1]) no_fifo++
    }
    n = 0; max = -1; split("", prio)
}
END { printf "%d %d %d\n", elecciones, mal, no_fifo }')
read ELECCIONES MAL NO_FIFO <<< "$RESULTADO"

echo ""
echo "Cada elección se hace por prioridad:"
if [ "$ELECCIONES" -gt 0 ] && [ "$MAL" -eq 0 ]; then
    echo "  $ELECCIONES elecciones, en todas ganó el de mayor prioridad"
else
    echo "  MAL $MAL de $ELECCIONES elecciones no eligieron al de mayor prioridad"
    FALLAS=$((FALLAS + 1))
fi
if [ "$NO_FIFO" -ge 1 ]; then
    echo "  $NO_FIFO elecciones donde HRRN eligió distinto que FIFO"
else
    echo "  MAL Ninguna elección distinta de FIFO: la prueba no demuestra HRRN"
    FALLAS=$((FALLAS + 1))
fi

echo "Las estimaciones arrancan en ESTIMACION_INICIAL y se actualizan con cada ráfaga:"
verificar "$LOG_PLANIF" "Estimación próxima ráfaga: 100"
if grep -qE "## \(0\) - Prioridad HRRN calculada: [0-9.]+ - Estimación próxima ráfaga: 1[45][0-9][0-9]$" "$LOG_PLANIF"; then
    echo "  Job 0 tras su ráfaga de 1800 ms: estimación cercana a 1460"
else
    echo "  MAL Job 0 tras su ráfaga de 1800 ms: estimación cercana a 1460"
    FALLAS=$((FALLAS + 1))
fi

echo "Sin desalojo y todos terminan:"
verificar_ausente "$LOG_PLANIF" "Desalojado por fin de quantum"
for jid in 0 1 2; do
    verificar "$LOG_PLANIF" "## ($jid) finalizó su ejecución con motivo de EXIT"
done

echo ""
echo "Elecciones:"
grep -E "Prioridad HRRN calculada|Pasa del estado READY al estado EXEC" "$LOG_PLANIF" | sed 's/.*: ## /  /' | head -30

resumen
