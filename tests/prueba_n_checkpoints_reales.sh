#!/bin/bash
cd "$(dirname "$0")/.." || exit 1
source tests/lib_pruebas.sh

compilar_todo
limpiar_logs

DATOS="$TMP_DIR/datos"
REPORTES="$TMP_DIR/reportes.txt"
mkdir -p "$DATOS"
printf "$(printf '\\x%02x' $(seq 0 63))" > "$DATOS/datos.bin"
ESPERADO=$(printf '%02X' $(seq 0 63))

CONFIG=$(crear_config_planificador "ALGORITMO_PLANIFICACION=FIFO" "PATH_DATOS=$DATOS" \
                                   "PATH_REPORTES=$REPORTES" "RETARDO_LOADER=300")

echo "Levantando módulos..."
levantar_base "$CONFIG" "job_ckpt_guardar.txt"
levantar_core 1 "$(crear_config_core 1)"
esperar_log "$LOG_PLANIF" "## (1) finalizó su ejecución" 60

echo ""
echo "El Job 0 trabaja datos en memoria y los guarda:"
verificar "$LOG_PLANIF"   "## (0) - Solicitó syscall: LOAD_BATCH"
verificar "$LOG_PLANIF"   "## (0) - Solicitó syscall: SAVE_CHECKPOINT"
verificar "$LOG_STORAGE"  "## Solicitud Guardar Checkpoint: modelo7"
verificar "$LOG_STORAGE"  "## Guardado Checkpoint: modelo7 - Tamaño: 64 completada"
verificar "$LOG_PLANIF"   "## (0) finalizó su ejecución con motivo de EXIT"

echo "Recién después se crea el Job 1:"
verificar_orden "$LOG_PLANIF" "## (0) - Solicitó syscall: SAVE_CHECKPOINT" "## (1) Se crea el Job - Estado: NEW"

echo "El Job 1 recupera el checkpoint y lo borra:"
verificar "$LOG_PLANIF"   "## (1) - Solicitó syscall: LOAD_CHECKPOINT"
verificar "$LOG_STORAGE"  "## Solicitud Cargar Checkpoint: modelo7"
verificar "$LOG_PLANIF"   "## (1) - Solicitó syscall: DELETE_CHECKPOINT"
verificar "$LOG_STORAGE"  "## Solicitud Eliminacion Checkpoint: modelo7"
verificar "$LOG_PLANIF"   "## (1) finalizó su ejecución con motivo de EXIT"

echo "Los datos hicieron el viaje completo:"
verificar "$REPORTES" "## (1) - $ESPERADO"

echo "Sin errores:"
verificar_ausente "$LOG_PLANIF" "ERROR_STORAGE"
verificar_ausente "$LOG_PLANIF" "ERROR_SERVICIO"
verificar_ausente "$LOG_PLANIF" "OUT_OF_MEMORY"

resumen
