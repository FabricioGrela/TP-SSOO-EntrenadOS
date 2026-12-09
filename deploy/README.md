# Deploy

## Instalar (en cada maquina)

```bash
git clone https://github.com/sisoputnfrba/so-deploy.git
cd so-deploy
./deploy.sh -p=planificador -p=placa -p=storage -p=core tp-2026-2c-sudoaprobar
cd tp-2026-2c-sudoaprobar
./deploy/preparar.sh
./deploy/ips.sh <ip planificador> <ip placa> <ip storage>
```

Todo en una maquina: `./deploy/ips.sh 127.0.0.1 127.0.0.1 127.0.0.1`

## Correr una prueba

```bash
./deploy/prueba.sh 01_fifo          limpia y levanta todo en segundo plano
./deploy/logs.sh planificador       log en vivo (Ctrl+C sale, el modulo sigue)
./deploy/escribir.sh storage LS     escribe en la consola de un modulo
./deploy/parar.sh                   corta todo
```

Pruebas: 01_fifo 01_rr 01_hrrn 02_lru 02_clockm 03 04_checkpoints 04_fs_lleno 05_a 05_b 06

Modulos: storage placa planificador core1 core2 core3 ...

`prueba.sh <prueba> <modulos>` levanta solo esos modulos y no borra nada.
`parar.sh <modulo>` corta uno, `parar.sh <modulo> -9` lo mata con kill -9.

## Varias maquinas

Mismo `ips.sh` en todas. Cada una levanta lo suyo, en orden:

```bash
./deploy/prueba.sh 06 storage placa
./deploy/prueba.sh 06 planificador
./deploy/prueba.sh 06 core1 core2
```

La primera vez en cada maquina, antes: `./deploy/correr.sh 06 limpiar`

## Notas por prueba

- 03: `./deploy/escribir.sh planificador PERRO001` (despues GATO0002 y LORO0003), cuando el labeler lo pide y despues de que el loader atienda a otro job
- 04: `escribir.sh storage LS`, `parar.sh storage`, `prueba.sh 04_checkpoints storage`, `escribir.sh storage LS`. Segunda corrida: `prueba.sh 04_fs_lleno`
- 05: `parar.sh storage -9` en el momento que pide el documento. `parar.sh planificador`, `parar.sh placa`. `prueba.sh 05_a storage`, `escribir.sh storage LS`, `escribir.sh storage "CAT modelo 16"`, `parar.sh storage` y de nuevo. Despues `prueba.sh 05_a placa planificador:verificar core1`
- 06: `prueba.sh 06 core3` con jobs en READY, `parar.sh core1` mientras ejecuta FORWARD o BACKWARD, `prueba.sh 06 core1`. Al final `escribir.sh placa INFO` y `escribir.sh storage LS`

Los logs de cada modulo quedan en `~/entrenados-pruebas/entregas_finales/runtime/<prueba>/<modulo>.out`
