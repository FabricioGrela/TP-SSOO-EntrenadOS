#!/bin/bash
cd "$(dirname "$0")/.." || exit 1

SALIDAS=$(mktemp -d)
PASARON=0
FALLARON=0
FALLIDAS=()

CHECKPOINT=$(grep "^CHECKPOINT=" tests/lib_pruebas.sh | cut -d= -f2)
echo "Corriendo todas las pruebas (CHECKPOINT=$CHECKPOINT)..."
echo ""

for prueba in tests/prueba_*.sh; do
    nombre=$(basename "$prueba" .sh)
    printf "  %-35s" "$nombre"

    if "$prueba" > "$SALIDAS/$nombre.txt" 2>&1; then
        if grep -q "se saltea" "$SALIDAS/$nombre.txt"; then
            echo "salteada"
        else
            echo "BIEN"
        fi
        PASARON=$((PASARON + 1))
    else
        echo "MAL"
        FALLARON=$((FALLARON + 1))
        FALLIDAS+=("$nombre")
    fi
done

echo ""
echo "Pasaron: $PASARON - Fallaron: $FALLARON"

for nombre in "${FALLIDAS[@]}"; do
    echo ""
    echo "===== $nombre ====="
    grep -E "MAL|^       " "$SALIDAS/$nombre.txt"
done

rm -rf "$SALIDAS"
[ "$FALLARON" -eq 0 ]
