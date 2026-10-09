#!/bin/bash
cd "$(dirname "$0")/.." || exit 1
# Prueba A: instrucciones del Core (SET, SUM, SUB, JNZ, NOOP), con números y con registros.
source tests/lib_pruebas.sh

LOG_CORE="core/core_1.log"

compilar_todo
limpiar_logs

echo "Levantando módulos..."
levantar_base "config/planificador.config" "prueba_instrucciones.txt"
levantar_core 1 "$(crear_config_core 1)"
sleep 3

echo ""
echo "Llegó al final por el camino bueno:"
verificar "$LOG_CORE" "## JID: 0 - Ejecutando: SET - DX 777"
verificar "$LOG_CORE" "## JID: 0 - Ejecutando: NOOP"
verificar "$LOG_PLANIF" "## (0) finalizó su ejecución con motivo de EXIT"

echo "Ningún testigo de error se ejecutó:"
verificar_ausente "$LOG_CORE" "Ejecutando: SET - DX 901"   # SET con número
verificar_ausente "$LOG_CORE" "Ejecutando: SET - DX 902"   # SET con registro
verificar_ausente "$LOG_CORE" "Ejecutando: SET - DX 903"   # SUM con número
verificar_ausente "$LOG_CORE" "Ejecutando: SET - DX 904"   # SUM con registro
verificar_ausente "$LOG_CORE" "Ejecutando: SET - DX 905"   # SUB con registro
verificar_ausente "$LOG_CORE" "Ejecutando: SET - DX 906"   # cadena de registros
verificar_ausente "$LOG_CORE" "Ejecutando: SET - DX 908"   # JNZ que tiene que saltar

if [ "$FALLAS" -gt 0 ]; then
    echo ""
    echo "Traza del Core, para ver dónde se desvió:"
    grep "Ejecutando" "$LOG_CORE"
fi

resumen