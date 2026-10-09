#!/bin/bash
cd "$(dirname "$0")/.." || exit 1
# Prueba del Planificador aislado: Core y Placa de prueba, ningún módulo real de los demás.
# Si una prueba con los módulos reales falla y esta no, el problema no está en el Planificador.
source tests/lib_pruebas.sh

LOG_CORE_PRUEBA="core_prueba.log"
LOG_PLACA_PRUEBA="placa_prueba.log"

compilar_todo
echo "Compilando los módulos de prueba..."
gcc -Wall tests/core_prueba.c  utils/src/utils/*.c -Iutils/src -lcommons -lpthread -o tests/core_prueba \
    || { echo "❌ Falló la compilación del Core de prueba"; exit 1; }
gcc -Wall tests/placa_prueba.c utils/src/utils/*.c -Iutils/src -lcommons -lpthread -o tests/placa_prueba \
    || { echo "❌ Falló la compilación de la Placa de prueba"; exit 1; }

limpiar_logs
rm -f "$LOG_CORE_PRUEBA" "$LOG_PLACA_PRUEBA"

echo "Levantando módulos..."
levantar storage      ./bin/storage storage.config
levantar .            ./tests/placa_prueba 8081
sleep 1
levantar planificador ./bin/planificador config/planificador.config job_prueba
sleep 1
levantar .            ./tests/core_prueba 127.0.0.1 8080
sleep 6

echo ""
echo "Job 0:"
verificar "$LOG_PLANIF" "## (0) Pasa del estado READY al estado EXEC"
verificar "$LOG_PLANIF" "## (0) - Solicitó syscall: INIT_JOB"
verificar "$LOG_PLANIF" "## (0) - Desalojado por fin de quantum"
verificar "$LOG_PLANIF" "## (0) finalizó su ejecución con motivo de EXIT"

echo "Job 1 (INIT_JOB que la Placa acepta):"
verificar "$LOG_PLANIF" "## (1) Se crea el Job - Estado: NEW"
verificar "$LOG_PLANIF" "## (1) Pasa del estado NEW al estado READY"
verificar "$LOG_PLANIF" "## (1) Pasa del estado READY al estado EXEC"
verificar "$LOG_PLANIF" "## (1) - Desalojado por fin de quantum"
verificar "$LOG_PLANIF" "## (1) finalizó su ejecución con motivo de EXIT"

echo "Job 2 (INIT_JOB que la Placa rechaza):"
verificar         "$LOG_PLANIF" "## (2) Se crea el Job - Estado: NEW"
verificar         "$LOG_PLANIF" "## (2) Pasa del estado NEW al estado EXIT"
verificar         "$LOG_PLANIF" "## (2) finalizó su ejecución con motivo de ERROR_PLACA"
verificar_ausente "$LOG_PLANIF" "## (2) Pasa del estado NEW al estado READY"

echo "Placa de prueba:"
verificar         "$LOG_PLACA_PRUEBA" "## JID: 0 - Job Creado"
verificar         "$LOG_PLACA_PRUEBA" "## JID: 1 - Job Creado"
verificar         "$LOG_PLACA_PRUEBA" "JID: 2 - Creación rechazada"
verificar         "$LOG_PLACA_PRUEBA" "JID: 0 - Job Finalizado"
verificar         "$LOG_PLACA_PRUEBA" "JID: 1 - Job Finalizado"
verificar_ausente "$LOG_PLACA_PRUEBA" "JID: 2 - Job Finalizado"

echo "Core de prueba:"
verificar "$LOG_CORE_PRUEBA" "Recibí Job 0 con PC = 0"
verificar "$LOG_CORE_PRUEBA" "Recibí Job 1 con PC = 0"
verificar "$LOG_CORE_PRUEBA" "Job 0 terminó con EXIT"
verificar "$LOG_CORE_PRUEBA" "Job 1 terminó con EXIT"

resumen