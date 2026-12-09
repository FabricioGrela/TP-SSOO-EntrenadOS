#ifndef CORE_CICLO_H_
#define CORE_CICLO_H_

#include <stdint.h>
#include <stdbool.h>
#include <commons/log.h>
#include <utils/contexto.h>

typedef struct {
    int fd_planificador;
    int fd_placa;
    t_log* logger;
    uint32_t tam_pagina;
    bool hay_locks;
} t_core;

int ejecutar_job(t_core* core, uint32_t jid, t_contexto* ctx);

#endif
