#ifndef UTILS_CONTEXTO_H_
#define UTILS_CONTEXTO_H_

#include <stdint.h>
#include <utils/buffer.h>

/**
 * Contexto de ejecucion de un Job: copia de todos los registros del Core.
 * Lo guarda el Planificador por cada Job, se lo manda al Core al ponerlo a
 * ejecutar y el Core lo devuelve actualizado al liberarlo.
 */
typedef struct {
    uint32_t PC;
    uint32_t P0, P1, P2, P3, P4, P5;
    uint32_t AX, BX, CX, DX;
    uint32_t E1, E2, E3;
} t_contexto;

// 14 registros de 4 bytes
#define CONTEXTO_SIZE (14 * sizeof(uint32_t))

/**
 * Motivos por los que el Core devuelve un Job al Planificador
 * (campo "motivo" del paquete DEVOLVER_JOB / INTERRUPCION).
 * Se van a ir agregando (PAGE_FAULT, syscalls bloqueantes, etc.).
 */
typedef enum {
    MOTIVO_SYSCALL_EXIT = 0,
    MOTIVO_INTERRUPCION
} t_motivo_devolucion;

// Deja todos los registros en 0 (contexto inicial de un Job nuevo).
void contexto_inicializar(t_contexto* ctx);

// Escribe el contexto en el buffer (ocupa CONTEXTO_SIZE bytes).
void contexto_serializar(t_buffer* buffer, t_contexto* ctx);

// Lee un contexto desde el offset actual del buffer.
t_contexto contexto_deserializar(t_buffer* buffer);

#endif