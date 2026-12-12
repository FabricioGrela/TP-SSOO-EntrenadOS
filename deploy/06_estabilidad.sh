#!/bin/bash
# Prueba 06 - Estabilidad General. Ver README.md.
# Actividades del PDF: iniciar Storage, Placa, Planificador (ESTABILIDAD.asm) y Cores 1 y 2, distribuidos en al menos
# 3 maquinas; durante la ejecucion conectar un Core con Jobs en READY, finalizar un Core mientras ejecuta FORWARD o
# BACKWARD y volver a conectarlo; esperar el fin y ejecutar INFO en la Placa y LS en el Storage.
# En una sola maquina sirve para ensayar; en la entrega se reparte con --solo e IP_* (ver README.md).
. "$(dirname "$0")/lib.sh"

uso() {
    echo "uso: ./entrega/06_estabilidad.sh [opciones]"
    echo "  VALGRIND=1 ./entrega/06_estabilidad.sh   corre los modulos con valgrind y al final informa los memory leaks"
    uso_comun
}
ent_args "$@"
[ -n "$USO_AYUDA" ] && { uso; exit 0; }
[ ${#ARGS[@]} -eq 0 ] || { uso >&2; exit 1; }
caso_init 06_estabilidad "" 06_estabilidad ESTABILIDAD.asm 4
PL=$DIR/planificador.out
C1=$DIR/core1.out
RE_FB="Ejecutando: (FORWARD|BACKWARD)"

contar_jobs() { # Jobs que crea un script, contando sus INIT_JOB (recursivo)
    local n=1 s
    while read -r s; do n=$((n + $(contar_jobs "$s"))); done < <(awk '/^INIT_JOB/ { print $2 }' "$PRUEBAS/scripts/$1")
    echo "$n"
}
NJOBS=$(contar_jobs ESTABILIDAD.asm)

AWK_READY='/ Pasa del estado / { match($0, /## \([0-9]+\)/); st[substr($0, RSTART + 4, RLENGTH - 5)] = $NF }
END { for (j in st) if (st[j] == "READY") { n++; l = l " " j }; print n + 0, l }'
en_ready() { limpio "$PL" | head -n "$1" | awk "$AWK_READY"; } # hasta la linea N: "cantidad jids"

ultima_ejec() { log_arranque core1 "$1" | limpio | grep -aE "Ejecutando:|FETCH" | tail -n 1 | sed 's/.*## //'; }

cpu_ticks() { awk '{ print $14 + $15 }' "/proc/$1/stat" 2> /dev/null; }

acciones() {
    local d n i k p lin
    # a) conectar un Core con Jobs en READY
    if es_local planificador; then
        echo "  esperando que haya Jobs en READY para conectar el Core 3..."
        for i in $(seq 1 600); do
            read -r n _ < <(en_ready "$(lineas "$PL")")
            [ "$n" -gt 0 ] && break
            sleep 0.1
        done
    else
        sleep 8
    fi
    if es_local core3; then
        d=$(lineas "$PL")
        echo "CORE3_DESDE=$d" >> "$DIR/acciones.txt"
        levantar core3
    else
        paso "conectar un Core NUEVO (Core 3) en la maquina de los Cores, ahora que hay Jobs en READY"
    fi
    # b) finalizar el Core 1 mientras ejecuta FORWARD o BACKWARD; c) volver a conectarlo
    es_local core1 || { paso "en la maquina del Core 1: finalizarlo mientras ejecuta FORWARD o BACKWARD y volver a conectarlo"; return; }
    for i in 1 2 3; do
        n=$(($(contar_log "$C1" "$RE_FB") + 1))
        [ "$MODO" = manual ] && echo "  (cada FORWARD/BACKWARD dura ~60 ms y ocupan ~la mitad del tiempo del Core: a mano es suerte. Hacé el kill -9 cuando te avise; despues el script mira el log y, si murio en otra instruccion, lo reconectás y se repite, hasta 3 veces)"
        if [ "$MODO" = manual ]; then
            esperar_log "$C1" "$RE_FB" "$n" "$T_MANUAL" || break
            echo "  >>> AHORA: kill -9 $(pid_de core1)   (el Core 1 esta en: $(limpio "$C1" | grep -aE "$RE_FB" | tail -n 1 | sed 's/.*## //'))"
        fi
        matar_en core1 "$C1" "$RE_FB" "$n" || break
        k=$(contar_log "$DIR/core1.starts" .)
        lin=$(ultima_ejec "$k")
        echo "  el Core 1 murio con esta ultima linea de ejecucion en su log: $lin"
        sleep 2
        levantar core1
        [[ $lin =~ Ejecutando:\ (FORWARD|BACKWARD) ]] && break
        echo "  ya habia pasado a otra instruccion: se repite (intento $((i + 1)) de 3)"
        sleep 2
    done
}

info_ls() {
    if es_local placa; then
        escribir placa INFO "Jobs actuales"
    fi
    if es_local storage; then
        escribir storage LS "Idx +Estado"
    fi
    sleep 1
}

chequear() {
    local r f j n l k lin ok d m x bad i
    titulo "Resultado de la prueba 06"
    if [ ! -s "$PL" ]; then
        mal "no hay log del Planificador en esta maquina ($PL): los chequeos se hacen en la maquina del Planificador"
        return
    fi
    echo
    echo "Actividad 2a: \"conectar un Core con Jobs en READY\""
    d=$(grep '^CORE3_DESDE=' "$DIR/acciones.txt" 2> /dev/null | cut -d= -f2)
    l=""
    [ -n "$d" ] && l=$(limpio "$PL" | tail -n +$((d + 1)) | grep -an "## Módulo: CORE" | head -n 1 | cut -d: -f1)
    if [ -n "$l" ]; then
        l=$((d + l))
        linea "$PL" "$l"
        read -r n j < <(en_ready "$l")
        if [ "$n" -gt 0 ]; then bien "cuando se conecto el Core 3 (linea $l de planificador.out) habia $n Jobs en READY (Jobs:$j)"
        else mal "cuando se conecto el Core 3 no habia Jobs en READY"; fi
    else
        mirar "no veo en este log la conexion del Core 3 (si se conecto desde otra maquina, buscar '## Módulo: CORE' en planificador.out y ver que haya Jobs en READY en ese momento)"
    fi

    echo
    echo "Actividad 2b: \"finalizar un Core mientras ejecuta FORWARD o BACKWARD de un Job (se ve en su log)\""
    k=$(contar_log "$DIR/core1.starts" .)
    ok=0
    for ((i = 1; i < k; i++)); do
        lin=$(ultima_ejec "$i")
        dato "Core 1, arranque $i: ultima linea de ejecucion antes de morir -> $lin"
        [[ $lin =~ Ejecutando:\ (FORWARD|BACKWARD) ]] && ok=1
    done
    ev "$PL" "Core desconectado" 3
    if [ "$k" -lt 2 ]; then mirar "en esta maquina no se finalizo el Core 1 (si corre en otra, mirar su log)"
    elif [ "$ok" -eq 1 ]; then bien "el Core 1 se finalizo mientras ejecutaba FORWARD/BACKWARD (es la ultima instruccion de su log antes de morir) y el Planificador lo detecto"
    else mal "en ningun intento el Core 1 murio durante un FORWARD/BACKWARD: la Actividad 2b no se cumplio, hay que repetir la prueba"; fi

    echo
    echo "Actividad 2c: \"volver a conectar un Core finalizado\""
    if [ "$k" -ge 2 ]; then
        n=$(log_arranque core1 "$k" | limpio | grep -ac "Ejecutando:")
        log_arranque core1 "$k" | limpio | grep -a "Conectado a Planificador" | head -n 1 | sed 's/^/        core1.out (ultimo arranque): /'
        if log_arranque core1 "$k" | limpio | grep -aq "Conectado a Planificador"; then bien "el Core 1 se volvio a conectar y despues ejecuto $n instrucciones"
        else mal "el Core 1 no se volvio a conectar"; fi
    fi

    echo
    echo "Actividad 3: \"Esperar la finalización de los Jobs y ejecutar INFO en la Placa y LS en el Storage.\""
    r=$(motivos)
    f=""
    for ((j = 0; j < NJOBS; j++)); do f="$f $j:EXIT"; done
    if [ "$r" = "${f# }" ]; then bien "terminaron los $NJOBS Jobs, todos con motivo EXIT"
    else mal "motivos de fin: [${r:-ninguno}], se esperaban los $NJOBS con EXIT"; fi
    if [ -s "$DIR/placa.out" ]; then
        x=$(limpio "$DIR/placa.out" | grep -aE "^(Memoria ocupada|Offload ocupado|Marcos - |Jobs actuales)" | tail -n 4)
        printf '%s\n' "$x" | sed 's/^/        INFO de la Placa: /'
        if grep -q "Memoria ocupada: 0.00%" <<< "$x" && grep -q "Jobs actuales: 0" <<< "$x"; then bien "al final la Placa no tiene Jobs ni marcos ocupados (no quedo memoria sin liberar)"
        else mal "despues de terminar todos los Jobs la Placa todavia tiene memoria ocupada o Jobs"; fi
    else
        mirar "la Placa corre en otra maquina: escribir INFO en su consola; tiene que decir 'Memoria ocupada: 0.00%' y 'Jobs actuales: 0'"
    fi
    if [ -s "$DIR/storage.out" ]; then
        ls_arranque 1 | sed 's/^/        LS del Storage: /'
    else
        mirar "el Storage corre en otra maquina: escribir LS en su consola"
    fi

    esperado "No se observan esperas activas ni memory leaks y el sistema no finaliza de manera abrupta."
    # sin final abrupto
    bad=""
    for m in storage placa planificador core1 core2 core3; do
        es_local "$m" || continue
        [ -f "$DIR/$m.pid" ] || continue
        pid_de "$m" > /dev/null || bad="$bad $m"
    done
    x=$(grep -lE "Segmentation fault|Aborted|core dumped|double free|stack smashing" "$DIR"/*.out 2> /dev/null | xargs -r -n1 basename | tr '\n' ' ')
    if [ "$MODO" = chequear ]; then
        [ -z "$x" ] && dato "ningun log tiene Segmentation fault/Aborted" || mal "hay errores fatales en: $x"
    elif [ -z "$bad" ] && [ -z "$x" ]; then
        bien "todos los modulos de esta maquina siguen vivos al terminar ($(echo "$LOCALES" | tr ',' ' ' | sed 's/core4//')) y ningun log tiene Segmentation fault/Aborted"
    else
        mal "modulos que terminaron solos:${bad:- ninguno}; logs con errores fatales: ${x:-ninguno}"
    fi
    # esperas activas: CPU en reposo
    if [ -s "$DIR/cpu.txt" ]; then
        sed 's/^/        /' "$DIR/cpu.txt"
        if grep -q "ALTO" "$DIR/cpu.txt"; then mal "algun modulo consume CPU estando en reposo (posible espera activa)"
        else bien "con todos los Jobs terminados, ningun modulo usa CPU (medido 5 s en /proc): no hay esperas activas"; fi
    else
        mirar "abrir htop y ver que los modulos quedan en 0% de CPU sin Jobs"
    fi
}

chequear_leaks() {
    local p m d t res bad pl pn pt er errs=0
    esperado "No se observan esperas activas ni memory leaks y el sistema no finaliza de manera abrupta. (memory leaks)"
    if ls "$DIR"/valgrind_*.txt > /dev/null 2>&1; then
        res=""
        bad=0
        for p in "$DIR"/valgrind_*.txt; do
            grep -q "ERROR SUMMARY" "$p" || continue
            m=$(basename "$p" .txt)
            d=$(grep -oE "definitely lost: [0-9,]+ bytes" "$p" | grep -oE "[0-9,]+" | tr -d ,)
            t=$(grep -oE "indirectly lost: [0-9,]+ bytes" "$p" | grep -oE "[0-9,]+" | tr -d ,)
            grep -q "All heap blocks were freed" "$p" && d=0 && t=0
            pl=$(grep -oE "possibly lost: [0-9,]+ bytes" "$p" | grep -oE "[0-9,]+" | tr -d ,)
            # possibly lost de pthread_create = pila/TLS de hilos que seguian vivos al cortar el modulo
            pn=$(awk '/are possibly lost in loss record/ { n++; p = 1; next } p && /pthread_create/ { t++; p = 0 } /^==[0-9]+== $/ { p = 0 } END { print n + 0, t + 0 }' "$p")
            read -r pn pt <<< "$pn"
            er=$(grep -cE "== (Invalid (read|write|free)|Conditional jump|Use of uninitialised|Mismatched free|Syscall param|Source and destination overlap)" "$p")
            errs=$((errs + er))
            dato "$m: definitely lost ${d:-?} bytes, indirectly lost ${t:-?} bytes, possibly lost ${pl:-0} bytes ($pt de $pn registros de valgrind vienen de pthread_create), errores de memoria (Invalid read/write, uninitialised...): $er"
            [ "${d:-1}" -eq 0 ] && [ "${t:-1}" -eq 0 ] || bad=$((bad + 1))
            res=1
        done
        if [ -z "$res" ]; then mirar "hay salidas de valgrind pero ninguna completa (los modulos se cortaron antes de que valgrind informe)"
        elif [ "$bad" -eq 0 ]; then bien "valgrind no encontro memory leaks (definitely/indirectly lost en 0) en los modulos que terminaron normalmente (los Cores matados con kill -9 no informan)"
        else mal "valgrind encontro memory leaks en $bad modulos (ver arriba)"; fi
        [ -n "$res" ] && dato "el 'possibly lost' de pthread_create es la memoria de los hilos que seguian corriendo cuando se corto el modulo con SIGTERM; valgrind lo cuenta en ERROR SUMMARY pero no es un leak del TP"
        if [ -n "$res" ] && [ "$errs" -gt 0 ]; then mal "valgrind encontro $errs errores de acceso a memoria (Invalid read/write, valores sin inicializar...): ver los valgrind_*.txt"
        elif [ -n "$res" ]; then bien "valgrind no encontro accesos invalidos a memoria en ningun modulo"; fi
    else
        mirar "memory leaks: correr VALGRIND=1 ./entrega/06_estabilidad.sh (con --manual o --dejar, cortar los modulos y despues: ./entrega/06_estabilidad.sh --chequear $DIR)"
    fi
}

medir_cpu() { # 5 s de CPU de cada modulo local, ya sin Jobs
    local m p a b
    : > "$DIR/cpu.txt"
    declare -A A
    for m in storage placa planificador core1 core2 core3; do p=$(pid_de "$m") && A[$m]=$(cpu_ticks "$p"); done
    sleep 5
    for m in "${!A[@]}"; do
        p=$(pid_de "$m") || continue
        b=$(cpu_ticks "$p")
        a=$((b - A[$m]))
        printf '%-13s %3d ticks de CPU en 5 s (%s)\n' "$m" "$a" "$([ "$a" -le 5 ] && echo "en reposo" || echo "ALTO")" >> "$DIR/cpu.txt"
    done
    sort -o "$DIR/cpu.txt" "$DIR/cpu.txt"
}

titulo "Prueba 06 - Estabilidad General ($NJOBS Jobs)"
if [ "$MODO" != chequear ]; then
    preparar_corrida
    levantar storage
    levantar placa
    levantar planificador ESTABILIDAD.asm
    levantar core1
    levantar core2
    if es_local planificador || es_local core1; then acciones; fi
    if es_local planificador; then
        if esperar_jobs "$NJOBS"; then touch "$DIR/completa"; fi
        sleep 1
        info_ls
        echo "  midiendo el uso de CPU de los modulos en reposo (5 s)..."
        medir_cpu
    else
        mantener
    fi
fi
chequear
if [ "$MODO" = manual ]; then
    echo "  los modulos siguen levantados en sus terminales: Ctrl+C en cada una, o ./entrega/parar.sh"
elif [ "$MODO" = auto ]; then
    if [ -z "$DEJAR" ]; then
        echo "  cortando los modulos${VALGRIND:+ (con valgrind puede tardar)}..."
        parar_todo
    else
        echo "  los modulos siguen levantados (--dejar); para cortarlos: ./entrega/parar.sh"
    fi
fi
chequear_leaks
resumen
exit $?
