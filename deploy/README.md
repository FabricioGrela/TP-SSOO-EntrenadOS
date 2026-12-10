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

## Correr una prueba (una maquina)

```bash
./deploy/prueba.sh 01_fifo          levanta todo, hace la prueba sola y muestra BIEN/MAL
MANUAL=1 ./deploy/prueba.sh 01_fifo solo levanta todo, las acciones las hacen ustedes
./deploy/logs.sh planificador       log en vivo (Ctrl+C sale, el modulo sigue)
./deploy/escribir.sh storage LS     escribe en la consola de un modulo
./deploy/consola.sh planificador    muestra el log y lo que tipeas + Enter le llega al modulo
./deploy/parar.sh                   corta todo
./deploy/limpiar.sh                 corta todo y borra storage, offload, reportes y logs
```

Pruebas: 01_fifo 01_rr 01_hrrn 02_lru 02_clockm 03 04_checkpoints 04_fs_lleno 05_a 05_b 06

Con mas cores: `./deploy/prueba.sh 02_lru 4`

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

La primera vez en cada maquina, antes: `./deploy/limpiar.sh`

## Notas por prueba (modo manual o varias maquinas)

- 03: PERRO001, GATO0002 y LORO0003 se tipean solos cuando el labeler los pide, despues de que el loader atienda a otro job. Para tipearlos a mano: `MANUAL=1 ./deploy/prueba.sh 03`, despues `./deploy/consola.sh planificador` y escribir PERRO001 + Enter cuando lo pide
- 04: cuando el planificador muestra `motivo de ERROR_STORAGE`, en la maquina del storage: `./deploy/storage.sh reiniciar 04_checkpoints`. Segunda corrida: lo mismo con `04_fs_lleno`
- 05: en la maquina del storage, apenas se levanta todo: `./deploy/storage.sh matar 05_b` (o `05_a`). Despues `parar.sh planificador` y `parar.sh placa`. En la maquina del storage: `./deploy/storage.sh recuperar 05_b`. Despues `prueba.sh 05_b placa` y `prueba.sh 05_b planificador:verificar core1`
- 06: `prueba.sh 06 core3` con jobs en READY, `parar.sh core1` mientras ejecuta FORWARD o BACKWARD, `prueba.sh 06 core1`. Al final `escribir.sh placa INFO` y `escribir.sh storage LS`

Los logs de cada modulo quedan en `~/entrenados-pruebas/entregas_finales/runtime/<prueba>/<modulo>.out`
