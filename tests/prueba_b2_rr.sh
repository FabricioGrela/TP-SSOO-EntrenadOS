#!/bin/bash
cd "$(dirname "$0")/.." || exit 1
# Prueba B2: Round Robin. Dos Jobs se alternan por quantum, y cada ráfaga
# desalojada dura lo que dice RR_QUANTUM (ni menos, ni mucho más).
source tests/lib_pruebas.sh

LOG_CORE="core/core_1.log"
QUANTUM=$(grep "^RR_QUANTUM=" "$CONFIG_PLANIF_BASE" | cut -d= -f2)
MARGEN=100

compilar_todo
limpiar_logs

CONFIG=$(crear_config_planificador "ALGORITMO_PLANIFICACION=RR")

echo "Levantando módulos..."
levantar_base "$CONFIG" "job_padre.txt"
levantar_core 1 "$(crear_config_core 1)"
sleep 4

echo ""
echo "Los dos Jobs se alternan por quantum:"
verificar "$LOG_PLANIF" "## (0) - Solicitó syscall: INIT_JOB"
verificar "$LOG_PLANIF" "## (1) Pasa del estado NEW al estado READY"
verificar "$LOG_PLANIF" "## (0) - Desalojado por fin de quantum"
verificar "$LOG_PLANIF" "## (1) - Desalojado por fin de quantum"
verificar "$LOG_CORE"   "## Interrupción recibida"

echo "El contexto sobrevive a cada desalojo:"
verificar_cantidad "$LOG_CORE" "## JID: 0 - Ejecutando: INIT_JOB - job_loop.txt" 1
verificar_cantidad "$LOG_CORE" "## JID: 0 - Ejecutando: SUB - AX 1" 40
verificar_cantidad "$LOG_CORE" "## JID: 1 - Ejecutando: SUB - BX 1" 40

echo "Los dos Jobs terminan:"
verificar "$LOG_PLANIF" "## (0) finalizó su ejecución con motivo de EXIT"
verificar "$LOG_PLANIF" "## (1) finalizó su ejecución con motivo de EXIT"

# Duración de cada ráfaga desalojada: desde READY -> EXEC hasta el desalojo de ese Job
RAFAGAS=$(grep -E "Pasa del estado READY al estado EXEC|Desalojado por fin de quantum" "$LOG_PLANIF" | awk '
{
    split($2, t, ":")
    ms = t[1] * 3600000 + t[2] * 60000 + t[3] * 1000 + t[4]
    jid = $0
    sub(/.*## \(/, "", jid)
    sub(/\).*/, "", jid)
    if ($0 ~ /READY al estado EXEC/) {
        inicio[jid] = ms
    } else if (jid in inicio) {
        print ms - inicio[jid]
        delete inicio[jid]
    }
}')

MINIMA=$(echo "$RAFAGAS" | sort -n | head -1)
MAXIMA=$(echo "$RAFAGAS" | sort -n | tail -1)
CANTIDAD=$(echo "$RAFAGAS" | grep -c .)

echo "Cada ráfaga desalojada respeta el quantum de $QUANTUM ms ($CANTIDAD ráfagas, de $MINIMA a $MAXIMA ms):"
if [ "$CANTIDAD" -gt 0 ] && [ "$MINIMA" -ge "$QUANTUM" ]; then
    echo "  ✅ Ninguna dura menos de $QUANTUM ms"
else
    echo "  ❌ Hay ráfagas de menos de $QUANTUM ms: un Job fue desalojado antes de tiempo"
    FALLAS=$((FALLAS + 1))
fi
if [ "$CANTIDAD" -gt 0 ] && [ "$MAXIMA" -le $((QUANTUM + MARGEN)) ]; then
    echo "  ✅ Ninguna dura más de $((QUANTUM + MARGEN)) ms"
else
    echo "  ❌ Hay ráfagas de más de $((QUANTUM + MARGEN)) ms: el desalojo llegó tarde"
    FALLAS=$((FALLAS + 1))
fi

resumen