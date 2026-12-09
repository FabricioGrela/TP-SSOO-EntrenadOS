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

ENTRADA="$TMP_DIR/teclado.txt"
printf "HOLAMUND\nCHAUCHAU\n" > "$ENTRADA"

CONFIG=$(crear_config_planificador "ALGORITMO_PLANIFICACION=FIFO")

echo "Levantando módulos..."
levantar storage ./bin/storage storage.config
levantar .       ./tests/placa_prueba 8081
sleep 1
( cd planificador && exec ./bin/planificador "$CONFIG" job_prueba ) < "$ENTRADA" > /dev/null 2>&1 &
PIDS+=($!)
sleep 1
levantar .       ./tests/core_prueba 127.0.0.1 8080 labeler
sleep 6

echo ""
echo "El Labeler pide los caracteres:"
verificar "$LOG_PLANIF" "## (0) - Ingrese 8 caracteres:"
verificar "$LOG_PLANIF" "## (1) - Ingrese 8 caracteres:"

echo "El primer LABEL recibe la primera línea, repartida en sus dos tramos:"
verificar "$LOG_PLACA_PRUEBA" "JID: 0 - Escritura en 700 de 4 bytes: 484f4c41"
verificar "$LOG_PLACA_PRUEBA" "JID: 0 - Escritura en 800 de 4 bytes: 4d554e44"

echo "El segundo LABEL recibe la segunda línea, sin el salto de línea:"
verificar "$LOG_PLACA_PRUEBA" "JID: 1 - Escritura en 900 de 4 bytes: 43484155"
verificar "$LOG_PLACA_PRUEBA" "JID: 1 - Escritura en 1000 de 4 bytes: 43484155"

echo "Los dos Jobs pasan por el Labeler y terminan normalmente:"
verificar "$LOG_PLANIF" "## (0) inicia Labeler"
verificar "$LOG_PLANIF" "## (0) finalizó Labeler y pasa a READY"
verificar "$LOG_PLANIF" "## (1) finalizó Labeler y pasa a READY"
verificar_ausente "$LOG_PLANIF" "ERROR_SERVICIO"
verificar "$LOG_PLANIF" "## (0) finalizó su ejecución con motivo de EXIT"
verificar "$LOG_PLANIF" "## (1) finalizó su ejecución con motivo de EXIT"

resumen
