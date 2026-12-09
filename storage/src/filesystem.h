#ifndef FILESYSTEM_H_
#define FILESYSTEM_H_

#include <stdint.h>
#include <commons/log.h>
#include "config_storage.h"

#define FS_FIRMA            "FAT32_TRAIN"
#define FS_FIRMA_LEN        11
#define FS_NOMBRE_MAX       23
#define FS_ARCHIVO_VOLUMEN  "volumen.dat"

#define FAT_LIBRE           0x00000000u
#define FAT_RESERVADO       0x0FFFFFFEu
#define FAT_FIN             0x0FFFFFFFu
#define FAT_MASCARA         0x0FFFFFFFu

typedef struct __attribute__((packed)) {
    char     firma[FS_FIRMA_LEN];
    uint32_t tam_bloque;
    uint32_t cant_bloques;
    uint32_t bloques_directorio;
} t_superbloque;

typedef struct __attribute__((packed)) {
    uint8_t  estado;
    char     nombre[FS_NOMBRE_MAX];
    uint32_t tamanio;
    uint32_t primer_bloque;
} t_entrada_dir;

typedef enum {
    FS_OK = 0,
    FS_ERR_NO_EXISTE,
    FS_ERR_SIN_ESPACIO,
    FS_ERR_DIR_LLENO,
    FS_ERR_NOMBRE_INVALIDO,
    FS_ERR_INTERNO
} t_resultado_fs;

int fs_inicializar(t_config_storage storageConfig, t_log* logger);

void fs_destruir(void);

t_resultado_fs fs_guardar(const char* nombre, const void* datos, uint32_t tamanio);

t_resultado_fs fs_leer(const char* nombre, uint32_t limite, uint8_t** datos,
                       uint32_t* leidos, uint32_t* tamanio_total);

t_resultado_fs fs_cargar(const char* nombre, uint8_t** datos, uint32_t* tamanio);

t_resultado_fs fs_eliminar(const char* nombre);

void fs_mostrar_info(void);
void fs_listar(void);

const char* fs_mensaje_error(t_resultado_fs resultado);

#endif
