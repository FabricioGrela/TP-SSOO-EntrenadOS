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
mkdir -p "$DATOS" && head -c 64 /dev/zero > "$DATOS/datos.bin"
CONFIG=$(crear_config_planificador "ALGORITMO_PLANIFICACION=FIFO" "PATH_DATOS=$DATOS" "PATH_REPORTES=$TMP_DIR/reportes.txt")
echo "Levantando módulos..."
levantar storage      ./bin/storage storage.config
levantar .            ./tests/placa_prueba 8081
sleep 1
levantar planificador ./bin/planificador "$CONFIG" job_prueba
sleep 1
levantar .            ./tests/core_prueba 127.0.0.1 8080 servicios
sleep 8

FIN_JOB_0=$(grep -F "## (0) finalizó su ejecución" "$LOG_PLANIF")
FIN_JOB_1=$(grep -F "## (1) finalizó su ejecución" "$LOG_PLANIF")

echo ""
echo "Cada Job pasa por los dos servicios:"
for jid in 0 1; do
    verificar "$LOG_PLANIF" "## ($jid) - Solicitó syscall: LOAD_BATCH"
    verificar "$LOG_PLANIF" "## ($jid) inicia Loader"
    verificar "$LOG_PLANIF" "## ($jid) finalizó Loader y pasa a READY"
    verificar "$LOG_PLANIF" "## ($jid) - Solicitó syscall: REPORT"
    verificar "$LOG_PLANIF" "## ($jid) inicia Logger"
    verificar "$LOG_PLANIF" "## ($jid) finalizó Logger y pasa a READY"
done

echo "Pasa por BLOCKED tres veces: un Page Fault y dos servicios:"
verificar_cantidad "$LOG_PLANIF" "## (0) Pasa del estado EXEC al estado BLOCKED" 3
verificar_cantidad "$LOG_PLANIF" "## (1) Pasa del estado EXEC al estado BLOCKED" 3

echo "Al terminar cada servicio, se deslockean las páginas:"
verificar_cantidad "$LOG_PLACA_PRUEBA" "JID: 0 - Páginas deslockeadas" 2
verificar_cantidad "$LOG_PLACA_PRUEBA" "JID: 1 - Páginas deslockeadas" 2

echo "FIFO dentro de un servicio: el Job 1 espera a que el Loader termine con el 0:"
verificar_orden "$LOG_PLANIF" "## (0) finalizó Loader y pasa a READY" "## (1) inicia Loader"

echo "Paralelismo entre servicios: el Logger atiende al 0 mientras el Loader atiende al 1:"
verificar_orden "$LOG_PLANIF" "## (1) inicia Loader" "## (0) inicia Logger"
verificar_orden "$LOG_PLANIF" "## (0) inicia Logger" "## (1) finalizó Loader y pasa a READY"

echo "Los dos terminan, con las syscalls bien contadas:"
verificar "$LOG_PLANIF" "## (0) finalizó su ejecución con motivo de EXIT"
verificar "$LOG_PLANIF" "## (1) finalizó su ejecución con motivo de EXIT"
if echo "$FIN_JOB_0" | grep -qF "Syscalls: 5"; then
    echo "  Job 0: Syscalls: 5 (2 INIT_JOB, LOAD_BATCH, REPORT, EXIT)"
else
    echo "  MAL Job 0: Syscalls: 5 (2 INIT_JOB, LOAD_BATCH, REPORT, EXIT)"
    FALLAS=$((FALLAS + 1))
fi
if echo "$FIN_JOB_1" | grep -qF "Syscalls: 3"; then
    echo "  Job 1: Syscalls: 3 (LOAD_BATCH, REPORT, EXIT)"
else
    echo "  MAL Job 1: Syscalls: 3 (LOAD_BATCH, REPORT, EXIT)"
    FALLAS=$((FALLAS + 1))
fi

echo ""
echo "Servicios y estados:"
grep -E "inicia|finalizó [A-Z][a-z]+ y pasa|Pasa del estado EXEC al estado BLOCKED" "$LOG_PLANIF"

resumen
