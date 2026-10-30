#!/bin/bash
cd "$(dirname "$0")/.." || exit 1
# Prueba E: INIT_JOB de un archivo que no existe, con la Placa y el Core reales.
# El Job nuevo termina con ERROR_PLACA y el que lo pidió sigue como si nada.
source tests/lib_pruebas.sh

LOG_CORE="core/core_1.log"

compilar_todo
limpiar_logs

echo "Levantando módulos..."
levantar_base "config/planificador.config" "job_error.txt"
levantar_core 1 "$(crear_config_core 1)"
sleep 3

echo ""
echo "La Placa real no puede crear el Job 1:"
verificar "$LOG_PLACA" "No se pudo crear el Job 1 (archivo: no_existe.txt)"
verificar_ausente "$LOG_PLACA" "## JID: 1 - Job Creado"

echo "El Job 1 termina con ERROR_PLACA, sin pasar por READY:"
verificar         "$LOG_PLANIF" "## (1) Se crea el Job - Estado: NEW"
verificar         "$LOG_PLANIF" "## (1) Pasa del estado NEW al estado EXIT"
verificar         "$LOG_PLANIF" "## (1) finalizó su ejecución con motivo de ERROR_PLACA"
verificar_ausente "$LOG_PLANIF" "## (1) Pasa del estado NEW al estado READY"

echo "A la Placa no se le pide finalizar un Job que nunca tuvo:"
verificar_ausente "$LOG_PLACA" "No se pudo finalizar el Job 1"
verificar_ausente "$LOG_PLANIF" "La Placa no pudo finalizar el Job 1"

echo "El Job 0 sigue como si nada:"
verificar_cantidad "$LOG_CORE" "## JID: 0 - Ejecutando: SUB - AX 1" 5
verificar          "$LOG_PLANIF" "## (0) finalizó su ejecución con motivo de EXIT"
verificar_ausente "$LOG_PLACA" "No se pudo finalizar el Job 0"

resumen