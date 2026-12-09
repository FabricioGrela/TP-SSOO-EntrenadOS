#!/bin/bash
cd "$(dirname "$0")/.." || exit 1
source tests/lib_pruebas.sh

LOG_CORE_PRUEBA="core_prueba.log"
LOG_PLACA_PRUEBA="placa_prueba.log"

compilar_todo
echo "Compilando los módulos de prueba..."
gcc -Wall tests/core_prueba.c  utils/src/utils/*.c -Iutils/src -lcommons -lpthread -o tests/core_prueba \
    || { echo "MAL Falló la compilación del Core de prueba"; exit 1; }
gcc -Wall tests/placa_prueba.c utils/src/utils/*.c -Iutils/src -lcommons -lpthread -o tests/placa_prueba \
    || { echo "MAL Falló la compilación de la Placa de prueba"; exit 1; }

limpiar_logs
rm -f "$LOG_CORE_PRUEBA" "$LOG_PLACA_PRUEBA"

CONFIG=$(crear_config_planificador "ALGORITMO_PLANIFICACION=FIFO")

echo "Levantando módulos..."
levantar storage      ./bin/storage storage.config
levantar .            ./tests/placa_prueba 8081
sleep 1
levantar planificador ./bin/planificador "$CONFIG" job_prueba
sleep 1
levantar .            ./tests/core_prueba 127.0.0.1 8080
sleep 6

echo ""
echo "El Job pasa por BLOCKED durante el Page Fault:"
verificar       "$LOG_PLANIF" "## (0) Pasa del estado EXEC al estado BLOCKED"
verificar       "$LOG_PLANIF" "## (0) Pasa del estado BLOCKED al estado READY"
verificar_orden "$LOG_PLANIF" "## (0) Pasa del estado EXEC al estado BLOCKED" "## (0) Pasa del estado BLOCKED al estado READY"

echo "La Placa carga la página pedida:"
verificar "$LOG_PLACA_PRUEBA" "JID: 0 - Página 7 cargada"
verificar "$LOG_PLACA_PRUEBA" "JID: 1 - Página 7 cargada"

echo "El Core queda libre mientras se carga la página:"
verificar_orden "$LOG_PLANIF" "## (0) Pasa del estado EXEC al estado BLOCKED" "## (1) Pasa del estado READY al estado EXEC"
verificar_orden "$LOG_PLANIF" "## (1) Pasa del estado READY al estado EXEC"   "## (0) Pasa del estado BLOCKED al estado READY"

echo "El Job repite la instrucción del Page Fault al volver:"
verificar "$LOG_CORE_PRUEBA" "Job 0 devuelto por Page Fault (página 7) con PC = 3"
verificar "$LOG_CORE_PRUEBA" "Recibí Job 0 con PC = 3"

echo "Estadísticas y fin:"
verificar_cantidad "$LOG_PLANIF" "Page Faults: 1" 2
verificar "$LOG_PLANIF" "## (0) finalizó su ejecución con motivo de EXIT"
verificar "$LOG_PLANIF" "## (1) finalizó su ejecución con motivo de EXIT"

echo ""
echo "Planificación:"
grep -E "Pasa del estado|finalizó" "$LOG_PLANIF"

resumen
