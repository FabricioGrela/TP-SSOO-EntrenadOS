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
levantar .            ./tests/core_prueba 127.0.0.1 8080 memoria
sleep 6

FIN_JOB_0=$(grep -F "## (0) finalizó su ejecución" "$LOG_PLANIF")
FIN_JOB_1=$(grep -F "## (1) finalizó su ejecución" "$LOG_PLANIF")

echo ""
echo "ALLOC y FREE del Job 0:"
verificar_cantidad "$LOG_PLANIF" "## (0) - Solicitó syscall: ALLOC" 2
verificar_cantidad "$LOG_PLANIF" "## (0) - Solicitó syscall: FREE" 1
verificar "$LOG_PLACA_PRUEBA" "JID: 0 - ALLOC de 1000 bytes en la dirección 0"
verificar "$LOG_PLACA_PRUEBA" "JID: 0 - ALLOC de 500 bytes en la dirección 1000"
verificar "$LOG_PLACA_PRUEBA" "JID: 0 - FREE de la dirección 0"
verificar "$LOG_CORE_PRUEBA"  "Job 0 recibió la dirección 0"
verificar "$LOG_CORE_PRUEBA"  "Job 0 recibió la dirección 1000"

echo "La memoria máxima es el pico, no lo que queda al final:"
if echo "$FIN_JOB_0" | grep -qF "Memoria máxima: 1500 bytes"; then
    echo "  Job 0: Memoria máxima: 1500 bytes"
else
    echo "  MAL Job 0: Memoria máxima: 1500 bytes"
    FALLAS=$((FALLAS + 1))
fi
if echo "$FIN_JOB_0" | grep -qF "Syscalls: 6"; then
    echo "  Job 0: Syscalls: 6 (2 INIT_JOB, 2 ALLOC, 1 FREE, 1 EXIT)"
else
    echo "  MAL Job 0: Syscalls: 6 (2 INIT_JOB, 2 ALLOC, 1 FREE, 1 EXIT)"
    FALLAS=$((FALLAS + 1))
fi
verificar "$LOG_PLANIF" "## (0) finalizó su ejecución con motivo de EXIT"

echo "ALLOC rechazado: el Job 1 termina con OUT_OF_MEMORY:"
verificar "$LOG_PLANIF"       "## (1) - Solicitó syscall: ALLOC"
verificar "$LOG_PLACA_PRUEBA" "JID: 1 - ALLOC rechazado (999999 bytes)"
verificar "$LOG_CORE_PRUEBA"  "Job 1 devuelto por error de memoria"
verificar "$LOG_PLANIF"       "## (1) Pasa del estado EXEC al estado EXIT"
verificar "$LOG_PLANIF"       "## (1) finalizó su ejecución con motivo de OUT_OF_MEMORY"
verificar "$LOG_PLACA_PRUEBA" "JID: 1 - Job Finalizado"
if echo "$FIN_JOB_1" | grep -qF "Memoria máxima: 0 bytes"; then
    echo "  Job 1: Memoria máxima: 0 bytes"
else
    echo "  MAL Job 1: Memoria máxima: 0 bytes"
    FALLAS=$((FALLAS + 1))
fi

resumen
