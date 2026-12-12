#!/bin/bash
cd "$(dirname "$0")/.." || exit 1
TP=$(pwd)
PRUEBAS=${PRUEBAS:-~/entrenados-pruebas/entregas_finales}

if [ $# -ne 1 ]; then
    echo "uso: ./deploy/automatico.sh <prueba>"
    echo "lo llama solo ./deploy/prueba.sh <prueba> cuando se levanta todo en una maquina"
    exit 1
fi

P=$1
RUN=$(./deploy/correr.sh $P run) || { echo "$RUN"; exit 1; }
DIR=$PRUEBAS/runtime/$RUN
PLANI=$DIR/planificador.out
BIEN=0
MAL=0

limpio() {
    sed -e 's/\x1b\[[0-9;]*m//g' -e 's/^storage> //' "$@"
}

contar() {
    local n
    n=$(limpio $1 2> /dev/null | grep -acE -- "$2")
    echo ${n:-0}
}

titulo() {
    echo
    echo "===== $1"
}

chequear() {
    if [ "$2" = "$3" ]; then
        echo "  BIEN  $1: $2"
        BIEN=$((BIEN + 1))
    else
        echo "  MAL   $1: dio [$2], se esperaba [$3]"
        MAL=$((MAL + 1))
    fi
}

esperar_jobs() {
    local total=$1 base=$2 vistos=$2 n fin=$((SECONDS + 900))
    while [ $vistos -lt $((base + total)) ]; do
        n=$(contar $PLANI "finalizó su ejecución")
        if [ $n -gt $vistos ]; then
            limpio $PLANI | grep -a "finalizó su ejecución" | sed -n "$((vistos + 1)),${n}p" \
                | sed -E 's/.*## \(([0-9]+)\) finalizó su ejecución con motivo de ([A-Z_]+).*/  terminó el Job \1 (\2)/'
            vistos=$n
        fi
        [ $SECONDS -ge $fin ] && { echo "  pasaron 15 minutos y no terminaron todos los Jobs"; return 1; }
        sleep 0.5
    done
}

motivos() {
    limpio $PLANI | grep -ao "## ([0-9]*) finalizó su ejecución con motivo de [A-Z_]*" \
        | sed -E 's/## \(([0-9]+)\) .* de ([A-Z_]+)/\1:\2/' | sort -n | tr '\n' ' ' | sed 's/ $//'
}

reportes() {
    grep -a "^## (" $DIR/reportes.log 2> /dev/null
}

ultimas_dos_ls() {
    limpio $DIR/storage.out | grep -aE "^Idx|^[0-9]+ +[01] " \
        | awk '/^Idx/{n++} {print n"|"$0}' > /tmp/ls_$$
    local ult=$(tail -n 1 /tmp/ls_$$ | cut -d'|' -f1)
    ANTES=$(grep "^$((ult - 1))|" /tmp/ls_$$ | cut -d'|' -f2- | grep -v "^Idx" | awk '$2==1{print $3"("$4")"}' | tr '\n' ' ' | sed 's/ $//')
    DESPUES=$(grep "^$ult|" /tmp/ls_$$ | cut -d'|' -f2- | grep -v "^Idx" | awk '$2==1{print $3"("$4")"}' | tr '\n' ' ' | sed 's/ $//')
    rm -f /tmp/ls_$$
}

jobs_reportes() {
    reportes | sed -E 's/^## \(([0-9]+)\).*/\1/' | tr '\n' ' ' | sed 's/ $//'
}

ultimo_en_terminar() {
    limpio $PLANI | grep -ao "## ([0-9]*) finalizó su ejecución" | sed -E 's/## \(([0-9]+)\).*/\1/' | tail -n 1
}

si_no() {
    "$@" && echo si || echo no
}

hex_de() {
    od -An -tx1 -v "$@" | tr -d ' \n' | tr a-f A-F
}

# Est(n+1) = ALFA * rafaga real(n) + (1 - ALFA) * Est(n), con las rafagas medidas en el log (READY->EXEC hasta EXEC->BLOCKED)
estimaciones_mal() {
    limpio $PLANI | awk -v ALFA=$1 -v E0=$2 -v TOL=20 '
        function ms(   t, a) { t = $0; sub(/^[^0-9]*/, "", t); split(substr(t, 1, 12), a, ":"); return ((a[1] * 60 + a[2]) * 60 + a[3]) * 1000 + a[4] }
        function jid(   s) { match($0, /## \([0-9]+\)/); s = substr($0, RSTART + 4, RLENGTH - 5); return s }
        /Pasa del estado READY al estado EXEC/ { ini[jid()] = ms() }
        /Pasa del estado EXEC al estado BLOCKED/ { j = jid(); if (j in ini) { real[j] = ms() - ini[j]; delete ini[j]; nueva[j] = 1 } }
        /Estimación próxima ráfaga: / { j = jid(); e = $NF + 0
            if (!(j in est)) { if (e != E0) bad++ }
            else if (nueva[j]) { d = e - (ALFA * real[j] + (1 - ALFA) * est[j]); if (d < 0) d = -d; if (d > TOL) bad++ }
            else if (e != est[j]) bad++
            est[j] = e; nueva[j] = 0 }
        END { print bad + 0 }'
}

reinicio_ok() {
    local srv idx
    srv=$(limpio $DIR/storage.out | grep -an "Servidor levantado" | sed -n 2p | cut -d: -f1)
    idx=$(limpio $DIR/storage.out | grep -an "^Idx" | tail -n 1 | cut -d: -f1)
    [ -n "$srv" ] && [ -n "$idx" ] && [ $idx -gt $srv ]
}

texto_hex() {
    printf "%b" "$(echo $1 | sed 's/../\\x&/g')"
}

echo
echo "prueba automatica $P: se corre sola y al final muestra el resultado"
echo "mientras tanto, en otra consola se puede mirar: ./deploy/logs.sh <modulo>"

case $P in
    01_*)
        titulo "esperando que terminen los 4 Jobs"
        esperar_jobs 4 0
        titulo "resultado"
        echo "        orden de los reportes (Job:valor): $(reportes | sed -E 's/^## \(([0-9]+)\) - (..).*/\1:\2/' | tr '\n' ' ')"
        chequear "reportes de cada Job (iguales con los tres algoritmos)" "$(reportes | sed -E 's/^## \(([0-9]+)\) - /\1:/' | sort -s -t: -k1,1n | tr '\n' ' ' | sed 's/ $//')" "1:78000000 1:F0000000 2:02000000 2:04000000 3:06000000 3:0C000000"
        chequear "motivos de fin" "$(motivos)" "0:EXIT 1:EXIT 2:EXIT 3:EXIT"
        case $P in
            01_fifo)
                chequear "PLANI_LARGO (Job 1) hace su 2da rafaga antes que los cortos: Job del 4to reporte" "Job $(jobs_reportes | cut -d' ' -f4)" "Job 1"
                ;;
            01_rr)
                echo "        desalojos por fin de quantum: $(limpio $PLANI | grep -a "fin de quantum" | sed -E 's/.*## \(([0-9]+)\).*/\1/' | sort -n | uniq -c | awk '{printf "Job %s: %s  ", $2, $1}')"
                chequear "PLANI_LARGO (Job 1) desalojado por fin de quantum" "$(si_no [ $(contar $PLANI "## \(1\) - Desalojado por fin de quantum") -gt 0 ])" "si"
                chequear "los Jobs cortos terminan antes que PLANI_LARGO: ultimo en terminar" "Job $(ultimo_en_terminar)" "Job 1"
                ;;
            01_hrrn)
                chequear "PLANI_LARGO (Job 1) vuelve a READY primero tras su 1er REPORT" "Job $(limpio $PLANI | grep -a "finalizó Logger" | head -n 1 | sed -E 's/.*## \(([0-9]+)\).*/\1/')" "Job 1"
                chequear "aun asi los cortos hacen su 2da rafaga antes: Job del ultimo reporte" "Job $(jobs_reportes | awk '{print $NF}')" "Job 1"
                cfg=$PRUEBAS/escenarios/01_planificacion/configs/HRRN/planificador.config
                alfa=$(grep "^HRRN_ALFA" $cfg | cut -d= -f2 | tr -d ' \r')
                e0=$(grep "^ESTIMACION_INICIAL" $cfg | cut -d= -f2 | tr -d ' \r')
                echo "        estimaciones logueadas por Job (ALFA=$alfa, inicial=$e0):"
                limpio $PLANI | grep -a "Estimación próxima ráfaga" | sed -E 's/.*## \(([0-9]+)\) - .*: ([0-9]+)$/\1 \2/' \
                    | awk '$2 != u[$1] { u[$1] = $2; s[$1] = s[$1] " " $2 } END { for (j in s) print "          Job " j ":" s[j] }' | sort
                chequear "estimaciones que no cumplen Est = ALFA*Real + (1-ALFA)*Est anterior (rafagas medidas en el log)" "$(estimaciones_mal $alfa $e0)" "0"
                ;;
        esac
        ;;
    02_*)
        titulo "esperando que terminen los 3 Jobs"
        esperar_jobs 3 0
        titulo "resultado"
        chequear "comienzo de cada reporte" "$(reportes | sort -V | sed -E 's/^## \(([0-9]+)\) - (.{8}).*/\1:\2/' | tr '\n' ' ' | sed 's/ $//')" "1:FB53B6D4 2:B10CBEFF"
        chequear "largo de cada reporte (128 bytes)" "$(reportes | sort -V | sed -E 's/^## \(([0-9]+)\) - (.*)$/\1 \2/' | awk '{printf "%s%s:%d", s, $1, length($2) / 2; s = " "}')" "1:128 2:128"
        case $P in
            02_lru) otro=02_clockm; cfg=LRU ;;
            *) otro=02_lru; cfg=CLOCK-M ;;
        esac
        otro_log=$PRUEBAS/runtime/$(./deploy/correr.sh $otro run)/reportes.log
        if [ -s $otro_log ]; then
            chequear "reportes iguales a los de la corrida $otro" "$(si_no [ "$(reportes | sort -V)" = "$(grep -a "^## (" $otro_log | sort -V)" ])" "si"
        else
            echo "        (para comparar los reportes con el otro algoritmo, correr tambien ./deploy/prueba.sh $otro)"
        fi
        chequear "motivos de fin" "$(motivos)" "0:EXIT 1:EXIT 2:EXIT"
        echo "        reemplazos de paginas: $(contar $DIR/placa.out "## Reemplazo") ($(limpio $DIR/placa.out | grep -ao "JID Víctima: [0-9]*" | sed 's/.*: //' | sort -n | uniq -c | awk '{printf "%sJob %s: %s", s, $2, $1; s = ", "}'))"
        echo "        bajadas al Offload: $(contar $DIR/placa.out "Bajada al Offload")"
        chequear "victimas de ambos Jobs" "$(limpio $DIR/placa.out | grep -ao "JID Víctima: [0-9]*" | sort -u | wc -l)" "2"
        tam=$(grep "^TAM_PAGINA" $PRUEBAS/escenarios/02_memoria/configs/$cfg/placa.config | cut -d= -f2 | tr -d ' \r')
        chequear "victimas modificadas no bajadas o sin modificar bajadas al Offload" "$(limpio $DIR/placa.out | awk -v T=$tam '
            function num(re,   s) { if (!match($0, re)) return -1; s = substr($0, RSTART, RLENGTH); gsub(/[^0-9]/, "", s); return s + 0 }
            /Subida a Memoria/ { f = num("Marco: [0-9]+"); if (pend != "" && pend == f) { if (want != got) bad++; pend = "" } sucia[f] = 0 }
            / - Escritura - / { d = num("sica: [0-9]+"); n = num("Tama.*: [0-9]+"); for (f = int(d / T); f <= int((d + n - 1) / T); f++) sucia[f] = 1 }
            /## Reemplazo/ { if (pend != "" && want != got) bad++; pend = num("Marco: [0-9]+"); want = sucia[pend] ? 1 : 0; got = 0 }
            /Bajada al Offload/ { got = 1 }
            END { if (pend != "" && want != got) bad++; print bad + 0 }')" "0"
        echo "        falta mirar a mano: que nunca se elija como victima una pagina lockeada (la Placa no loguea los lockeos)"
        ;;
    03)
        titulo "esperando que terminen los 4 Jobs (los textos se tipean solos)"
        esperar_jobs 4 0
        titulo "resultado"
        textos=""
        for h in $(reportes | sort -V | sed -E 's/^## \(([0-9]+)\) - .*(.{16})$/\1:\2/'); do
            textos="$textos ${h%%:*}:$(texto_hex ${h#*:})"
        done
        chequear "texto al final de cada reporte" "${textos# }" "1:PERRO001 2:GATO0002 3:LORO0003"
        lotes=""
        n=0
        for texto in PERRO001 GATO0002 LORO0003; do
            n=$((n + 1))
            esperado="## ($n) - $(hex_de -N 96 $PRUEBAS/datos/SERV_$n.bin)$(printf %s $texto | hex_de)"
            lotes="$lotes $n:$(si_no [ "$(reportes | grep -aF "## ($n) - ")" = "$esperado" ])"
        done
        chequear "cada reporte es el lote del Job seguido del texto" "${lotes# }" "1:si 2:si 3:si"
        chequear "el Loader atiende otros Jobs mientras el Labeler espera PERRO001" "$(si_no [ $(limpio $PLANI | awk '/Ingrese/ && !a { a = 1; next } a && /tecleado: PERRO001/ { exit } a && /(inicia|finalizó) Loader/ { n++ } END { print n + 0 }') -gt 0 ])" "si"
        chequear "problemas en los Servicios (de a uno, FIFO, Job bloqueado y paginas lockeadas hasta el final)" "$(limpio $PLANI | awk '
            function jid(   s) { match($0, /## \([0-9]+\)/); s = substr($0, RSTART + 4, RLENGTH - 5); return s }
            /Solicitó syscall: LOAD_BATCH/ { pedidos["Loader"] = pedidos["Loader"] " " jid() }
            /Solicitó syscall: LABEL/ { pedidos["Labeler"] = pedidos["Labeler"] " " jid() }
            /Solicitó syscall: REPORT/ { pedidos["Logger"] = pedidos["Logger"] " " jid() }
            / inicia (Loader|Labeler|Logger)$/ { s = $NF; j = jid(); if (ocupado[s] != "") bad++; ocupado[s] = j; en[j] = s; desl[j] = 0; atendidos[s] = atendidos[s] " " j }
            /Deslockeo de páginas/ { j = jid(); if (en[j] == "") bad++; desl[j] = 1 }
            /finalizó (Loader|Labeler|Logger) y pasa a READY/ { j = jid(); s = en[j]; if (s == "" || ocupado[s] != j || !desl[j]) bad++; ocupado[s] = ""; en[j] = "" }
            /Pasa del estado BLOCKED al estado READY/ { if (en[jid()] != "") bad++ }
            END { for (s in pedidos) if (pedidos[s] != atendidos[s]) bad++; print bad + 0 }')" "0"
        chequear "motivos de fin" "$(motivos)" "0:EXIT 1:EXIT 2:EXIT 3:EXIT"
        ;;
    04_*)
        titulo "esperando que terminen los 3 Jobs"
        esperar_jobs 3 0
        titulo "LS, reinicio del Storage y LS"
        ./deploy/storage.sh reiniciar $P
        ultimas_dos_ls
        titulo "resultado"
        chequear "el Storage volvio a levantar y respondio el LS" "$(si_no reinicio_ok)" "si"
        if [ $P = 04_checkpoints ]; then
            chequear "motivos de fin" "$(motivos)" "0:EXIT 1:EXIT 2:ERROR_STORAGE"
            chequear "el Job 2 carga el Checkpoint que guardo el Job 1 (mismo reporte)" "$(si_no [ -n "$(reportes | grep -a "^## (1)")" -a "$(reportes | grep -a "^## (1)" | tail -n 1 | cut -d' ' -f4)" = "$(reportes | grep -a "^## (2)" | head -n 1 | cut -d' ' -f4)" ])" "si"
            chequear "el DELETE inexistente no finaliza al Job 2: sus LOAD_CHECKPOINT" "$(contar $PLANI "## \(2\) - Solicitó syscall: LOAD_CHECKPOINT")" "2"
            chequear "LS despues de reiniciar" "${DESPUES:-vacio}" "vacio"
        else
            chequear "motivos de fin" "$(motivos)" "0:ERROR_STORAGE 1:ERROR_STORAGE 2:EXIT"
            chequear "errores del Storage" "$(limpio $DIR/storage.out | grep -aoE "(Directorio lleno|Falta de espacio).*: [a-z_0-9]+" | sed -E 's/ (al|en).*: /: /' | tr '\n' ',' | sed 's/,$//')" "Directorio lleno: ck_5,Falta de espacio: ck_enorme"
            chequear "LS despues de reiniciar" "$DESPUES" "ck_1(64) ck_grande(128) ck_otro(1472) ck_4(64)"
        fi
        chequear "LS igual antes y despues" "$([ "$ANTES" = "$DESPUES" ] && echo si || echo no)" "si"
        ;;
    05_*)
        titulo "esperando el momento del kill -9"
        ./deploy/storage.sh matar $P || exit 1
        sleep 1
        marcas=$(limpio $DIR/storage.out | grep -ao "asiento: 2: - [A-Z]*" | sed 's/.* //' | tr '\n' ' ' | sed 's/ $//')
        [ $P = 05_a ] && esperado=ninguna || esperado=COMMIT
        chequear "marcas que tenia el asiento 2 cuando murio el Storage" "${marcas:-ninguna}" "$esperado"
        ./deploy/parar.sh > /dev/null
        echo "cortados Placa, Planificador y Core"
        titulo "recuperacion del Storage (dos arranques con LS y CAT)"
        desde=$(wc -l < $DIR/storage.out)
        ./deploy/storage.sh recuperar $P | grep -v "^el storage sigue"
        limpio $DIR/storage.out | tail -n +$((desde + 1)) | awk '/Servidor levantado/ { b++ } b && /^[0-9]+ +[01] |bytes[)]:/ { print b "|" $0 }' > $DIR/.arranques
        arranque1=$(grep "^1|" $DIR/.arranques | cut -d'|' -f2-)
        arranque2=$(grep "^2|" $DIR/.arranques | cut -d'|' -f2-)
        rm -f $DIR/.arranques
        titulo "verificacion: Placa, Planificador con JOURNAL_VERIFICAR y Core 1"
        base=$(contar $PLANI "finalizó su ejecución")
        rep=$(reportes | wc -l)
        ./deploy/prueba.sh $P placa planificador:verificar core1 > /dev/null
        esperar_jobs 1 $base
        titulo "resultado"
        if [ $P = 05_a ]; then
            chequear "veces que el asiento 2 sale DESCARTADO (dos arranques)" "$(contar $DIR/storage.out "Asiento: 2 - DESCARTADO")" "2"
            chequear "tamaño de modelo" "$(limpio $DIR/storage.out | grep -aE "^[0-9]+ +1 +modelo" | tail -n 1 | awk '{print $4}')" "256"
            chequear "primer reporte de la verificacion" "$(reportes | sed -n "$((rep + 1))p" | sed -E 's/^## \([0-9]+\) - //')" "56312D424C4F5155452D30302D313131"
            chequear "segundo reporte (fin del modelo, version anterior entera)" "$(reportes | sed -n "$((rep + 2))p" | sed -E 's/^## \([0-9]+\) - //')" "31313131313131313131313131313131"
        else
            chequear "veces que el asiento 2 se re-aplica (solo el primer arranque)" "$(contar $DIR/storage.out "Asiento: 2 - APLICADO")" "1"
            chequear "tamaño de modelo" "$(limpio $DIR/storage.out | grep -aE "^[0-9]+ +1 +modelo" | tail -n 1 | awk '{print $4}')" "512"
            chequear "primer reporte de la verificacion" "$(reportes | sed -n "$((rep + 1))p" | sed -E 's/^## \([0-9]+\) - //')" "56322D424C4F5155452D30302D323232"
            chequear "segundo reporte (fin del modelo, version nueva entera)" "$(reportes | sed -n "$((rep + 2))p" | sed -E 's/^## \([0-9]+\) - //')" "32323232323232323232323232323232"
        fi
        chequear "LS y CAT iguales en los dos arranques" "$(si_no [ -n "$arranque1" -a "$arranque1" = "$arranque2" ])" "si"
        echo "        el texto de ese reporte es: $(texto_hex $(reportes | sed -n "$((rep + 1))p" | sed -E 's/^## \([0-9]+\) - //'))"
        ;;
    06)
        titulo "Cores entrando y saliendo"
        sleep 8
        desde=$(wc -l < $PLANI)
        ./deploy/prueba.sh 06 core3 > /dev/null
        fin=$((SECONDS + 10))
        until tail -n +$((desde + 1)) $PLANI | grep -aq "## Módulo: CORE" || [ $SECONDS -ge $fin ]; do sleep 0.2; done
        hasta=$((desde + $(tail -n +$((desde + 1)) $PLANI | grep -an "## Módulo: CORE" | head -n 1 | cut -d: -f1)))
        listos=$(head -n $hasta $PLANI | limpio | awk '/Pasa del estado/ { match($0, /## \([0-9]+\)/); st[substr($0, RSTART + 4, RLENGTH - 5)] = $NF } END { for (j in st) if (st[j] == "READY") n++; print n + 0 }')
        chequear "Jobs en READY cuando se conecto el Core 3 (planificador.out linea $hasta)" "$(si_no [ $listos -gt 0 ]) ($listos)" "si ($listos)"
        for intento in 1 2 3; do
            pid=$(pgrep -f "$TP/core/bin/core .* 1\$")
            grep -aqm1 -E "Ejecutando: (FORWARD|BACKWARD)" <(timeout 120 tail -n 0 -f $DIR/core1.out)
            kill $pid
            sleep 0.5
            ultima=$(limpio $DIR/core1.out | grep -aE "Ejecutando:|FETCH|Page Fault" | tail -n 1 | sed 's/.*## //')
            echo "  cortado el Core 1 (intento $intento), ultima linea de ejecucion en su log: $ultima"
            sleep 5
            ./deploy/prueba.sh 06 core1 > /dev/null
            echo "  reconectado el Core 1"
            cortado=no
            [[ "$ultima" =~ Ejecutando:\ (FORWARD|BACKWARD) ]] && cortado=si && break
            sleep 2
        done
        chequear "Core 1 cortado mientras ejecutaba FORWARD o BACKWARD" "$cortado" "si"
        titulo "esperando que terminen los 13 Jobs"
        esperar_jobs 13 0
        titulo "INFO en la Placa y LS en el Storage"
        desde_placa=$(wc -l < $DIR/placa.out)
        desde_storage=$(wc -l < $DIR/storage.out)
        ./deploy/escribir.sh placa INFO > /dev/null
        ./deploy/escribir.sh storage LS > /dev/null
        sleep 3
        tail -n +$((desde_placa + 1)) $DIR/placa.out | limpio | grep -av "^\["
        tail -n +$((desde_storage + 1)) $DIR/storage.out | limpio | grep -aE "^Idx|^[0-9]+ +1 "
        titulo "resultado"
        chequear "Jobs terminados con EXIT" "$(contar $PLANI "motivo de EXIT")" "13"
        chequear "cantidad de reportes" "$(reportes | wc -l)" "12"
        chequear "memoria ocupada al final" "$(tail -n +$((desde_placa + 1)) $DIR/placa.out | limpio | grep -ao "Memoria ocupada: [0-9.]*%" | tail -n 1)" "Memoria ocupada: 0.00%"
        chequear "checkpoints en el Storage" "$(tail -n +$((desde_storage + 1)) $DIR/storage.out | limpio | grep -aE "^[0-9]+ +1 " | awk '{print $3"("$4")"}' | sort | tr '\n' ' ' | sed 's/ $//')" "est_1(160) est_2(160) est_3(160) est_4(160) est_5(160) est_6(160)"
        vivos=""
        for m in storage placa planificador; do pgrep -f "$TP/$m/bin/$m" > /dev/null && vivos="$vivos $m"; done
        for n in 1 2 3; do pgrep -f "$TP/core/bin/core .* $n\$" > /dev/null && vivos="$vivos core$n"; done
        chequear "modulos vivos al final (ninguno finalizo de forma abrupta)" "${vivos# }" "storage placa planificador core1 core2 core3"
        echo "        falta mirar a mano: htop en otra consola, los modulos tienen que estar en 0% de CPU"
        ;;
esac

echo
echo "===== $BIEN bien, $MAL mal"
echo "logs completos en $DIR"
echo "los modulos siguen levantados. para cortar todo: ./deploy/parar.sh"
