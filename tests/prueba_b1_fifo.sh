#!/bin/bash
cd "$(dirname "$0")/.." || exit 1
# Prueba B1: FIFO. Sin desalojos, y cada Job ejecuta completo en orden de llegada.
source tests/lib_pruebas.sh

LOG_CORE="core/core_1.log"

compilar_todo
limpiar_logs

CONFIG=$(crear_config_planificador "ALGORITMO_PLANIFICACION=FIFO")

echo "Levantando módulos..."
levantar_base "$CONFIG" "job_fifo_padre.txt"
levantar_core 1 "$(crear_config_core 1)"
sleep 4

echo ""
echo "Los tres Jobs terminan:"
verificar "$LOG_PLANIF" "## (0) finalizó su ejecución con motivo de EXIT"
verificar "$LOG_PLANIF" "## (1) finalizó su ejecución con motivo de EXIT"
verificar "$LOG_PLANIF" "## (2) finalizó su ejecución con motivo de EXIT"

echo "Sin desalojos:"
verificar_ausente "$LOG_PLANIF" "Desalojado por fin de quantum"
verificar_ausente "$LOG_CORE"   "## Interrupción recibida"

echo "Cada Job ejecuta completo, en orden de llegada:"
verificar_orden "$LOG_PLANIF" "## (1) Pasa del estado NEW al estado READY" "## (2) Pasa del estado NEW al estado READY"
verificar_orden "$LOG_PLANIF" "## (0) finalizó su ejecución"               "## (1) Pasa del estado READY al estado EXEC"
verificar_orden "$LOG_PLANIF" "## (1) finalizó su ejecución"               "## (2) Pasa del estado READY al estado EXEC"

echo "Cada Job pasa por EXEC una sola vez:"
verificar_cantidad "$LOG_PLANIF" "## (0) Pasa del estado READY al estado EXEC" 1
verificar_cantidad "$LOG_PLANIF" "## (1) Pasa del estado READY al estado EXEC" 1
verificar_cantidad "$LOG_PLANIF" "## (2) Pasa del estado READY al estado EXEC" 1
verificar_cantidad "$LOG_PLANIF" "Transiciones READY->EXEC: 1" 3

echo ""
echo "Planificación:"
grep -E "Pasa del estado|Desalojado|finalizó" "$LOG_PLANIF"

resumen