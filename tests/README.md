# Pruebas d

Suite de pruebas automáticas del TP. Cada prueba levanta los módulos, corre un escenario y verifica en los logs que el sistema hizo lo que pide el enunciado.

## Cómo correrlas

Todas juntas, con un resumen al final:

```bash
./tests/correr_todas.sh
```

Una sola, con el detalle de cada verificación:

```bash
./tests/prueba_b2_rr.sh
```

Se pueden correr desde cualquier carpeta: cada prueba se mueve sola a la raíz del repo antes de empezar. Tardan entre 5 y 10 segundos cada una; todas juntas, alrededor de un minuto y medio.

**Antes de subir cualquier cambio a `main`, corran `correr_todas.sh`.** Si una prueba que antes pasaba empieza a fallar, el cambio rompió algo.

### Requisitos

Las pruebas usan los configs del repo como base. Tienen que tener:

| Archivo | Claves que usan las pruebas |
|---|---|
| `planificador/config/planificador.config` | Todas las de la tabla del enunciado. Las pruebas usan `ALGORITMO_PLANIFICACION=RR` y `RR_QUANTUM=300` como base. |
| `placa/placa.config` | `PATH_INSTRUCCIONES=./scripts/` y `RETARDO_MEMORIA=10` |
| `core/core.config` | IP y puerto del Planificador y de la Placa |

Cuando una prueba necesita otro algoritmo, otro grado de multiprogramación o varios Cores, genera **copias temporales** de los configs y las borra al terminar. Los configs del repo nunca se modifican.

## El check que se está verificando: `CHECKPOINT`

En `tests/lib_pruebas.sh` hay una variable:

```bash
CHECKPOINT=2
```

Es **acumulativa**: con `CHECKPOINT=3` se exige todo lo del check 1, 2 y 3. Lo que corresponde a checks posteriores se muestra como pendiente (⏳) y no cuenta como falla. Cuando el grupo arranque un check nuevo, se cambia esta línea y nada más.

Una prueba que es entera de un check posterior se saltea sola con `requiere_checkpoint <N>`.

## Las pruebas

| Prueba | Qué garantiza |
|---|---|
| A | Las instrucciones del Core, con números y con registros |
| B1 | FIFO |
| B2 | Round Robin y el respeto del quantum |
| B3 | El grado de multiprogramación |
| C1 | Varios Cores ejecutando en paralelo |
| C2 | Desconexión y reconexión de Cores |
| D | Los logs obligatorios del enunciado |
| E | Un error de la Placa con los módulos reales |
| Planificador aislado | El Planificador funcionando solo, sin los módulos de los demás |

### A — Instrucciones del Core (`prueba_a_instrucciones.sh`)

**Qué prueba:** que `SET`, `SUM`, `SUB`, `JNZ` y `NOOP` hagan lo que dice el enunciado, con un número y con el contenido de otro registro, en los 14 registros.

**Escenario:** un Job (`prueba_instrucciones.txt`), un Core.

**Cómo se verifica una cuenta sin ver los registros:** el Core no loguea el valor de los registros, pero sí cada instrucción que ejecuta. Cada verificación se arma para que, si la cuenta da bien, el registro quede en 0:

```
SET AX 10
SUM AX 5
SUB AX 15      ← si SUM anduvo bien, AX vale 0
JNZ AX 42      ← si no es 0, salta al bloque de error
```

Cada bloque de error ejecuta una instrucción **testigo** distinta (`SET DX 901`, `SET DX 902`...). Si todo anda, el script llega al final y ejecuta `SET DX 777`. La prueba exige el 777 y que no aparezca ningún testigo.

| Testigo | Qué falló |
|---|---|
| 901 | `SET` con número |
| 902 | `SET` con el valor de otro registro |
| 903 | `SUM` con número |
| 904 | `SUM` con registro (`SUM P0 BX`, el ejemplo del enunciado) |
| 905 | `SUB` con registro |
| 906 | Algún registro mal mapeado: un 7 pasa en cadena por P1, P2... hasta DX |
| 908 | Un `JNZ` que tenía que saltar y no saltó |

Si falla, la prueba imprime la traza completa del Core para ver dónde se desvió.

### B1 — FIFO (`prueba_b1_fifo.sh`)

**Qué prueba:** que con FIFO no haya desalojos y cada Job ejecute completo, en el orden en que llegó a READY.

**Escenario:** `ALGORITMO_PLANIFICACION=FIFO`, un Core, tres Jobs: un padre (`job_fifo_padre.txt`) que crea dos hijos con `INIT_JOB`. Hacen falta tres porque con dos cualquier orden parece correcto.

**Verifica:**
- Ningún "Desalojado por fin de quantum" y ninguna interrupción en el Core.
- Los hijos entran a READY en orden, y cada uno recién pasa a EXEC cuando terminó el anterior.
- Cada Job pasa por EXEC **una sola vez**, tanto en los logs de cambio de estado como en la estadística de transiciones READY → EXEC.

### B2 — Round Robin (`prueba_b2_rr.sh`)

**Qué prueba:** que los Jobs se alternen por quantum y que **cada ráfaga dure lo que dice `RR_QUANTUM`**, que es lo que el check 2 dice que se va a evaluar.

**Escenario:** RR con quantum de 300 ms, un Core, dos Jobs: un padre (`job_padre.txt`) que crea un hijo (`job_loop.txt`), cada uno con un loop de 40 vueltas.

**Verifica:**
- Los dos Jobs son desalojados y el Core recibe las interrupciones.
- `INIT_JOB` se ejecuta **una sola vez**, aunque el padre vuelva al Core varias veces.
- Cada Job hace exactamente 40 `SUB`: el contexto sobrevive a cada desalojo.
- **Mide cada ráfaga desalojada** en el log: desde que el Job entra a EXEC hasta que es desalojado. Ninguna puede durar menos que el quantum (sería un desalojo antes de tiempo) ni más que el quantum + 100 ms (sería un desalojo tardío). El margen es lo que tarda el Core en terminar la instrucción en curso.

### B3 — Grado de multiprogramación (`prueba_b3_multiprogramacion.sh`)

**Qué prueba:** que un Job nuevo espere en NEW hasta que haya lugar en la Placa.

**Escenario:** `GRADO_MULTIPROGRAMACION=1`, el mismo padre e hijo de B2.

**Verifica en tres lugares, porque cada uno prueba una parte distinta:**
- **Planificador:** el hijo pasa a READY recién después de que el padre terminó. Prueba el semáforo de multiprogramación.
- **Placa:** el hijo se crea en la Placa recién después de que se finalizó el padre. Prueba que un Job en NEW no existe en la Placa.
- **Estadísticas:** el tiempo en NEW del hijo es de varios cientos de milisegundos.

**Algo que se ve en esta prueba:** mientras el hijo espera en NEW, el padre está solo y aun así es desalojado por quantum, y vuelve a EXEC en el mismo milisegundo. Es Round Robin puro: al vencer el quantum, el Job siempre vuelve a READY, aunque nadie más esté esperando.

### C1 — Varios Cores en paralelo (`prueba_c1_concurrencia.sh`)

**Qué prueba:** que varios Cores ejecuten Jobs al mismo tiempo, y que un Job pueda continuar en otro Core sin perder su contexto.

**Escenario:** dos Cores, tres Jobs (`job_tres_padre.txt` crea dos hijos). Tiene que haber **más Jobs que Cores**: con dos y dos, un Job desalojado lo vuelve a tomar el mismo Core que lo soltó, porque es el único libre, y no hay migración.

**Verifica:**
- El Planificador registra las dos conexiones, y los dos Cores ejecutan.
- Dos Jobs en EXEC a la vez: el Job 1 entra a EXEC antes de que el 0 salga.
- **Hubo migración:** al menos un Job aparece en los logs de los dos Cores. Si ninguno migró, la prueba falla, porque sin migración la verificación siguiente no demostraría nada.
- Sumando los logs de los dos Cores, cada Job hace exactamente 40 `SUB`.

### C2 — Desconexión y reconexión de Cores (`prueba_c2_desconexion.sh`)

**Qué prueba:** lo que dice el enunciado: "a lo largo de la ejecución se podrán desconectar y conectar nuevos Cores".

**Escenario:** dos Jobs largos (`job_largo_padre.txt` y `job_largo.txt`, 150 vueltas cada uno) y dos Cores. Al segundo se mata el Core 2 con `kill -9`, sin aviso. Medio segundo después se conecta un Core 3.

**Verifica:**
- El Planificador detecta la desconexión.
- **El Job del Core caído vuelve a READY.** Cada pasaje de EXEC a READY ocurre por un desalojo o por una desconexión, así que tiene que haber **exactamente uno más** que la cantidad de desalojos. Esa diferencia es el Job rescatado.
- El Planificador acepta al Core 3 y le da trabajo.
- Los dos Jobs terminan.
- La Placa loguea la desconexión sin `##`.

**Por qué no se cuentan los `SUB`:** el contexto se guarda recién cuando el Core devuelve el Job. Lo que el Core 2 ejecutó desde su último dispatch se pierde con él, y el Job retoma desde la foto anterior y repite esas instrucciones. Van a aparecer más de 150 `SUB` para ese Job, y es correcto.

**Limitación:** si el `kill -9` cae justo cuando el Core 2 acaba de devolver un Job y todavía no recibió otro, no hay nada que rescatar y la diferencia da 0. Es muy improbable; si falla solo esa verificación, conviene volver a correr la prueba antes de buscar un bug.

### D — Logs obligatorios (`prueba_d_logs.sh`)

**Qué prueba:** los **37 logs obligatorios** del enunciado, en los cuatro módulos (13 del Planificador, 6 del Core, 8 de la Placa y 10 del Storage), más las siete estadísticas del Fin de Job.

**Escenario:** el padre e hijo de B2, con un Core. Genera todos los logs del check 2.

**Verifica tres cosas:**
1. **Que cada log aparezca con el formato exacto,** con una expresión regular que exige la línea completa hasta el final. Un espacio de más o un punto de menos también falla.
2. **Las estadísticas del Fin de Job, una por una.**
3. **Que no haya ningún log con `##` que no esté en el enunciado.** El ayudante filtra por `##` para corregir, y un `##` de más es ruido en la corrección.

Cada log está asociado al check donde el enunciado lo pide:

| Check | Logs |
|---|---|
| 1 | Conexión recibida, en los módulos servidores |
| 2 | Planificador: creación de Job, syscall, cambio de estado, desalojo, fin de Job. Core: conexión, fetch, interrupción, instrucción ejecutada. Placa: creación de Job, obtener instrucción |
| 3 | Memoria y servicios: Page Fault y lectura/escritura en el Core; los cinco de memoria de la Placa; servicios, Labeler, Logger, acceso a memoria y deslockeo en el Planificador; la estadística de memoria máxima |
| 4 | Todo el Storage salvo la conexión |
| 5 | Estimación de HRRN (no figura en ningún check; queda para la entrega final) |

Los formatos están copiados tal cual del enunciado, incluso donde parecen raros (`Eliminacion` y `Modificacion` sin tilde, `Dir. Física` abreviado en la Placa): el ayudante busca el texto exacto.

**Para el check 3:** además de pasar `CHECKPOINT=3`, hay que sumarle a esta prueba un escenario que use memoria (el "mini entrenamiento" del check 3). Sin eso, los logs de memoria van a fallar porque nada los dispara.

**Supuestos de formato:** el enunciado no define el tipo de algunos valores. Se asumió que `<ID_ASIENTO>` es numérico, que `<NOMBRE_SERVICIO>` son letras, y que la prioridad y estimación de HRRN pueden tener decimales. Si un log de esos checks aparece como faltante estando bien, revisar primero el supuesto. La estadística de memoria del check 3 tiene que salir como `Memoria máxima: <N> bytes`.

### E — Error de la Placa con módulos reales (`prueba_e_error_placa.sh`)

**Qué prueba:** que un `INIT_JOB` de un archivo inexistente termine bien, con la Placa y el Core reales.

**Escenario:** `job_error.txt` hace `INIT_JOB no_existe.txt` y después un loop corto.

**Verifica:**
- La Placa real no puede crear el Job 1.
- El Job 1 termina con `ERROR_PLACA` **sin pasar nunca por READY**.
- A la Placa no se le pide finalizar el Job 1: nunca lo tuvo.
- El Job 0 no se entera: ejecuta su loop completo y termina normal.

### Planificador aislado (`prueba_planificador_aislado.sh`)

**Qué prueba:** el Planificador solo, con un Core y una Placa **de prueba** en lugar de los reales.

**Para qué sirve:** si una prueba con los módulos reales falla y esta pasa, el problema no está en el Planificador.

**Los módulos de prueba** (`tests/core_prueba.c` y `tests/placa_prueba.c`) se hacen pasar por los reales: hablan el mismo protocolo, pero sin lógica propia. El Core de prueba ejecuta "instrucciones" simuladas de 100 ms, respeta interrupciones y hace que el Job 0 pida dos `INIT_JOB`. La Placa de prueba crea y finaliza Jobs, y rechaza a propósito el archivo `inexistente` para probar el camino de error. También sirven de referencia: muestran cómo se manda y se recibe cada mensaje de `mensajes.h`.

## Scripts de pseudocódigo

Están en `placa/scripts/`, que es el `PATH_INSTRUCCIONES` de la Placa.

| Script | Lo usa | Qué hace |
|---|---|---|
| `prueba_instrucciones.txt` | A | Verificaciones de instrucciones con testigos de error |
| `job_padre.txt` | B2, B3, D | Crea `job_loop.txt` y da 40 vueltas a un loop |
| `job_loop.txt` | B2, B3, C1, D, B1 | Loop de 40 vueltas |
| `job_fifo_padre.txt` | B1 | Crea dos `job_loop.txt` y da 10 vueltas |
| `job_tres_padre.txt` | C1 | Crea dos `job_loop.txt` y da 40 vueltas |
| `job_largo_padre.txt` | C2 | Crea `job_largo.txt` y da 150 vueltas |
| `job_largo.txt` | C2 | Loop de 150 vueltas |
| `job_error.txt` | E | `INIT_JOB` de un archivo inexistente, y un loop de 5 vueltas |
| `job_prueba.txt` | — | El script de prueba original de la Placa |

## `lib_pruebas.sh`: las funciones comunes

Todas las pruebas lo incluyen con `source tests/lib_pruebas.sh`.

| Función | Para qué |
|---|---|
| `compilar_todo` | Compila los cinco módulos |
| `limpiar_logs` | Borra los logs de la corrida anterior (`log_create` agrega al archivo, no lo pisa) |
| `levantar_base <config> <job>` | Levanta Storage, Placa y Planificador, en ese orden |
| `levantar_core <id> <config>` | Levanta un Core. Su log es `core/core_<id>.log` |
| `levantar <carpeta> <comando>` | Levanta cualquier proceso. Deja su PID en `ULTIMO_PID` |
| `crear_config_planificador CLAVE=VALOR ...` | Copia temporal del config con las claves cambiadas |
| `crear_config_core <id>` | Copia temporal del config del Core, con el identificador en el nombre |
| `verificar <log> <texto>` | El texto tiene que aparecer |
| `verificar_ausente <log> <texto>` | El texto no tiene que aparecer |
| `verificar_cantidad <log> <texto> <N>` | Tiene que aparecer exactamente N veces |
| `verificar_orden <log> <a> <b>` | La primera aparición de `a` tiene que estar antes que la de `b` |
| `requiere_checkpoint <N>` | Saltea la prueba si es de un check posterior |
| `resumen` | Imprime el resultado y sale con 0 o 1 |

Al terminar, cada prueba mata todos los procesos que levantó y borra sus configs temporales, aunque se corte en el medio.

## Cómo agregar una prueba

Crear `tests/prueba_<letra>_<nombre>.sh` con esta estructura. La letra define el orden en que la corre `correr_todas.sh`.

```bash
#!/bin/bash
cd "$(dirname "$0")/.." || exit 1
# Prueba X: qué prueba, en una línea.
source tests/lib_pruebas.sh

requiere_checkpoint 3     # solo si es de un check posterior al 2

compilar_todo
limpiar_logs

CONFIG=$(crear_config_planificador "ALGORITMO_PLANIFICACION=FIFO")   # si hace falta

levantar_base "$CONFIG" "mi_script.txt"
levantar_core 1 "$(crear_config_core 1)"
sleep 3

verificar "$LOG_PLANIF" "## (0) finalizó su ejecución con motivo de EXIT"

resumen
```

Y darle permiso de ejecución: `chmod +x tests/prueba_<letra>_<nombre>.sh`.

## Limitaciones conocidas

- **Las pruebas dependen de tiempos.** Cada una espera unos segundos a que los Jobs terminen. En una máquina mucho más lenta, una prueba podría verificar antes de que todo termine. Si pasa, subir los `sleep`.
- **C2 tiene una ventana muy chica de falso negativo**, explicada en su sección.
- **D necesita escenarios nuevos** para exigir los logs de los checks 3 y 4.