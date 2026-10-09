#!/bin/bash
cd "$(dirname "$0")/.." || exit 1
# Prueba B3: grado de multiprogramación. Con grado 1, un Job nuevo espera en NEW
# hasta que otro termine y libere su lugar en la Placa.
source tests/lib_pruebas.sh

compilar_todo
limpiar_logs

CONFIG=$(crear_config_planificador "GRADO_MULTIPROGRAMACION=1")

echo "Levantando módulos..."
levantar_base "$CONFIG" "job_padre.txt"
levantar_core 1 "$(crear_config_core 1)"
sleep 4

echo ""
echo "Los dos Jobs terminan:"
verificar "$LOG_PLANIF" "## (0) finalizó su ejecución con motivo de EXIT"
verificar "$LOG_PLANIF" "## (1) finalizó su ejecución con motivo de EXIT"

echo "El Job 1 se crea, pero espera en NEW hasta que el 0 libera el cupo:"
verificar       "$LOG_PLANIF" "## (1) Se crea el Job - Estado: NEW"
verificar_orden "$LOG_PLANIF" "## (0) finalizó su ejecución" "## (1) Pasa del estado NEW al estado READY"

echo "En la Placa, el Job 1 recién existe cuando el 0 ya no:"
verificar_orden "$LOG_PLACA" "JID: 0 - Job Finalizado" "## JID: 1 - Job Creado"

echo "El tiempo en NEW del Job 1 refleja la espera:"
if grep -F "## (1) finalizó su ejecución" "$LOG_PLANIF" | grep -qE "Tiempo en NEW: [0-9]{3,} ms"; then
    echo "  ✅ Tiempo en NEW del Job 1 >= 100 ms"
else
    echo "  ❌ Tiempo en NEW del Job 1 >= 100 ms"
    FALLAS=$((FALLAS + 1))
fi

echo ""
echo "Planificación:"
grep -E "Se crea|Pasa del estado|finalizó" "$LOG_PLANIF"

resumen