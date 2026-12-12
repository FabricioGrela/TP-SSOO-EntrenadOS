#!/bin/bash
cd "$(dirname "$0")/.." || exit 1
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
        case $P in
            01_fifo) esperado="78 02 06 F0 04 0C" ;;
            01_rr)   esperado="02 06 04 0C 78 F0" ;;
            01_hrrn) esperado="78 02 06 04 0C F0" ;;
        esac
        if [ "$P" = 01_rr ]; then
            orden=$(limpio "$PLANI" | grep -a "finalizó su ejecución" | sed -E 's/.*## \(([0-9]+)\) finalizó.*/\1/' | tr '\n' ' ' | sed 's/ $//')
            primero=$(echo "$orden" | awk '{print $1}')
            ultimo=$(echo "$orden" | awk '{print $NF}')
            chequear "ultimo Job en finalizar" "$ultimo" "1"
        else
            chequear "orden de los reportes" "$(reportes | sed -E 's/^## \([0-9]+\) - (..).*/\1/' | tr '\n' ' ' | sed 's/ $//')" "$esperado"
        fi
        chequear "motivos de fin" "$(motivos)" "0:EXIT 1:EXIT 2:EXIT 3:EXIT"
        [ $P = 01_rr ] && echo "        desalojos por quantum: $(contar $PLANI "fin de quantum")"
        [ $P = 01_hrrn ] && echo "        estimaciones HRRN logueadas: $(contar $PLANI "Prioridad HRRN")"
        ;;
    02_*)
        titulo "esperando que terminen los 3 Jobs"
        esperar_jobs 3 0
        titulo "resultado"
        chequear "comienzo de cada reporte" "$(reportes | sort -V | sed -E 's/^## \(([0-9]+)\) - (.{8}).*/\1:\2/' | tr '\n' ' ' | sed 's/ $//')" "1:FB53B6D4 2:B10CBEFF"
        chequear "motivos de fin" "$(motivos)" "0:EXIT 1:EXIT 2:EXIT"
        echo "        reemplazos de paginas: $(contar $DIR/placa.out "## Reemplazo")"
        echo "        bajadas al Offload (solo paginas modificadas): $(contar $DIR/placa.out "Bajada al Offload")"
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
        chequear "motivos de fin" "$(motivos)" "0:EXIT 1:EXIT 2:EXIT 3:EXIT"
        ;;
    04_*)
        titulo "esperando que terminen los 3 Jobs"
        esperar_jobs 3 0
        titulo "LS, reinicio del Storage y LS"
        ./deploy/storage.sh reiniciar $P
        ultimas_dos_ls
        titulo "resultado"
        if [ $P = 04_checkpoints ]; then
            chequear "motivos de fin" "$(motivos)" "0:EXIT 1:EXIT 2:ERROR_STORAGE"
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
        ./deploy/parar.sh > /dev/null
        echo "cortados Placa, Planificador y Core"
        titulo "recuperacion del Storage (dos arranques con LS y CAT)"
        ./deploy/storage.sh recuperar $P | grep -v "^el storage sigue"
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
        else
            chequear "veces que el asiento 2 se re-aplica (solo el primer arranque)" "$(contar $DIR/storage.out "Asiento: 2 - APLICADO")" "1"
            chequear "tamaño de modelo" "$(limpio $DIR/storage.out | grep -aE "^[0-9]+ +1 +modelo" | tail -n 1 | awk '{print $4}')" "512"
            chequear "primer reporte de la verificacion" "$(reportes | sed -n "$((rep + 1))p" | sed -E 's/^## \([0-9]+\) - //')" "56322D424C4F5155452D30302D323232"
        fi
        echo "        el texto de ese reporte es: $(texto_hex $(reportes | sed -n "$((rep + 1))p" | sed -E 's/^## \([0-9]+\) - //'))"
        ;;
    06)
        titulo "Cores entrando y saliendo"
        sleep 8
        ./deploy/prueba.sh 06 core3 > /dev/null
        echo "  conectado el Core 3 con Jobs en READY"
        base=$(contar $DIR/core1.out "Ejecutando: (FORWARD|BACKWARD)")
        fin=$((SECONDS + 120))
        until [ $(contar $DIR/core1.out "Ejecutando: (FORWARD|BACKWARD)") -gt $base ] || [ $SECONDS -ge $fin ]; do
            sleep 0.1
        done
        ./deploy/parar.sh core1 > /dev/null
        echo "  cortado el Core 1 mientras ejecutaba: $(limpio $DIR/core1.out | grep -aE "Ejecutando: (FORWARD|BACKWARD)" | tail -n 1 | sed 's/.*## //')"
        sleep 5
        ./deploy/prueba.sh 06 core1 > /dev/null
        echo "  reconectado el Core 1"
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
        echo "        falta mirar a mano: htop en otra consola, los modulos tienen que estar en 0% de CPU"
        ;;
esac

echo
echo "===== $BIEN bien, $MAL mal"
echo "logs completos en $DIR"
echo "los modulos siguen levantados. para cortar todo: ./deploy/parar.sh"
