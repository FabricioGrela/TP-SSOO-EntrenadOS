# Deploy

## Instalar (en cada maquina)

```bash
git clone https://github.com/sisoputnfrba/so-deploy.git
cd so-deploy
./deploy.sh -p=planificador -p=placa -p=storage -p=core tp-2026-2c-sudoaprobar
cd tp-2026-2c-sudoaprobar
./deploy/preparar.sh
```

## IPs

```bash
./deploy/ips.sh <ip planificador> <ip placa> <ip storage>
./deploy/ips.sh 127.0.0.1 127.0.0.1 127.0.0.1
```

En varias maquinas, el mismo comando en todas.

## Correr una prueba

```bash
./deploy/levantar.sh 01_fifo
```

Borra el runtime de la prueba y los logs, y abre una terminal por modulo.

Varias maquinas, cada una lo suyo (en orden: storage, placa, planificador, cores):

```bash
./deploy/levantar.sh 06 storage placa
./deploy/levantar.sh 06 planificador
./deploy/levantar.sh 06 core1 core2
```

Pruebas: 01_fifo 01_rr 01_hrrn 02_lru 02_clockm 03 04_checkpoints 04_fs_lleno 05_a 05_b 06

## Un modulo suelto

```bash
./deploy/correr.sh 05_a storage
./deploy/correr.sh 05_a planificador verificar
./deploy/correr.sh 06 core 3
```

`correr.sh` no borra nada (reiniciar el storage conserva el volumen y el journal).

## Notas por prueba

- 03: el labeler pide el texto en la terminal del planificador: PERRO001, GATO0002, LORO0003
- 04: LS en el storage, Ctrl+C, `./deploy/correr.sh 04_checkpoints storage`, LS. Segunda corrida: `./deploy/levantar.sh 04_fs_lleno`
- 05: `pkill -9 -f bin/storage`, Ctrl+C al resto. `./deploy/correr.sh 05_a storage`, LS, CAT modelo 16, Ctrl+C y de nuevo. Despues placa, `./deploy/correr.sh 05_a planificador verificar` y core
- 06: `./deploy/correr.sh 06 core 3` para sumar un core. Al final INFO en la placa y LS en el storage
