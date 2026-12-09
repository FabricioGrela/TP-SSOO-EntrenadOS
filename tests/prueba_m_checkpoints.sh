#!/bin/bash
cd "$(dirname "$0")/.." || exit 1
source tests/lib_pruebas.sh

LOG_CORE_PRUEBA="core_prueba.log"
LOG_PLACA_PRUEBA="placa_prueba.log"
LOG_STORAGE_PRUEBA="storage_prueba.log"

compilar_todo
echo "Compilando los módulos de prueba..."
for modulo in core_prueba placa_prueba storage_prueba; do
    gcc -Wall tests/$modulo.c utils/src/utils/*.c -Iutils/src -lcommons -lpthread -o tests/$modulo \
        || { echo "MAL Falló la compilación de $modulo"; exit 1; }
done

limpiar_logs
rm -f "$LOG_CORE_PRUEBA" "$LOG_PLACA_PRUEBA" "$LOG_STORAGE_PRUEBA"

HEXA=$(printf '%02x' $(seq 44 59))
CONFIG=$(crear_config_planificador "ALGORITMO_PLANIFICACION=FIFO")

echo "Levantando módulos..."
levantar .            ./tests/storage_prueba 8082
levantar .            ./tests/placa_prueba 8081
sleep 1
levantar planificador ./bin/planificador "$CONFIG" job_prueba
sleep 1
levantar .            ./tests/core_prueba 127.0.0.1 8080 checkpoints
sleep 6

FIN_JOB_0=$(grep -F "## (0) finalizó su ejecución" "$LOG_PLANIF")

echo ""
echo "El Job 0 pide las tres syscalls de checkpoints:"
verificar "$LOG_PLANIF" "## (0) - Solicitó syscall: SAVE_CHECKPOINT"
verificar "$LOG_PLANIF" "## (0) - Solicitó syscall: LOAD_CHECKPOINT"
verificar "$LOG_PLANIF" "## (0) - Solicitó syscall: DELETE_CHECKPOINT"

echo "SAVE: lee la memoria del Job y la guarda en el Storage:"
verificar "$LOG_PLANIF"         "## (0) - Lectura - Dirección Física: 300 - Tamaño: 16"
verificar "$LOG_PLACA_PRUEBA"   "JID: 0 - Lectura en 300 de 16 bytes"
verificar "$LOG_STORAGE_PRUEBA" "Checkpoint modelo7 guardado (16 bytes): $HEXA"

echo "LOAD: trae los datos del Storage y los escribe en otra dirección:"
verificar "$LOG_STORAGE_PRUEBA" "Checkpoint modelo7 cargado (16 bytes)"
verificar "$LOG_PLANIF"         "## (0) - Escritura - Dirección Física: 800 - Tamaño: 16"
verificar "$LOG_PLACA_PRUEBA"   "JID: 0 - Escritura en 800 de 16 bytes: $HEXA"

echo "DELETE: lo borra del Storage:"
verificar "$LOG_STORAGE_PRUEBA" "Checkpoint modelo7 eliminado"

echo "DELETE de un checkpoint que no existe: el Job sigue:"
verificar_cantidad "$LOG_PLANIF" "## (0) - Solicitó syscall: DELETE_CHECKPOINT" 2
verificar "$LOG_STORAGE_PRUEBA" "Checkpoint ckpt_inexistente no existe"

echo "Bloqueo y deslockeo:"
verificar_cantidad "$LOG_PLANIF"       "## (0) Pasa del estado EXEC al estado BLOCKED" 5
verificar_cantidad "$LOG_PLACA_PRUEBA" "JID: 0 - Páginas deslockeadas" 2
verificar_cantidad "$LOG_PLANIF"       "## (0) - Deslockeo de páginas" 2
verificar "$LOG_PLANIF" "## (0) finalizó su ejecución con motivo de EXIT"
if echo "$FIN_JOB_0" | grep -qF "Syscalls: 7"; then
    echo "  Job 0: Syscalls: 7 (2 INIT_JOB, SAVE, LOAD, 2 DELETE, EXIT)"
else
    echo "  MAL Job 0: Syscalls: 7 (2 INIT_JOB, SAVE, LOAD, 2 DELETE, EXIT)"
    FALLAS=$((FALLAS + 1))
fi

echo "Un LOAD de un checkpoint que no existe termina el Job:"
verificar "$LOG_PLANIF"         "## (1) - Solicitó syscall: LOAD_CHECKPOINT"
verificar "$LOG_STORAGE_PRUEBA" "Checkpoint ckpt_inexistente no existe"
verificar "$LOG_PLANIF"         "## (1) finalizó su ejecución con motivo de ERROR_STORAGE"
verificar "$LOG_PLACA_PRUEBA"   "JID: 1 - Páginas deslockeadas"
verificar_ausente "$LOG_PLACA_PRUEBA" "JID: 1 - Escritura"

resumen
