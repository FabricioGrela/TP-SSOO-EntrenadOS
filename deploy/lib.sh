#!/bin/bash
# lib.sh - funciones comunes de los scripts de entrega. Se usa con:  . "$(dirname "$0")/lib.sh"
# shellcheck disable=SC2034
#
# API (los scripts de cada prueba NO deben editar este archivo)
#  Argumentos y caso
#   ent_args "$@"                  --manual | --dejar | --solo m1,m2 | --chequear DIR | --ayuda; el resto queda en ARGS[]
#   uso_comun                      texto de las opciones comunes (para el uso de cada script)
#   caso_init ESC CFG RUN JOB N    valida PRUEBAS, configs y binarios; fija TP PRUEBAS CONF CONF_MOD DIR MODS LOCALES
#   preparar_corrida               puertos libres, Storage vacio, Offload/reportes/logs nuevos, fifos, trap de limpieza
#   es_local MOD                   0 si el modulo corre en esta maquina (--solo filtra)
#  Modulos (MOD = storage|placa|planificador|coreN). En --manual cada funcion imprime el paso y detecta el efecto en el log
#   levantar MOD [ARG]             arranca (ARG: Job inicial del planificador) y espera "Servidor levantado"/"Conectado"
#   detener MOD [TERM|KILL]        corta el modulo; reiniciar MOD [ARG] = detener + levantar
#   matar_en MOD ARCHIVO RE [N]    kill -9 al MOD cuando RE aparece N veces en ARCHIVO
#   escribir MOD TEXTO [RE [N]]    manda TEXTO a la consola del modulo; espera RE si se da
#   parar_todo                     corta todos los modulos de DIR (por PID); mantener = esperar Ctrl+C
#   esperar_jobs N                 espera N "finalizo su ejecucion" en planificador.out
#  Logs
#   esperar_log ARCH RE [N T DESDE] 0 si RE aparece >= N veces (despues de la linea DESDE) antes de T segundos
#   contar_log ARCH RE [DESDE]     cuantas lineas coinciden;  log_arranque MOD K = log del K-esimo arranque
#   limpio [ARCH]                  saca colores y el prompt "storage> ";  ev ARCH RE [MAX]  imprime evidencia
#   linea ARCH N                   imprime la linea N como evidencia;  motivos / reportes_log / cfg_val ARCH CLAVE
#  Informe
#   titulo T | esperado "texto del PDF" | dato "texto" | bien M | mal M | mirar "que mirar y donde" | evento T
#   resumen                        ultima linea "N bien, M mal, K para mirar a mano" y devuelve 1 si hubo MAL
#  Entorno: VALGRIND=1 (modulos con valgrind, informe en DIR/valgrind_<modulo>.<pid>.txt), PRUEBAS (escenarios oficiales), IP_PLANIFICADOR / IP_PLACA / IP_STORAGE (corrida distribuida: configs
#   parcheadas en DIR/cfg), T_MOD T_FIN T_MANUAL (timeouts en segundos), POLL (segundos entre lecturas del log)

ENT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)   # logico, no pwd -P: en dev "entrega" es un symlink
TP=$(cd "$ENT_DIR/.." && pwd)
T_MOD=${T_MOD:-120}
T_FIN=${T_FIN:-900}
T_MANUAL=${T_MANUAL:-1800}
POLL=${POLL:-0.1}
BIEN=0
MAL=0
MIRAR=0
PASO=0
MODO=auto
DEJAR=
SOLO=
CHEQUEAR_DIR=
USO_AYUDA=
ARGS=()
declare -A FD

die() {
    echo "ERROR: $*" >&2
    exit 2
}

uso_comun() {
    echo "  --manual        cada modulo en su terminal y las acciones a mano; el script detecta cada paso en los logs"
    echo "  --dejar         al terminar no corta los modulos"
    echo "  --solo LISTA    levanta solo esos modulos en esta maquina (storage,placa,planificador,core1,...)"
    echo "  --chequear DIR  no levanta nada: vuelve a chequear los logs que hay en DIR"
    echo "  variables: PRUEBAS=<carpeta entregas_finales>  IP_PLANIFICADOR/IP_PLACA/IP_STORAGE (varias maquinas)"
}

ent_args() {
    ARGS=()
    while [ $# -gt 0 ]; do
        case $1 in
            --manual) MODO=manual ;;
            --dejar) DEJAR=1 ;;
            --solo) [ -n "${2:-}" ] || die "--solo necesita una lista, por ejemplo: --solo storage,placa"; SOLO=$2; shift ;;
            --chequear) [ -n "${2:-}" ] || die "--chequear necesita una carpeta con logs"; MODO=chequear; CHEQUEAR_DIR=$2; shift ;;
            -h|--help|--ayuda) USO_AYUDA=1 ;;
            -*) die "opcion desconocida: $1 (probá --ayuda)" ;;
            *) ARGS+=("$1") ;;
        esac
        shift
    done
}

# ---------- modulos ----------
bin_de() { case $1 in core*) echo core ;; *) echo "$1" ;; esac; }
nombre_mod() {
    case $1 in
        storage) echo Storage ;;
        placa) echo Placa ;;
        planificador) echo Planificador ;;
        core*) echo "Core ${1#core}" ;;
    esac
}
listo_re() {
    case $1 in
        core*) echo "Conectado a Planificador exitosamente" ;;
        *) echo "Servidor levantado correctamente en el puerto" ;;
    esac
}
es_local() { [[ ",$LOCALES," == *",$1,"* ]]; }

cfg_orig() { # modulo -> config oficial sin tocar
    local f
    case $1 in
        core*) f=$CONF/core-${1#core}.config; [ -f "$f" ] || f=$CONF/core-1.config ;;
        *) f=$CONF_MOD/$1.config ;;
    esac
    [ -f "$f" ] || { echo "no encuentro el config de $1: $f" >&2; return 1; }
    echo "$f"
}

cfg_val() { grep -a "^$2=" "$1" 2> /dev/null | head -n 1 | cut -d= -f2- | tr -d ' \r'; }

cfg_modulo() { # modulo -> config a usar (el oficial, o una copia con las IP_* de las variables de entorno)
    local f o v k
    local -a sedargs=()
    f=$(cfg_orig "$1") || return 1
    for k in IP_PLANIFICADOR IP_PLACA IP_STORAGE; do
        v=${!k:-}
        [ -n "$v" ] || continue
        [[ $v =~ ^[A-Za-z0-9._:-]+$ ]] || { echo "$k tiene un valor raro: $v" >&2; return 1; }
        sedargs+=(-e "s/^$k=.*/$k=$v/")
    done
    if [ ${#sedargs[@]} -eq 0 ]; then
        echo "$f"
        return 0
    fi
    mkdir -p "$DIR/cfg"
    o=$DIR/cfg/$(basename "$f")
    sed "${sedargs[@]}" "$f" > "$o"
    echo "$o"
}

ruta_cfg() { # modulo CLAVE -> ruta absoluta de un path del config (relativo a PRUEBAS)
    local c v
    c=$(cfg_orig "$1") || return 1
    v=$(cfg_val "$c" "$2")
    case $v in /*) echo "$v" ;; *) echo "$PRUEBAS/${v#./}" ;; esac
}

reportes_log() {
    if [ -f "$DIR/reportes.log" ]; then echo "$DIR/reportes.log"; else ruta_cfg planificador PATH_REPORTES; fi
}

caso_init() { # ESC CFG RUN JOB NCORES
    local m i
    ESC=$1
    CFG=$2
    RUN=$3
    JOB=$4
    NCORES=${5:-1}
    PRUEBAS=${PRUEBAS:-$HOME/entrenados-pruebas/entregas_finales}
    [ -d "$PRUEBAS/escenarios/$ESC" ] || die "no encuentro las pruebas oficiales en $PRUEBAS (falta escenarios/$ESC). Clonalas o indicá la carpeta: PRUEBAS=/ruta/entregas_finales $0 ..."
    PRUEBAS=$(cd "$PRUEBAS" && pwd)
    CONF=$PRUEBAS/escenarios/$ESC/configs
    CONF_MOD=$CONF${CFG:+/$CFG}
    [ -d "$CONF_MOD" ] || die "no encuentro la carpeta de configs: $CONF_MOD"
    [ -f "$PRUEBAS/scripts/$JOB" ] || die "no encuentro el Job inicial $JOB en $PRUEBAS/scripts"
    if [ "$MODO" = chequear ]; then
        [ -d "$CHEQUEAR_DIR" ] || die "no existe la carpeta de logs: $CHEQUEAR_DIR"
        DIR=$(cd "$CHEQUEAR_DIR" && pwd)
    else
        DIR=$PRUEBAS/runtime/$RUN
    fi
    MODS=(storage placa planificador)
    for ((i = 1; i <= NCORES; i++)); do MODS+=("core$i"); done
    if [ -n "$SOLO" ]; then
        for m in ${SOLO//,/ }; do
            [[ " ${MODS[*]} " == *" $m "* ]] || die "--solo: modulo desconocido '$m' (validos: ${MODS[*]})"
        done
        LOCALES=$SOLO
    else
        LOCALES=$(IFS=,; echo "${MODS[*]}")
    fi
    [ "$MODO" = chequear ] && return 0
    for m in ${LOCALES//,/ }; do
        local b
        b=$(bin_de "$m")
        [ -x "$TP/$b/bin/$b" ] || die "falta el binario $TP/$b/bin/$b. Compilalo (make -C $b) y corré el script desde la raiz del TP: ./entrega/$(basename "$0")"
        if ldd "$TP/$b/bin/$b" 2> /dev/null | grep -q "not found"; then
            die "al binario $b le falta una biblioteca ($(ldd "$TP/$b/bin/$b" | grep 'not found' | head -n 1 | tr -d '\t')). ¿Falta instalar las so-commons-library o exportar LD_LIBRARY_PATH?"
        fi
        cfg_orig "$m" > /dev/null || exit 2
    done
}

# ---------- logs ----------
limpio() { sed -e 's/\x1b\[[0-9;]*m//g' -e 's/^storage> //' "$@"; }

lineas() { if [ -f "$1" ]; then wc -l < "$1"; else echo 0; fi; }

contar_log() { # archivo regex [desde_linea]
    local n
    n=$(tail -n +$((${3:-0} + 1)) "$1" 2> /dev/null | grep -aEc -- "$2")
    echo "${n:-0}"
}

esperar_log() { # archivo regex [n=1] [timeout=T_MOD] [desde_linea=0]
    local fin=$((SECONDS + ${4:-$T_MOD}))
    while [ "$(contar_log "$1" "$2" "${5:-0}")" -lt "${3:-1}" ]; do
        [ $SECONDS -ge $fin ] && return 1
        sleep "$POLL"
    done
    return 0
}

log_arranque() { # modulo k -> log del k-esimo arranque (1, 2, ...)
    local f=$DIR/$1.out s e
    s=$(sed -n "${2}p" "$DIR/$1.starts" 2> /dev/null)
    e=$(sed -n "$(($2 + 1))p" "$DIR/$1.starts" 2> /dev/null)
    [ -n "$s" ] || return 1
    if [ -n "$e" ]; then sed -n "$((s + 1)),${e}p" "$f"; else tail -n +$((s + 1)) "$f"; fi
}

ev() { # archivo regex [max=8]: lineas del log como evidencia
    limpio "$1" 2> /dev/null | grep -anE -- "$2" | head -n "${3:-8}" | cut -c1-230 | sed "s|^|        $(basename "$1"):|"
}

linea() { # archivo n
    printf '        %s:%s:%s\n' "$(basename "$1")" "$2" "$(limpio "$1" | sed -n "${2}p" | cut -c1-230)"
}

motivos() { # "jid:MOTIVO ..." de los Jobs finalizados
    limpio "$DIR/planificador.out" | grep -ao "## ([0-9]*) finalizó su ejecución con motivo de [A-Z_]*" \
        | sed -E 's/## \(([0-9]+)\) .* de ([A-Z_]+)/\1:\2/' | sort -n | tr '\n' ' ' | sed 's/ $//'
}

# ---------- informe ----------
titulo() { echo; echo "===== $1"; }
esperado() { echo; echo "Resultado esperado (PDF): \"$1\""; }
dato() { echo "      $*"; }
bien() { BIEN=$((BIEN + 1)); echo "    BIEN: $*"; }
mal() { MAL=$((MAL + 1)); echo "    MAL: $*"; }
mirar() { MIRAR=$((MIRAR + 1)); echo "    MIRAR A MANO: $*"; }
evento() { echo "  [$(date +%H:%M:%S)] $1" | tee -a "$DIR/eventos.txt"; }
resumen() {
    echo
    echo "$BIEN bien, $MAL mal, $MIRAR para mirar a mano - logs en $DIR (y los .log de cada modulo en $PRUEBAS)"
    [ "$MAL" -eq 0 ]
}

# ---------- procesos ----------
vivo() { local s; s=$(ps -o stat= -p "$1" 2> /dev/null); [ -n "$s" ] && [ "${s:0:1}" != Z ]; }

pid_de() { # modulo -> pid si el .pid existe y sigue vivo
    local p
    p=$(cat "$DIR/$1.pid" 2> /dev/null)
    [[ $p =~ ^[0-9]+$ ]] || return 1
    vivo "$p" || return 1
    tr '\0' ' ' < "/proc/$p/cmdline" 2> /dev/null | grep -qE "/$(bin_de "$1")/bin/|/bin/$1\.sh" || return 1
    echo "$p"
}

_parar() { # modulo senal
    local p i
    p=$(pid_de "$1") || return 0
    kill "-$2" "$p" 2> /dev/null
    for i in $(seq 1 "$([ "${VALGRIND:-0}" = 1 ] && echo 600 || echo 50)"); do vivo "$p" || break; sleep 0.1; done
    vivo "$p" && kill -KILL "$p" 2> /dev/null
    wait "$p" 2> /dev/null
    return 0
}

parar_todo() {
    local f m lista=""
    for f in "$DIR"/*.pid; do
        [ -e "$f" ] || continue
        m=$(basename "$f" .pid)
        pid_de "$m" > /dev/null && lista="$lista $m"
        _parar "$m" TERM
    done
    [ -n "$lista" ] && echo "  modulos cortados:$lista"
    return 0
}

limpieza() { [ "$MODO" = auto ] && [ -z "$DEJAR" ] && parar_todo > /dev/null 2>&1; return 0; }

mantener() {
    echo
    if [ "$MODO" = manual ]; then
        echo "Modulos locales levantados en sus terminales (al final: LS en el Storage / INFO en la Placa si estan aca; Ctrl+C en cada terminal los corta). Ctrl+C aca solo termina este script."
    else
        echo "Modulos locales levantados. Ctrl+C los corta (o ./entrega/parar.sh desde otra terminal)."
    fi
    while :; do sleep 1; done
}

# ---------- preparacion ----------
puerto_ocupado() {
    if command -v ss > /dev/null; then
        [ -n "$(ss -ltnH "sport = :$1" 2> /dev/null)" ]
    else
        (exec 9<> "/dev/tcp/127.0.0.1/$1") 2> /dev/null
    fi
}

preparar_corrida() {
    local m c p v
    for m in storage placa planificador; do
        es_local "$m" || continue
        c=$(cfg_orig "$m") || exit 2
        p=$(cfg_val "$c" PUERTO_ESCUCHA)
        puerto_ocupado "$p" && die "el puerto $p ($(nombre_mod "$m")) ya esta en uso. ¿Quedo algo de otra corrida? Probá ./entrega/parar.sh; para ver quien lo usa: ss -ltnp 'sport = :$p'"
    done
    # partir de cero (PDF: Storage vacio, Offload nuevo, sin reportes ni logs viejos)
    [ -n "$RUN" ] && [ "$DIR" = "$PRUEBAS/runtime/$RUN" ] || die "carpeta de corrida rara: $DIR"
    rm -rf "$DIR"
    rm -f "$PRUEBAS"/*.log
    mkdir -p "$DIR/bin"
    es_local planificador && rm -f "$(ruta_cfg planificador PATH_REPORTES)"
    es_local placa && rm -f "$(ruta_cfg placa PATH_OFFLOAD)"
    if es_local storage; then
        v=$(ruta_cfg storage PATH_STORAGE)
        mkdir -p "$v"
        [ -z "$(ls -A "$v")" ] || die "el Storage no esta vacio: $v (borralo a mano para partir de cero)"
    fi
    for m in ${LOCALES//,/ }; do
        [ "$MODO" = auto ] || continue
        case $m in core*) continue ;; esac
        mkfifo "$DIR/$m.in"
        exec {v}<> "$DIR/$m.in"
        FD[$m]=$v
    done
    trap limpieza EXIT
    trap 'exit 130' INT TERM
    echo "Modo: $MODO. Configs de: $CONF_MOD"
    echo "Corrida en: $DIR (logs de cada modulo: <modulo>.out)"
    [ -n "${IP_PLANIFICADOR}${IP_PLACA}${IP_STORAGE}" ] && echo "IPs: planificador=${IP_PLANIFICADOR:-(config)} placa=${IP_PLACA:-(config)} storage=${IP_STORAGE:-(config)}"
    [ -n "$SOLO" ] && echo "Modulos en esta maquina: $SOLO"
    return 0
}

vg_pre() { # modulo -> prefijo de valgrind si VALGRIND=1 (un archivo valgrind_<modulo>.<pid>.txt por arranque)
    [ "${VALGRIND:-0}" = 1 ] || return 0
    command -v valgrind > /dev/null || die "VALGRIND=1 pero valgrind no esta instalado (sudo apt install valgrind)"
    printf 'valgrind --leak-check=full --log-file=%q ' "$DIR/valgrind_$1.%p.txt"
}

lanzador() { # modulo [arg]: escribe DIR/bin/<modulo>.sh (el mismo comando se usa en auto y en manual)
    local m=$1 b cfg arg=${2:-} f=$DIR/bin/$1.sh
    b=$(bin_de "$m")
    cfg=$(cfg_modulo "$m") || exit 2
    case $m in core*) arg=${m#core} ;; esac
    {
        echo '#!/bin/bash'
        printf 'cd %q || exit 1\n' "$PRUEBAS"
        printf 'echo $$ > %q\n' "$DIR/$m.pid"
        printf ': >> %q; wc -l < %q >> %q\n' "$DIR/$m.out" "$DIR/$m.out" "$DIR/$m.starts"
        printf 'exec > >(tee -a %q) 2>&1\n' "$DIR/$m.out"
        if [ -n "$arg" ]; then
            printf 'exec stdbuf -oL %s%q %q %q\n' "$(vg_pre "$m")" "$TP/$b/bin/$b" "$cfg" "$arg"
        else
            printf 'exec stdbuf -oL %s%q %q\n' "$(vg_pre "$m")" "$TP/$b/bin/$b" "$cfg"
        fi
    } > "$f"
}

paso() { PASO=$((PASO + 1)); echo; echo "------------------------------------------------------------"; echo "Paso $PASO - $1"; }

esperar_puerto() { # ip puerto nombre
    local fin=$((SECONDS + T_MOD))
    echo "  esperando que levante el $3 en $1:$2..."
    until timeout 3 bash -c 'exec 9<> "/dev/tcp/$0/$1"' "$1" "$2" 2> /dev/null; do
        [ $SECONDS -ge "$fin" ] && die "el $3 no responde en $1:$2 despues de ${T_MOD}s (¿esta levantado en esa maquina? ¿IP correcta?)"
        sleep 1
    done
    echo "  listo: el $3 responde en $1:$2"
}

esperar_remoto() { # modulo que corre en otra maquina: espera que acepte conexiones
    local c ip pt
    case $1 in
        storage) c=$(cfg_modulo planificador) && ip=$(cfg_val "$c" IP_STORAGE) && pt=$(cfg_val "$c" PUERTO_STORAGE) ;;
        placa) c=$(cfg_modulo planificador) && ip=$(cfg_val "$c" IP_PLACA) && pt=$(cfg_val "$c" PUERTO_PLACA) ;;
        planificador) c=$(cfg_modulo core1) && ip=$(cfg_val "$c" IP_PLANIFICADOR) && pt=$(cfg_val "$c" PUERTO_PLANIFICADOR) ;;
        *) return 0 ;;
    esac
    [ -n "$ip" ] && [ -n "$pt" ] || die "no pude leer IP/puerto de $1 en $c"
    esperar_puerto "$ip" "$pt" "$(nombre_mod "$1")"
}

necesita_remoto() { # modulo de otra maquina -> 0 si un modulo de esta maquina se conecta a el (si no, no se lo prueba:
    local x            # cada prueba de conexion deja "cliente se desconecto antes del handshake" en su log)
    for x in ${LOCALES//,/ }; do
        case $1:$x in storage:planificador | placa:planificador | placa:core* | planificador:core*) return 0 ;; esac
    done
    return 1
}

esperar_modulo() { # modulo desde_linea
    local m=$1 desde=$2 n fin p out=$DIR/$1.out ini=$SECONDS
    n=$(nombre_mod "$m")
    fin=$((SECONDS + T_MOD))
    [ "$MODO" = manual ] && fin=$((SECONDS + T_MANUAL))
    echo "  esperando que levante: $n..."
    until [ "$(contar_log "$out" "$(listo_re "$m")" "$desde")" -ge 1 ]; do
        p=$(cat "$DIR/$m.pid" 2> /dev/null)
        if [[ $p =~ ^[0-9]+$ ]] && ! vivo "$p"; then
            echo "--- ultimas lineas de $out:" >&2
            tail -n 8 "$out" >&2
            [ "${VALGRIND:-0}" = 1 ] && tail -n 6 "$DIR"/valgrind_"$m".*.txt >&2 2> /dev/null
            die "el $n termino apenas arranco (¿puerto ocupado, config o dependencia caida?)"
        fi
        [ -z "$p" ] && [ "$MODO" = auto ] && [ $((SECONDS - ini)) -ge 10 ] && die "el $n no arranco (no hay $DIR/$m.pid); probá a mano: bash $DIR/bin/$m.sh"
        [ $SECONDS -ge "$fin" ] && die "el $n no levanto en el tiempo esperado; mirá $out"
        sleep "$POLL"
    done
    echo "  listo: $n levantado ($(limpio "$out" | grep -aE "$(listo_re "$m")" | tail -n 1 | cut -c1-110))"
}

levantar() { # modulo [arg]
    local m=$1 arg=${2:-} n desde ent=/dev/null
    n=$(nombre_mod "$m")
    if ! es_local "$m"; then
        paso "$n: corre en otra maquina"
        necesita_remoto "$m" && esperar_remoto "$m"
        return 0
    fi
    desde=$(lineas "$DIR/$m.out")
    rm -f "$DIR/$m.pid"
    case $m in core*) arg=${m#core} ;; esac
    lanzador "$m" "$arg"
    if [ "$MODO" = manual ]; then
        paso "$n: abrí una terminal NUEVA solo para este modulo"
        echo "  Pegá este comando en esa terminal (queda mostrando el log y recibe tu teclado):"
        echo
        echo "      bash $DIR/bin/$m.sh"
        echo
        echo "  (equivale a: cd $PRUEBAS && $TP/$(bin_de "$m")/bin/$(bin_de "$m") <config>${arg:+ $arg})"
    else
        echo "  levantando $n..."
        [ -p "$DIR/$m.in" ] && ent=$DIR/$m.in
        bash "$DIR/bin/$m.sh" < "$ent" > /dev/null 2>&1 &
    fi
    esperar_modulo "$m" "$desde"
}

esperar_muerte() { # pid
    local fin=$((SECONDS + T_MANUAL))
    while vivo "$1"; do
        [ $SECONDS -ge "$fin" ] && die "el proceso $1 sigue vivo despues de ${T_MANUAL}s"
        sleep 0.2
    done
}

detener() { # modulo [TERM|KILL]
    local m=$1 s=${2:-TERM} p n
    p=$(pid_de "$m") || return 0
    n=$(nombre_mod "$m")
    if [ "$MODO" = manual ]; then
        paso "cortar el $n"
        if [ "$s" = KILL ]; then
            echo "  En OTRA terminal pegá:   kill -9 $p"
        else
            echo "  En la terminal del $n apretá Ctrl+C (o en otra: kill $p)"
        fi
        esperar_muerte "$p"
        echo "  listo: el $n ya no esta corriendo"
    else
        _parar "$m" "$s"
        echo "  $n cortado ($s)"
    fi
}

reiniciar() { detener "$1"; levantar "$@"; }

matar_en() { # modulo archivo regex [n=1]: kill -9 apenas el log tiene la linea
    local m=$1 f=$2 re=$3 n=${4:-1} p
    p=$(pid_de "$m") || die "no encuentro el $(nombre_mod "$m") corriendo para hacerle kill -9"
    if [ "$MODO" = manual ]; then
        paso "kill -9 al $(nombre_mod "$m") en el momento justo"
        echo "  Mirá $(basename "$f") y, apenas aparezca (${n}a vez) esta linea:  $re"
        echo "  pegá en OTRA terminal:   kill -9 $p"
        esperar_muerte "$p"
    else
        echo "  esperando en $(basename "$f") ($n vez/veces): $re"
        POLL=0.01 esperar_log "$f" "$re" "$n" "$T_FIN" || { echo "  nunca aparecio en el log: $re"; return 1; }
        kill -9 "$p" 2> /dev/null
        wait "$p" 2> /dev/null
    fi
    evento "kill -9 al $(nombre_mod "$m") (pid $p) cuando aparecio: $re"
}

escribir() { # modulo texto [regex_efecto [n=1]]
    local m=$1 t=$2 re=${3:-} n=${4:-1} f=$DIR/$1.out desde
    desde=$(lineas "$f")
    if [ "$MODO" = manual ]; then
        paso "escribir en la consola del $(nombre_mod "$m")"
        echo "  En la terminal del $(nombre_mod "$m") escribí:   $t   (y Enter)"
    else
        printf '%s\n' "$t" >&"${FD[$m]}" || die "no puedo escribirle al $(nombre_mod "$m")"
        echo "  escrito en la consola del $(nombre_mod "$m"): $t"
    fi
    if [ -n "$re" ]; then
        esperar_log "$f" "$re" "$n" "$([ "$MODO" = manual ] && echo "$T_MANUAL" || echo "$T_MOD")" "$desde" \
            || die "despues de '$t' no aparecio en $(basename "$f"): $re"
    fi
}

esperar_jobs() { # n: espera N "finalizo su ejecucion" en planificador.out
    local n=$1 f=$DIR/planificador.out vistos=0 c fin=$((SECONDS + T_FIN))
    echo "  esperando que terminen los $n Jobs (no hay nada para hacer: se detecta solo)..."
    while [ "$vistos" -lt "$n" ]; do
        c=$(contar_log "$f" "finalizó su ejecución")
        if [ "$c" -gt "$vistos" ]; then
            limpio "$f" | grep -a "finalizó su ejecución" | sed -n "$((vistos + 1)),${c}p" \
                | sed -E 's/.*## \(([0-9]+)\) finalizó su ejecución con motivo de ([A-Z_]+).*/  termino el Job \1 (\2)/'
            vistos=$c
        fi
        [ "$vistos" -ge "$n" ] && break
        [ $SECONDS -ge "$fin" ] && { echo "  pasaron ${T_FIN}s y terminaron $vistos de $n Jobs"; return 1; }
        sleep 0.5
    done
}

# ---------- storage (04, 05, 06) ----------
#   ls_arranque K       ultimo LS impreso en el K-esimo arranque del Storage (filas de la tabla)
#   ls_ocupados K       "nombre(tamanio) ..." de las entradas ocupadas de ese LS
#   volumen             ruta del archivo del volumen (el que no es el journal en PATH_STORAGE)
#   revisar_volumen     lee superbloque, FAT y directorio del volumen; deja VOL_ERR (cantidad de problemas),
#                       VOL_RES (resumen) y VOL_MSG (problemas, uno por linea)
ls_arranque() {
    log_arranque storage "$1" | limpio | awk '/Idx +Estado/ { n++; c = 0; next } n && /^[0-9]+ +[0-9]+ / { t[++c] = $0 } END { for (i = 1; i <= c; i++) print t[i] }'
}

ls_ocupados() { ls_arranque "$1" | awk '$2 == 1 { printf "%s%s(%s)", s, $3, $4; s = " " }'; }

volumen() {
    local d f
    d=$(ruta_cfg storage PATH_STORAGE) || return 1
    for f in "$d"/*; do
        [ -f "$f" ] && [[ $(basename "$f") != journal* ]] && { echo "$f"; return 0; }
    done
    return 1
}

revisar_volumen() {
    local v mg tb nb nd fb di out
    VOL_ERR=1
    VOL_MSG=""
    v=$(volumen) || { VOL_RES="no encuentro el archivo del volumen en $(ruta_cfg storage PATH_STORAGE)"; return 1; }
    mg=$(head -c 11 "$v" 2> /dev/null)
    read -r tb nb nd < <(od -An -tu4 -v -j 11 -N 12 "$v")
    if [ "$mg" != FAT32_TRAIN ] || ! [[ $tb =~ ^[0-9]+$ && $nb =~ ^[0-9]+$ && $nd =~ ^[0-9]+$ ]] || [ "$tb" -eq 0 ]; then
        VOL_RES="superbloque invalido en $v (firma '$mg')"
        return 1
    fi
    fb=$(((nb * 4 + tb - 1) / tb))
    di=$((1 + fb))
    out=$(awk -v TB="$tb" -v NB="$nb" -v DI="$di" -v ND="$nd" '
        FNR == NR { fat[FNR - 1] = $1; next }
        { b[nby++] = $1 }
        END {
            DA = DI + ND; err = 0; msg = ""; res = ""; occ = 0
            for (k = 0; k < DA; k++) if (fat[k] != 268435454) { err++; msg = msg sprintf("la entrada FAT %d (bloque reservado) vale %d y deberia ser 0x0FFFFFFE\n", k, fat[k]) }
            ne = int(ND * TB / 32)
            for (e = 0; e < ne; e++) {
                o = e * 32; st = b[o]
                if (st == 0) continue
                if (st != 1) { err++; msg = msg sprintf("la entrada de directorio %d tiene estado %d\n", e, st); continue }
                name = ""; for (i = 1; i < 24 && b[o + i] != 0; i++) name = name sprintf("%c", b[o + i])
                size = b[o + 24] + b[o + 25] * 256 + b[o + 26] * 65536 + b[o + 27] * 16777216
                first = b[o + 28] + b[o + 29] * 256 + b[o + 30] * 65536 + b[o + 31] * 16777216
                if (name in vistos) { err++; msg = msg "nombre repetido en el directorio: " name "\n" }
                vistos[name] = 1
                c = 0; blk = first
                while (blk != 268435455 && c <= NB) {
                    if (blk < DA || blk >= NB) { err++; msg = msg sprintf("%s: su cadena pasa por el bloque %d, que no es de datos\n", name, blk); break }
                    if (blk in usado) { err++; msg = msg sprintf("%s: el bloque %d ya es de %s (o la cadena tiene un ciclo)\n", name, blk, usado[blk]); break }
                    usado[blk] = name; c++; blk = fat[blk] % 268435456
                }
                need = int((size + TB - 1) / TB)
                if (size > 0 && c != need) { err++; msg = msg sprintf("%s: %d bytes necesitan %d bloques y su cadena tiene %d\n", name, size, need, c) }
                occ++; res = res sprintf(" %s(%d bytes, %d bloques desde el %d)", name, size, c, first)
            }
            h = 0; lib = 0
            for (k = DA; k < NB; k++) { if (fat[k] == 0) lib++; else if (!(k in usado)) h++ }
            if (h) { err++; msg = msg sprintf("%d bloques de datos figuran ocupados en la FAT sin ser de ninguna cadena\n", h) }
            printf "%d|%d entradas ocupadas:%s; %d de %d bloques de datos libres\n%s", err, occ, res, lib, NB - DA, msg
        }' <(od -An -tu4 -v -j "$tb" -N $((nb * 4)) "$v" | tr -s ' ' '\n' | grep -v '^$') \
           <(od -An -tu1 -v -j $((di * tb)) -N $((nd * tb)) "$v" | tr -s ' ' '\n' | grep -v '^$'))
    VOL_ERR=${out%%|*}
    out=${out#*|}
    VOL_RES=${out%%$'\n'*}
    [[ $out == *$'\n'* ]] && VOL_MSG=${out#*$'\n'}
    [ "$VOL_ERR" -eq 0 ]
}
