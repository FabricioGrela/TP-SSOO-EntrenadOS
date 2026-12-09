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

CONFIG=$(crear_config_planificador "ALGORITMO_PLANIFICACION=FIFO")

echo "Levantando módulos..."
levantar storage      ./bin/storage storage.config
levantar .            ./tests/placa_prueba 8081
sleep 1
levantar planificador ./bin/planificador "$CONFIG" job_prueba
sleep 1
levantar .            ./tests/core_prueba 127.0.0.1 8080
PID_CORE=$ULTIMO_PID
sleep 0.5

echo "Matando el Core con un Job en ejecución..."
kill -9 "$PID_CORE"
sleep 1

echo ""
echo "El Planificador detecta la desconexión:"
verificar "$LOG_PLANIF" "Core desconectado"

echo "El Job vuelve a READY (con FIFO, solo puede ser por la desconexión):"
verificar "$LOG_PLANIF" "Pasa del estado EXEC al estado READY"
verificar_ausente "$LOG_PLANIF" "Desalojado por fin de quantum"

echo "Antes, se deslockean sus páginas:"
verificar "$LOG_PLACA_PRUEBA" "Páginas deslockeadas"

resumen
