#ifndef FILESYSTEM_H_
#define FILESYSTEM_H_

#include <stdint.h>
#include <commons/log.h>

/* ---- Constantes del formato FAT32_TRAIN ---------------------------------- */

#define FS_FIRMA            "FAT32_TRAIN"
#define FS_FIRMA_LEN        11
#define FS_NOMBRE_MAX       23              /* incluye el '\0' final */
#define FS_ARCHIVO_VOLUMEN  "volumen.dat"   /* se crea dentro de PATH_STORAGE */

#define FAT_LIBRE           0x00000000u
#define FAT_RESERVADO       0x0FFFFFFEu
#define FAT_FIN             0x0FFFFFFFu
#define FAT_MASCARA         0x0FFFFFFFu     /* solo los 28 bits menos significativos */

/* ---- Estructuras en disco ------------------------------------------------ */

/* Superbloque: ocupa el bloque 0 (23 bytes + padding con ceros) */
typedef struct __attribute__((packed)) {
    char     firma[FS_FIRMA_LEN];           /* "FAT32_TRAIN" sin '\0' */
    uint32_t tam_bloque;
    uint32_t cant_bloques;
    uint32_t bloques_directorio;
} t_superbloque;

/* Entrada de directorio: exactamente 32 bytes */
typedef struct __attribute__((packed)) {
    uint8_t  estado;                        /* 0 = libre, 1 = ocupada */
    char     nombre[FS_NOMBRE_MAX];         /* terminado en '\0' */
    uint32_t tamanio;                       /* en bytes */
    uint32_t primer_bloque;
} t_entrada_dir;

/* ---- Resultados de las operaciones --------------------------------------- */

typedef enum {
    FS_OK = 0,
    FS_ERR_NO_EXISTE,
    FS_ERR_SIN_ESPACIO,
    FS_ERR_DIR_LLENO,
    FS_ERR_NOMBRE_INVALIDO,
    FS_ERR_INTERNO
} t_resultado_fs;

/* ---- API ----------------------------------------------------------------- */

/* Crea y formatea el volumen si no existe; si existe, valida el superbloque.
 * Devuelve 0 si salió bien y -1 si hubo un error (ya logueado). */
int fs_inicializar(const char* path_storage, int cant_bloques, int tam_bloque,
                   int bloques_directorio, int retardo_acceso_bloque, t_log* logger);

void fs_destruir(void);

/* Guarda (crea o reemplaza) un Checkpoint. */
t_resultado_fs fs_guardar(const char* nombre, const void* datos, uint32_t tamanio);

/* Lee hasta 'limite' bytes de un Checkpoint. *datos se reserva con malloc y
 * lo libera quien llama. 'tamanio_total' puede ser NULL. */
t_resultado_fs fs_leer(const char* nombre, uint32_t limite, uint8_t** datos,
                       uint32_t* leidos, uint32_t* tamanio_total);

/* Carga el contenido completo de un Checkpoint (malloc, lo libera quien llama). */
t_resultado_fs fs_cargar(const char* nombre, uint8_t** datos, uint32_t* tamanio);

/* Elimina un Checkpoint y libera su cadena en la FAT. */
t_resultado_fs fs_eliminar(const char* nombre);

/* Comandos locales (imprimen por stdout en formato legible) */
void fs_mostrar_info(void);
void fs_listar(void);

const char* fs_mensaje_error(t_resultado_fs resultado);

#endif /* FILESYSTEM_H_ */
