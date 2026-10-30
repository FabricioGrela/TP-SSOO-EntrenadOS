#ifndef SERVICIOS_H
#define SERVICIOS_H

#include <stdint.h>
#include <stdbool.h>
#include <commons/collections/list.h>
#include <utils/mensajes.h>
#include "job.h"

typedef struct {
    t_job* job;
    char* archivo;
    uint32_t tamanio;
    t_list* tramos;
} t_pedido_servicio;

void servicios_init(int retardo_loader, char* directorio_datos, char* archivo_reportes);
bool servicios_es_syscall_de_servicio(t_syscall_id syscall);
t_pedido_servicio* servicios_leer_pedido(t_job* job, t_syscall_id syscall, t_buffer* buffer);
void servicios_solicitar(t_syscall_id syscall, t_pedido_servicio* pedido);
#endif