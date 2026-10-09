#!/bin/bash
cd "$(dirname "$0")/.." || exit 1
# Prueba C1: dos Cores ejecutando tres Jobs al mismo tiempo. Con más Jobs que Cores,
# los Jobs migran de un Core al otro, y el contexto tiene que viajar igual.
source tests/lib_pruebas.sh

compilar_todo
limpiar_logs

echo "Levantando módulos..."
levantar_base "config/planificador.config" "job_tres_padre.txt"
levantar_core 1 "$(crear_config_core 1)"
levantar_core 2 "$(crear_config_core 2)"
sleep 4

# Los dos logs de Core juntos, para contar instrucciones aunque un Job haya migrado
cat core/core_1.log core/core_2.log > "$TMP_DIR/cores.log" 2>/dev/null

echo ""
echo "Dos Cores conectados y ejecutando:"
verificar_cantidad "$LOG_PLANIF" "## Módulo: CORE" 2
verificar "core/core_1.log" "Ejecutando"
verificar "core/core_2.log" "Ejecutando"

echo "Dos Jobs en EXEC al mismo tiempo:"
verificar_orden "$LOG_PLANIF" "## (1) Pasa del estado READY al estado EXEC" "## (0) Pasa del estado EXEC al estado"

echo "Hubo migración: al menos un Job ejecutó en los dos Cores:"
JIDS_CORE_1=$(grep -o 'JID: [0-9]* - FETCH' core/core_1.log | cut -d' ' -f2 | sort -u)
JIDS_CORE_2=$(grep -o 'JID: [0-9]* - FETCH' core/core_2.log | cut -d' ' -f2 | sort -u)
MIGRARON=$(comm -12 <(echo "$JIDS_CORE_1") <(echo "$JIDS_CORE_2") | tr '\n' ' ')
if [ -n "$MIGRARON" ]; then
    echo "  ✅ JIDs que ejecutaron en los dos Cores: $MIGRARON"
else
    echo "  ❌ Ningún Job migró: la verificación del contexto no prueba nada"
    FALLAS=$((FALLAS + 1))
fi

echo "El contexto sobrevive a la migración entre Cores:"
verificar_cantidad "$TMP_DIR/cores.log" "## JID: 0 - Ejecutando: SUB - AX 1" 40
verificar_cantidad "$TMP_DIR/cores.log" "## JID: 1 - Ejecutando: SUB - BX 1" 40
verificar_cantidad "$TMP_DIR/cores.log" "## JID: 2 - Ejecutando: SUB - BX 1" 40

echo "Los tres Jobs terminan:"
verificar "$LOG_PLANIF" "## (0) finalizó su ejecución con motivo de EXIT"
verificar "$LOG_PLANIF" "## (1) finalizó su ejecución con motivo de EXIT"
verificar "$LOG_PLANIF" "## (2) finalizó su ejecución con motivo de EXIT"

echo ""
echo "Qué Jobs ejecutó cada Core:"
echo "  Core 1: JIDs $(echo $JIDS_CORE_1)"
echo "  Core 2: JIDs $(echo $JIDS_CORE_2)"

resumen