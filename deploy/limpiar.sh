#!/bin/bash
cd "$(dirname "$0")/.." || exit 1
PRUEBAS=${PRUEBAS:-~/entrenados-pruebas/entregas_finales}

./deploy/parar.sh > /dev/null
rm -rf $PRUEBAS/runtime/* $PRUEBAS/*.log
echo "todo cortado y borrado: storage, offload, reportes y logs"
