#!/bin/bash
cd "$(dirname "$0")/.." || exit 1
source tests/lib_pruebas.sh

LOG_PLACA_PRUEBA="placa_prueba.log"

compilar_todo
echo "Compilando los módulos de prueba..."
gcc -Wall tests/core_prueba.c  utils/src/utils/*.c -Iutils/src -lcommons -lpthread -o tests/core_prueba \
    || { echo "MAL Falló la compilación del Core de prueba"; exit 1; }
gcc -Wall tests/placa_prueba.c utils/src/utils/*.c -Iutils/src -lcommons -lpthread -o tests/placa_prueba \
    || { echo "MAL Falló la compilación de la Placa de prueba"; exit 1; }

limpiar_logs
rm -f core_prueba.log "$LOG_PLACA_PRUEBA"

DATOS="$TMP_DIR/datos"
REPORTES="$TMP_DIR/reportes.txt"
mkdir -p "$DATOS" && head -c 64 /dev/zero > "$DATOS/datos.bin"
ESPERADO_0=$(printf '%02X' $(seq 44 59))
ESPERADO_1=$(printf '%02X' $(seq 88 103))

CONFIG=$(crear_config_planificador "ALGORITMO_PLANIFICACION=FIFO" "PATH_DATOS=$DATOS" \
                                   "PATH_REPORTES=$REPORTES" "RETARDO_LOADER=300")

echo "Levantando módulos..."
levantar storage      ./bin/storage storage.config
levantar .            ./tests/placa_prueba 8081
sleep 1
levantar planificador ./bin/planificador "$CONFIG" job_prueba
sleep 1
levantar .            ./tests/core_prueba 127.0.0.1 8080 servicios
sleep 7

echo ""
echo "El Logger lee la memoria de cada Job:"
verificar "$LOG_PLACA_PRUEBA" "JID: 0 - Lectura en 300 de 16 bytes"
verificar "$LOG_PLACA_PRUEBA" "JID: 1 - Lectura en 600 de 16 bytes"
verificar "$LOG_PLANIF" "## (0) - Lectura - Dirección Física: 300 - Tamaño: 16"
verificar "$LOG_PLANIF" "## (1) - Lectura - Dirección Física: 600 - Tamaño: 16"

echo "Y la escribe en hexadecimal en el archivo de reportes:"
verificar "$REPORTES" "## (0) - $ESPERADO_0"
verificar "$REPORTES" "## (1) - $ESPERADO_1"
verificar_cantidad "$REPORTES" "## (" 2

echo "El reporte no va al log del Planificador:"
verificar_ausente "$LOG_PLANIF" "$ESPERADO_0"

echo "Los dos Jobs terminan normalmente:"
verificar_ausente "$LOG_PLANIF" "ERROR_SERVICIO"
verificar "$LOG_PLANIF" "## (0) finalizó su ejecución con motivo de EXIT"
verificar "$LOG_PLANIF" "## (1) finalizó su ejecución con motivo de EXIT"

echo ""
echo "Archivo de reportes:"
cat "$REPORTES"

resumen
