#!/bin/bash
cd "$(dirname "$0")/.." || exit 1
source tests/lib_pruebas.sh

LOG_CORE="core/core_1.log"
ARCHIVO_REPORTES=$(grep "^PATH_REPORTES=" "$CONFIG_PLANIF_BASE" | cut -d= -f2)

declare -A PERMITIDOS

log_obligatorio() {
    local check=$1 archivo=$2 nombre=$3 regex=$4
    PERMITIDOS[$archivo]+="|($regex)"

    if grep -qE "$regex" "$archivo" 2>/dev/null; then
        echo "  [check $check] $nombre"
    elif [ "$check" -le "$CHECKPOINT" ]; then
        echo "  MAL [check $check] $nombre"
        FALLAS=$((FALLAS + 1))
    else
        echo "  ⏳ [check $check] $nombre (pendiente)"
    fi
}

estadistica() {
    local check=$1 nombre=$2 regex=$3
    if grep -F "finalizó su ejecución con motivo de" "$LOG_PLANIF" 2>/dev/null | grep -qE "$regex"; then
        echo "  [check $check] Estadística: $nombre"
    elif [ "$check" -le "$CHECKPOINT" ]; then
        echo "  MAL [check $check] Estadística: $nombre"
        FALLAS=$((FALLAS + 1))
    else
        echo "  ⏳ [check $check] Estadística: $nombre (pendiente)"
    fi
}

solo_obligatorios() {
    local archivo=$1
    local permitidos="${PERMITIDOS[$archivo]#|}"
    local sobrantes
    sobrantes=$(grep -F "## " "$archivo" 2>/dev/null | grep -vE "$permitidos")
    if [ -z "$sobrantes" ]; then
        echo "  Ningún log con ## fuera de los del enunciado"
    else
        echo "  MAL Logs con ## que no están en el enunciado:"
        echo "$sobrantes" | sed 's/^/       /' | sort -u -t: -k4 | head -10
        FALLAS=$((FALLAS + 1))
    fi
}

compilar_todo
limpiar_logs
rm -f "$ARCHIVO_REPORTES"

echo "Corrida 1: planificación con RR..."
levantar_base "config/planificador.config" "job_padre.txt"
levantar_core 1 "$(crear_config_core 1)"
sleep 4
bajar_modulos

echo "Corrida 2: entrenamiento con memoria, servicios y checkpoints..."
DATOS="$TMP_DIR/datos"
mkdir -p "$DATOS" "$TMP_DIR/volumen"
printf "$(printf '\\x%02x' $(seq 0 127))" > "$DATOS/datos.bin"
printf "ABCDEFGH\n" > "$TMP_DIR/teclado.txt"

CONFIG_PLACA="$TMP_DIR/placa.config"
sed -e 's|^TAM_MEMORIA *=.*|TAM_MEMORIA=256|' \
    -e "s|^PATH_OFFLOAD *=.*|PATH_OFFLOAD=$TMP_DIR/offload.dat|" \
    -e 's|^RETARDO_OFFLOAD *=.*|RETARDO_OFFLOAD=10|' \
    placa/placa.config > "$CONFIG_PLACA"

CONFIG_STORAGE="$TMP_DIR/storage.config"
sed -e "s|^PATH_STORAGE *=.*|PATH_STORAGE=$TMP_DIR/volumen/|" \
    -e 's|^BLOQUES_DIRECTORIO *=.*|BLOQUES_DIRECTORIO=1|' \
    -e 's|^RETARDO_ACCESO_BLOQUE *=.*|RETARDO_ACCESO_BLOQUE=0|' \
    -e 's|^RETARDO_COMMIT *=.*|RETARDO_COMMIT=0|' \
    storage/storage.config > "$CONFIG_STORAGE"

for clave in "TAM_MEMORIA=256" "PATH_OFFLOAD=$TMP_DIR" "BLOQUES_DIRECTORIO=1" "PATH_STORAGE=$TMP_DIR"; do
    if ! grep -qF "$clave" "$CONFIG_PLACA" "$CONFIG_STORAGE"; then
        echo "MAL No se pudo armar la config temporal ($clave): la prueba no es válida"
        exit 1
    fi
done

CONFIG=$(crear_config_planificador "ALGORITMO_PLANIFICACION=FIFO" "PATH_DATOS=$DATOS")

levantar storage ./bin/storage "$CONFIG_STORAGE"
levantar placa   ./bin/placa "$CONFIG_PLACA"
sleep 1
( cd planificador && exec ./bin/planificador "$CONFIG" job_d_entrenamiento.txt ) < "$TMP_DIR/teclado.txt" > /dev/null 2>&1 &
PIDS+=($!)
sleep 1
levantar_core 1 "$(crear_config_core 1)"
esperar_log "$LOG_PLANIF" "ERROR_STORAGE" 60
bajar_modulos

echo "Corrida 3: reinicio del Storage sobre el mismo volumen..."
levantar storage ./bin/storage "$CONFIG_STORAGE"
sleep 2
bajar_modulos

J='\([0-9]+\)'

echo ""
echo "Planificador:"
log_obligatorio 1 "$LOG_PLANIF" "Conexión recibida"        ": ## Módulo: [A-Z]+$"
log_obligatorio 2 "$LOG_PLANIF" "Creación de Job"          ": ## $J Se crea el Job - Estado: NEW$"
log_obligatorio 2 "$LOG_PLANIF" "Syscall recibida"         ": ## $J - Solicitó syscall: [A-Z_]+$"
log_obligatorio 2 "$LOG_PLANIF" "Cambio de Estado"         ": ## $J Pasa del estado (NEW|READY|EXEC|BLOCKED|EXIT) al estado (NEW|READY|EXEC|BLOCKED|EXIT)$"
log_obligatorio 2 "$LOG_PLANIF" "Desalojo por quantum"     ": ## $J - Desalojado por fin de quantum$"
log_obligatorio 2 "$LOG_PLANIF" "Fin de Job"               ": ## $J finalizó su ejecución con motivo de [A-Z_]+\. Estadísticas: .+$"
log_obligatorio 3 "$LOG_PLANIF" "Inicio de Servicio"       ": ## $J inicia [A-Za-z_]+$"
log_obligatorio 3 "$LOG_PLANIF" "Fin de Servicio"          ": ## $J finalizó [A-Za-z_]+ y pasa a READY$"
log_obligatorio 3 "$LOG_PLANIF" "Acceso a memoria"         ": ## $J - (Lectura|Escritura) - Dirección Física: [0-9]+ - Tamaño: [0-9]+$"
log_obligatorio 3 "$LOG_PLANIF" "Deslockeo de páginas"     ": ## $J - Deslockeo de páginas$"
log_obligatorio 3 "$LOG_PLANIF" "Solicitud del Labeler"    ": ## $J - Ingrese [0-9]+ caracteres:$"
log_obligatorio 5 "$LOG_PLANIF" "Estimación HRRN"          ": ## $J - Prioridad HRRN calculada: [0-9.]+ - Estimación próxima ráfaga: [0-9.]+$"
log_obligatorio 3 "$ARCHIVO_REPORTES" "Reporte del Logger (archivo de reportes)" "## $J - .+"
solo_obligatorios "$LOG_PLANIF"

echo "Estadísticas del Fin de Job:"
estadistica 2 "tiempo total de ejecución"         "Tiempo total: [0-9]+ ms"
estadistica 2 "tiempo acumulado en NEW"           "Tiempo en NEW: [0-9]+ ms"
estadistica 2 "tiempo acumulado en READY"         "Tiempo en READY: [0-9]+ ms"
estadistica 2 "cantidad de syscalls"              "Syscalls: [0-9]+"
estadistica 2 "cantidad de page faults"           "Page Faults: [0-9]+"
estadistica 2 "transiciones READY -> EXEC"        "Transiciones READY->EXEC: [0-9]+"
estadistica 3 "tamaño máximo de memoria dinámica" "Memoria máxima: [0-9]+ bytes"

echo "Core:"
log_obligatorio 2 "$LOG_CORE" "Conexión establecida (Planificador)" ": ## Conectado a Planificador exitosamente$"
log_obligatorio 2 "$LOG_CORE" "Conexión establecida (Placa)"        ": ## Conectado a Placa exitosamente$"
log_obligatorio 2 "$LOG_CORE" "Fetch Instrucción"          ": ## JID: [0-9]+ - FETCH - Program Counter: [0-9]+$"
log_obligatorio 2 "$LOG_CORE" "Interrupción Recibida"      ": ## Interrupción recibida$"
log_obligatorio 2 "$LOG_CORE" "Instrucción Ejecutada"      ": ## JID: [0-9]+ - Ejecutando: [A-Z_]+ - .*$"
log_obligatorio 3 "$LOG_CORE" "Page Fault"                 ": ## JID: [0-9]+ - Page Fault - Página: [0-9]+$"
log_obligatorio 3 "$LOG_CORE" "Lectura/Escritura Memoria"  ": ## JID: [0-9]+ - Acción: (Lectura|Escritura) - Dirección Física: [0-9]+ - Tamaño: [0-9]+$"
solo_obligatorios "$LOG_CORE"

echo "Placa:"
log_obligatorio 1 "$LOG_PLACA" "Conexión recibida"         ": ## Módulo: [A-Z]+$"
log_obligatorio 2 "$LOG_PLACA" "Creación de Job"           ": ## JID: [0-9]+ - Job Creado$"
log_obligatorio 2 "$LOG_PLACA" "Obtener instrucción"       ": ## JID: [0-9]+ - Obtener instrucción: [0-9]+ - Instrucción: .+$"
log_obligatorio 3 "$LOG_PLACA" "Asignación / Liberación"   ": ## JID: [0-9]+ - (Asignación|Liberación) - Dirección Lógica: [0-9]+ - Tamaño: [0-9]+$"
log_obligatorio 3 "$LOG_PLACA" "Subida de página a memoria" ": ## JID: [0-9]+ - Subida a Memoria - Página: [0-9]+ - Marco: [0-9]+$"
log_obligatorio 3 "$LOG_PLACA" "Bajada de página al Offload" ": ## JID: [0-9]+ - Bajada al Offload - Página: [0-9]+$"
log_obligatorio 3 "$LOG_PLACA" "Reemplazo de página"       ": ## Reemplazo - Marco: [0-9]+ - JID Víctima: [0-9]+ - Página Víctima: [0-9]+$"
log_obligatorio 3 "$LOG_PLACA" "Lectura/Escritura en espacio de usuario" ": ## JID: [0-9]+ - (Lectura|Escritura) - Dir\. Física: [0-9]+ - Tamaño: [0-9]+$"
solo_obligatorios "$LOG_PLACA"

echo "Storage:"
log_obligatorio 1 "$LOG_STORAGE" "Conexión recibida"       ": ## Módulo: [A-Z]+$"
log_obligatorio 4 "$LOG_STORAGE" "Solicitud recibida"      ": ## Solicitud (Guardar|Cargar|Eliminacion) Checkpoint: .+$"
log_obligatorio 4 "$LOG_STORAGE" "Solicitud completada"    ": ## (Guardado|Carga|Eliminacion) Checkpoint: .+ - Tamaño: [0-9]+ completada$"
log_obligatorio 4 "$LOG_STORAGE" "Errores"                 ": ## ERROR - (Falta de espacio en FAT|Directorio lleno) al intentar guardar: .+$"
log_obligatorio 4 "$LOG_STORAGE" "Acceso a FAT"            ": ## Acceso FAT - Entrada: [0-9]+ - Valor: 0x[0-9A-Fa-f]+$"
log_obligatorio 4 "$LOG_STORAGE" "Acceso a Bloque"         ": ## Acceso Bloque - Checkpoint: .+ - Bloque: [0-9]+$"
log_obligatorio 4 "$LOG_STORAGE" "Journal: asiento iniciado" ": ## Asiento iniciado: [0-9]+$"
log_obligatorio 4 "$LOG_STORAGE" "Journal: modificación"   ": ## Asiento: [0-9]+ - Modificacion: .+$"
log_obligatorio 4 "$LOG_STORAGE" "Journal: nueva marca"    ": ## Nueva marca en asiento: [0-9]+: - (COMMIT|APPLIED)$"
log_obligatorio 4 "$LOG_STORAGE" "Recuperación"            ": ## Recuperación - Asiento: [0-9]+ - (APLICADO|DESCARTADO)$"
solo_obligatorios "$LOG_STORAGE"

echo ""
echo "Cómo terminó el entrenamiento:"
grep -E "finalizó su ejecución" "$LOG_PLANIF" | tail -1 | sed 's/.*: ## /  /'

resumen
