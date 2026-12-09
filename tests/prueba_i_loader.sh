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

DATOS="$TMP_DIR/datos"
mkdir -p "$DATOS"
printf "$(printf '\\x%02x' $(seq 0 63))" > "$DATOS/datos.bin"
PRIMERA_MITAD=$(printf '%02x' $(seq 0 31))
SEGUNDA_MITAD=$(printf '%02x' $(seq 32 63))

CONFIG=$(crear_config_planificador "ALGORITMO_PLANIFICACION=FIFO" "PATH_DATOS=$DATOS" "RETARDO_LOADER=300")

echo "Levantando módulos..."
levantar storage      ./bin/storage storage.config
levantar .            ./tests/placa_prueba 8081
sleep 1
levantar planificador ./bin/planificador "$CONFIG" job_prueba
sleep 1
levantar .            ./tests/core_prueba 127.0.0.1 8080 servicios
sleep 7

echo ""
echo "El archivo de prueba tiene 64 bytes:"
if [ "$(stat -c %s "$DATOS/datos.bin")" -eq 64 ]; then
    echo "  datos.bin: 64 bytes"
else
    echo "  MAL datos.bin no tiene 64 bytes: la prueba no es válida"
    FALLAS=$((FALLAS + 1))
fi

echo "Cada tramo recibe su porción del archivo, en su dirección:"
verificar "$LOG_PLACA_PRUEBA" "JID: 0 - Escritura en 100 de 32 bytes: $PRIMERA_MITAD"
verificar "$LOG_PLACA_PRUEBA" "JID: 0 - Escritura en 200 de 32 bytes: $SEGUNDA_MITAD"
verificar "$LOG_PLACA_PRUEBA" "JID: 1 - Escritura en 400 de 32 bytes: $PRIMERA_MITAD"
verificar "$LOG_PLACA_PRUEBA" "JID: 1 - Escritura en 500 de 32 bytes: $SEGUNDA_MITAD"

echo "El Planificador loguea cada acceso a memoria:"
verificar "$LOG_PLANIF" "## (0) - Escritura - Dirección Física: 100 - Tamaño: 32"
verificar "$LOG_PLANIF" "## (0) - Escritura - Dirección Física: 200 - Tamaño: 32"
verificar "$LOG_PLANIF" "## (1) - Escritura - Dirección Física: 400 - Tamaño: 32"
verificar "$LOG_PLANIF" "## (1) - Escritura - Dirección Física: 500 - Tamaño: 32"

echo "Los dos Jobs terminan normalmente:"
verificar_ausente "$LOG_PLANIF" "ERROR_SERVICIO"
verificar "$LOG_PLANIF" "## (0) finalizó su ejecución con motivo de EXIT"
verificar "$LOG_PLANIF" "## (1) finalizó su ejecución con motivo de EXIT"

resumen
