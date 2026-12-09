#include <stdlib.h>
#include "include/checkpoints.h"
#include "include/cola_servicio.h"
#include "include/colas.h"
#include "include/largo_plazo.h"
#include "include/placa.h"
#include "include/storage.h"
#include "include/tramos.h"

static t_cola_servicio* cola_checkpoints;

static bool guardar(t_pedido_checkpoint* pedido) {
    void* datos = malloc(pedido->tamanio > 0 ? pedido->tamanio : 1);
    bool ok = tramos_leer(pedido->job, pedido->tramos, pedido->cant_tramos, pedido->tamanio, datos)
           && storage_guardar_checkpoint(pedido->nombre, pedido->tamanio, datos);
    free(datos);
    return ok;
}

static bool cargar(t_pedido_checkpoint* pedido) {
    void* datos = malloc(pedido->tamanio > 0 ? pedido->tamanio : 1);
    bool ok = storage_cargar_checkpoint(pedido->nombre, pedido->tamanio, datos)
           && tramos_escribir(pedido->job, pedido->tramos, pedido->cant_tramos, pedido->tamanio, datos);
    free(datos);
    return ok;
}

static void pedido_destroy(t_pedido_checkpoint* pedido) {
    free(pedido->nombre);
    free(pedido->tramos);
    free(pedido);
}

static void atender_checkpoint(void* arg) {
    t_pedido_checkpoint* pedido = arg;
    t_job* job = pedido->job;
    bool ok;

    switch (pedido->syscall) {
        case SYSCALL_SAVE_CHECKPOINT:
            ok = guardar(pedido);
            break;
        case SYSCALL_LOAD_CHECKPOINT:
            ok = cargar(pedido);
            break;
        default:
            ok = storage_eliminar_checkpoint(pedido->nombre);
    }

    if (pedido->syscall != SYSCALL_DELETE_CHECKPOINT) {
        placa_deslockear_paginas(job->jid);
    }

    if (ok || pedido->syscall == SYSCALL_DELETE_CHECKPOINT) {
        job_cambiar_estado(job, READY);
    } else {
        largo_plazo_finalizar_job(job, "ERROR_STORAGE");
    }

    pedido_destroy(pedido);
}

void checkpoints_init(void) {
    cola_checkpoints = cola_servicio_crear(atender_checkpoint);
}

bool checkpoints_es_syscall_de_checkpoint(t_syscall_id syscall) {
    return syscall == SYSCALL_SAVE_CHECKPOINT
        || syscall == SYSCALL_LOAD_CHECKPOINT
        || syscall == SYSCALL_DELETE_CHECKPOINT;
}

t_pedido_checkpoint* checkpoints_leer_pedido(t_job* job, t_syscall_id syscall, t_buffer* buffer) {
    t_pedido_checkpoint* pedido = malloc(sizeof(t_pedido_checkpoint));
    pedido->job = job;
    pedido->syscall = syscall;

    if (syscall == SYSCALL_DELETE_CHECKPOINT) {
        pedido->nombre = leer_parametros_delete_checkpoint(buffer);
        pedido->tamanio = 0;
        pedido->tramos = NULL;
        pedido->cant_tramos = 0;
    } else {
        pedido->nombre = leer_parametros_checkpoint(buffer, &pedido->tamanio,
                                                    &pedido->tramos, &pedido->cant_tramos);
    }
    return pedido;
}

void checkpoints_solicitar(t_pedido_checkpoint* pedido) {
    job_cambiar_estado(pedido->job, BLOCKED);
    cola_servicio_encolar(cola_checkpoints, pedido);
}
