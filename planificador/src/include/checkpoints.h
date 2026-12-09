#ifndef CHECKPOINTS_H
#define CHECKPOINTS_H

#include <stdint.h>
#include <stdbool.h>
#include <utils/mensajes.h>
#include "job.h"

typedef struct {
    t_job* job;
    t_syscall_id syscall;
    char* nombre;
    uint32_t tamanio;
    t_tramo* tramos;
    uint32_t cant_tramos;
} t_pedido_checkpoint;

void checkpoints_init(void);
bool checkpoints_es_syscall_de_checkpoint(t_syscall_id syscall);
t_pedido_checkpoint* checkpoints_leer_pedido(t_job* job, t_syscall_id syscall, t_buffer* buffer);
void checkpoints_solicitar(t_pedido_checkpoint* pedido);

#endif
