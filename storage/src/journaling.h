#ifndef JOURNAL_H_
#define JOURNAL_H_

#include <stdint.h>
#include <stdbool.h>
#include <commons/log.h>

#include "filesystem.h"

#define JOURNAL_ARCHIVO "journal.txt"

typedef enum {
    MOD_DIR_OCUPAR,
    MOD_DIR_LIBERAR,
    MOD_FAT,
    MOD_WRITE
} t_tipo_mod;

typedef struct {
    t_tipo_mod tipo;
    uint32_t   indice;
    uint32_t   valor;
    uint32_t   tamanio;
    char       nombre[FS_NOMBRE_MAX];
    uint8_t*   contenido;
} t_modificacion;

typedef struct {
    uint32_t         id;
    char             nombre[FS_NOMBRE_MAX];
    t_modificacion*  mods;
    uint32_t         cant;
    uint32_t         capacidad;
    bool             commit;
    bool             applied;
    bool             valido;
} t_asiento;

int journal_abrir(t_config_storage config, t_log* logger, bool vaciar);
void journal_cerrar(void);

t_asiento* journal_asiento_nuevo(const char* checkpoint);
void       journal_agregar_dir_ocupar(t_asiento* a, uint32_t entrada, const char* nombre,
                                      uint32_t tamanio, uint32_t primer_bloque);
void       journal_agregar_dir_liberar(t_asiento* a, uint32_t entrada, const char* nombre);
void       journal_agregar_fat(t_asiento* a, uint32_t entrada, uint32_t valor);
uint8_t*   journal_agregar_write(t_asiento* a, uint32_t bloque);
void       journal_asiento_destruir(t_asiento* a);

int journal_registrar(t_asiento* a);

int journal_marcar_applied(t_asiento* a);

t_asiento** journal_leer_asientos(uint32_t* cantidad);
void        journal_liberar_asientos(t_asiento** asientos, uint32_t cantidad);

#endif
