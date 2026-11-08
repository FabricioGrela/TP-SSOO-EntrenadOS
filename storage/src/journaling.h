#ifndef JOURNAL_H_
#define JOURNAL_H_

#include <stdint.h>
#include "filesystem.h"

typedef enum {
    JOURNAL_OP_DIR,
    JOURNAL_OP_FAT,
    JOURNAL_OP_WRITE
} t_tipo_operacion;

typedef struct {
    t_tipo_operacion tipo;

    union {
        struct {
            uint32_t indice;
            t_entrada_dir entrada;
        } dir;

        struct {
            uint32_t bloque;
            uint32_t valor;
        } fat;

        struct {
            uint32_t bloque;
            uint8_t* contenido;
            uint32_t tamanio;
        } write;
    } datos;

} t_operacion_journal;

typedef struct {
    uint64_t id;
    t_operacion_journal* operaciones;
    uint32_t cantidad_operaciones;
} t_asiento;

int journal_inicializar(const char* path_storage);
int journal_registrar(t_asiento* asiento);
int journal_commit(uint64_t id);
int journal_applied(uint64_t id);
void journal_destruir(void);

#endif