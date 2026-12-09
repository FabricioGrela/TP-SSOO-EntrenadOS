#ifndef UTILS_CONTEXTO_H_
#define UTILS_CONTEXTO_H_

#include <stdint.h>
#include <utils/buffer.h>

typedef struct {
    uint32_t PC;
    uint32_t P0, P1, P2, P3, P4, P5;
    uint32_t AX, BX, CX, DX;
    uint32_t E1, E2, E3;
} t_contexto;

#define CONTEXTO_SIZE (14 * sizeof(uint32_t))

void contexto_inicializar(t_contexto* ctx);

void contexto_serializar(t_buffer* buffer, t_contexto* ctx);

t_contexto contexto_deserializar(t_buffer* buffer);

#endif
