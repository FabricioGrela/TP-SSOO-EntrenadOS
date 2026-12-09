#!/bin/bash
cd "$(dirname "$0")/.." || exit 1
PRUEBAS=${PRUEBAS:-~/entrenados-pruebas/entregas_finales}

uso() {
    echo "uso (en la maquina del storage):"
    echo "  ./deploy/storage.sh reiniciar <prueba>    LS, corta y levanta el storage, LS"
    echo "  ./deploy/storage.sh matar <05_a|05_b>     espera el momento justo y hace kill -9"
    echo "  ./deploy/storage.sh recuperar <05_a|05_b> levanta, LS y CAT, corta, y lo mismo otra vez"
    exit 1
}

[ $# -eq 2 ] || uso
P=$2
RUN=$(./deploy/correr.sh $P run) || { echo "$RUN"; exit 1; }
OUT=$PRUEBAS/runtime/$RUN/storage.out

contar() {
    grep -acE -- "$1" $OUT 2> /dev/null
}

esperar() {
    local fin=$((SECONDS + $3))
    until [ "$(contar "$1")" -ge $2 ]; do
        [ $SECONDS -ge $fin ] && { echo "no aparecio en el log: $1"; return 1; }
        sleep 0.2
    done
}

levantar() {
    local n=$(contar "Servidor levantado")
    ./deploy/prueba.sh $P storage > /dev/null
    esperar "Servidor levantado" $((n + 1)) 120
}

ls_y_cat() {
    local n=$(contar "^Idx")
    ./deploy/escribir.sh storage LS > /dev/null
    esperar "^Idx" $((n + 1)) 10
    if [ "$1" = "cat" ]; then
        n=$(contar "bytes[)]:")
        ./deploy/escribir.sh storage "CAT modelo 16" > /dev/null
        esperar "bytes[)]:" $((n + 1)) 30
    fi
    sleep 0.5
}

mostrar() {
    tail -n +$(($1 + 1)) $OUT | sed 's/\x1b\[[0-9;]*m//g' | grep -aE "Recuperaci|^Idx|^[0-9]+ +[01] |bytes[)]:|Servidor levantado"
}

case $1 in
    reiniciar)
        desde=$(wc -l < $OUT)
        echo "LS antes de reiniciar"
        ls_y_cat
        ./deploy/parar.sh storage > /dev/null
        sleep 1
        echo "storage cortado, levantandolo de nuevo"
        levantar
        echo "LS despues de reiniciar"
        ls_y_cat
        echo
        mostrar $desde
        ;;
    matar)
        case $P in
            05_a) marca="Asiento iniciado: 2"; momento="inicio del asiento 2 (antes del COMMIT)" ;;
            05_b) marca="asiento: 2: - COMMIT"; momento="COMMIT del asiento 2 (antes del APPLIED)" ;;
            *) echo "matar es solo para 05_a y 05_b"; exit 1 ;;
        esac
        echo "esperando el $momento... (Ctrl+C para cancelar)"
        esperar "$marca" 1 900 || exit 1
        ./deploy/parar.sh storage -9
        grep -a "$marca" $OUT | sed 's/\x1b\[[0-9;]*m//g'
        ;;
    recuperar)
        desde=$(wc -l < $OUT)
        echo "primer arranque"
        levantar
        ls_y_cat cat
        ./deploy/parar.sh storage > /dev/null
        sleep 1
        echo "segundo arranque"
        levantar
        ls_y_cat cat
        echo
        mostrar $desde
        echo
        echo "el storage sigue levantado. ahora: placa, planificador:verificar y core1"
        ;;
    *) uso ;;
esac
