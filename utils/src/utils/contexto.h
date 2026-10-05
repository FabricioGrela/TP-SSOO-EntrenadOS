#ifndef CONTEXTO_H
#define CONTEXTO_H

#include "buffer.h"
#include <stdint.h>

#define CONTEXTO_SIZE (14 * sizeof(uint32_t))

typedef struct {
    uint32_t PC;
    uint32_t P0;
    uint32_t P1;
    uint32_t P2;
    uint32_t P3;
    uint32_t P4;
    uint32_t P5;
    uint32_t AX;
    uint32_t BX;
    uint32_t CX;
    uint32_t DX;
    uint32_t E1;
    uint32_t E2;
    uint32_t E3;
} t_contexto;


void buffer_add_contexto(t_buffer* buffer, t_contexto* ctx);
t_contexto buffer_read_contexto(t_buffer* buffer);




#endif