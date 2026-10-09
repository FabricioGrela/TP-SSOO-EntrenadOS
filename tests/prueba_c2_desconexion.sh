#!/bin/bash
cd "$(dirname "$0")/.." || exit 1
# Prueba C2: un Core se desconecta con un Job en ejecución, y después se conecta uno nuevo.
# El Job del Core caído vuelve a READY y lo terminan los otros Cores.
source tests/lib_pruebas.sh

compilar_todo
limpiar_logs

echo "Levantando módulos..."
levantar_base "config/planificador.config" "job_largo_padre.txt"
levantar_core 1 "$(crear_config_core 1)"
levantar_core 2 "$(crear_config_core 2)"
PID_CORE_2=$ULTIMO_PID
sleep 1

echo "Matando el Core 2 en medio de la ejecución..."
kill -9 "$PID_CORE_2"
sleep 0.5

echo "Conectando el Core 3..."
levantar_core 3 "$(crear_config_core 3)"
sleep 5

echo ""
echo "El Planificador detecta la desconexión:"
verificar "$LOG_PLANIF" "Core desconectado"

echo "El Job del Core caído vuelve a READY (un EXEC -> READY más que los desalojos):"
EXEC_A_READY=$(grep -cE "## \([0-9]+\) Pasa del estado EXEC al estado READY" "$LOG_PLANIF")
DESALOJOS=$(grep -c "Desalojado por fin de quantum" "$LOG_PLANIF")
if [ $((EXEC_A_READY - DESALOJOS)) -eq 1 ]; then
    echo "  ✅ $EXEC_A_READY pasajes EXEC -> READY = $DESALOJOS desalojos + 1 rescate"
else
    echo "  ❌ $EXEC_A_READY pasajes EXEC -> READY y $DESALOJOS desalojos (se esperaba una diferencia de 1)"
    FALLAS=$((FALLAS + 1))
fi

echo "El Planificador acepta al Core 3 y le da trabajo:"
verificar_cantidad "$LOG_PLANIF" "## Módulo: CORE" 3
verificar "core/core_3.log" "## Conectado a Planificador exitosamente"
verificar "core/core_3.log" "Ejecutando"

echo "Los dos Jobs terminan igual:"
verificar "$LOG_PLANIF" "## (0) finalizó su ejecución con motivo de EXIT"
verificar "$LOG_PLANIF" "## (1) finalizó su ejecución con motivo de EXIT"

echo "La desconexión en la Placa no usa ##:"
verificar         "$LOG_PLACA" "Se desconectó un cliente (CORE)"
verificar_ausente "$LOG_PLACA" "## Se desconectó un cliente"

resumen