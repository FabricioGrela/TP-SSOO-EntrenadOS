#ifndef JOURNAL_H_
#define JOURNAL_H_

#include <stdint.h>
#include <stdbool.h>
#include <commons/log.h>

#include "filesystem.h"     /* FS_NOMBRE_MAX */

#define JOURNAL_ARCHIVO "journal.txt"   /* se crea dentro de PATH_STORAGE */

/* ---- Asiento: todas las modificaciones que produce UNA operación ---------- */

typedef enum {
    MOD_DIR_OCUPAR,     /* una entrada del directorio pasa a quedar ocupada con estos datos */
    MOD_DIR_LIBERAR,    /* una entrada del directorio pasa a quedar libre */
    MOD_FAT,            /* una entrada de la FAT pasa a tener este valor */
    MOD_WRITE           /* un bloque de datos pasa a tener este contenido */
} t_tipo_mod;

typedef struct {
    t_tipo_mod tipo;
    uint32_t   indice;                  /* DIR: nro de entrada | FAT: nro de entrada | WRITE: nro de bloque */
    uint32_t   valor;                   /* DIR_OCUPAR: primer bloque | FAT: valor nuevo */
    uint32_t   tamanio;                 /* DIR_OCUPAR: tamaño del Checkpoint */
    char       nombre[FS_NOMBRE_MAX];   /* DIR_*: nombre del Checkpoint */
    uint8_t*   contenido;               /* WRITE: un bloque completo */
} t_modificacion;

typedef struct {
    uint32_t         id;
    char             nombre[FS_NOMBRE_MAX];  /* Checkpoint sobre el que opera (para los logs de bloques) */
    t_modificacion*  mods;
    uint32_t         cant;
    uint32_t         capacidad;
    bool             commit;
    bool             applied;
    bool             valido;                 /* false si al leerlo del archivo alguna línea estaba corrupta */
} t_asiento;

/* ---- Archivo del journal -------------------------------------------------- */

/* Abre el journal en modo agregado. Si 'vaciar' es true lo deja vacío (volumen recién formateado);
 * si no, descarta la última línea si quedó cortada por una caída. 0 = OK, -1 = error (ya logueado). */
int journal_abrir(t_config_storage config, t_log* logger, bool vaciar);
void journal_cerrar(void);

/* ---- Armado de un asiento ------------------------------------------------- */

t_asiento* journal_asiento_nuevo(const char* checkpoint);
void       journal_agregar_dir_ocupar(t_asiento* a, uint32_t entrada, const char* nombre,
                                      uint32_t tamanio, uint32_t primer_bloque);
void       journal_agregar_dir_liberar(t_asiento* a, uint32_t entrada, const char* nombre);
void       journal_agregar_fat(t_asiento* a, uint32_t entrada, uint32_t valor);
/* Agrega un OP_WRITE y devuelve el bloque (tam_bloque bytes, en ceros) para que el llamador lo complete */
uint8_t*   journal_agregar_write(t_asiento* a, uint32_t bloque);
void       journal_asiento_destruir(t_asiento* a);

/* ---- Procedimiento de uso ------------------------------------------------- */

/* Paso 1: escribe el asiento completo en el journal y le agrega la marca COMMIT (ambos a disco). */
int journal_registrar(t_asiento* a);

/* Paso 2: una vez aplicado el asiento en el filesystem, agrega la marca APPLIED. */
int journal_marcar_apliedd(t_asiento* a);

/* ---- Recuperación --------------------------------------------------------- */

/* Lee todos los asientos del journal, en orden cronológico. Deja el contador de ids listo para
 * seguir después del último. Se libera con journal_liberar_asientos(). */
t_asiento** journal_leer_asientos(uint32_t* cantidad);
void        journal_liberar_asientos(t_asiento** asientos, uint32_t cantidad);

#endif /* JOURNAL_H_ */