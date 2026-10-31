#!/bin/bash

PIDS=()

cleanup() {
    echo ""
    echo "🧹 Bajando todos los módulos..."
    for pid in "${PIDS[@]}"; do
        kill -TERM "$pid" 2>/dev/null
    done
    wait 2>/dev/null
    echo "✅ Todo abajo."
}

trap cleanup EXIT INT TERM

levantar() {
    local titulo=$1
    local dir=$2
    shift 2
    gnome-terminal --title="$titulo" --wait -- bash -c "cd $dir && $*; exec bash" &
    PIDS+=($!)
}

levantar "Storage"      storage      "./bin/storage storage.config"
levantar "Placa"        placa        "./bin/placa placa_test.config"
sleep 2
levantar "Planificador" planificador "./bin/planificador config/planificador.config job_entrenamiento.txt"
sleep 2
levantar "Core"         core         "./bin/core core.config 1"

echo "🎉 Sistema levantado. Ctrl+C acá para bajar todo."
wait