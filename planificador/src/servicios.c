#include <stdlib.h>
#include <unistd.h>
#include <commons/log.h>
#include "include/servicios.h"
#include "include/cola_servicio.h"
#include "include/colas.h"
#include "include/largo_plazo.h"
#include "include/placa.h"

extern t_log* logger;

typedef bool (*t_operacion)(t_pedido_servicio* pedido);

typedef struct {
    char* nombre;
    t_operacion operacion;
    t_cola_servicio* cola;
} t_servicio;

typedef struct {
    t_servicio* servicio;
    t_pedido_servicio* pedido;
} t_trabajo;

static t_servicio servicio_loader;
static t_servicio servicio_labeler;
static t_servicio servicio_logger;
static int retardo_loader_ms;

static bool ejecutar_loader(t_pedido_servicio* pedido) {
    usleep(retardo_loader_ms * 1000);
    return true;
}

static bool ejecutar_labeler(t_pedido_servicio* pedido) {
    return true;
}

static bool ejecutar_logger(t_pedido_servicio* pedido) {
    return true;
}

static void pedido_destroy(t_pedido_servicio* pedido) {
    free(pedido->archivo);
    list_destroy_and_destroy_elements(pedido->tramos, free);
    free(pedido);
}

static void atender_servicio(void* arg) {
    t_trabajo* trabajo = arg;
    t_servicio* servicio = trabajo->servicio;
    t_pedido_servicio* pedido = trabajo->pedido;
    t_job* job = pedido->job;

    log_info(logger, "## (%u) inicia %s", job->jid, servicio->nombre);

    bool ok = servicio->operacion(pedido);
    placa_deslockear_paginas(job->jid);

    if (ok) {
        log_info(logger, "## (%u) finalizó %s y pasa a READY", job->jid, servicio->nombre);
        job_cambiar_estado(job, READY);
    } else {
        largo_plazo_finalizar_job(job, "ERROR_SERVICIO");
    }

    pedido_destroy(pedido);
    free(trabajo);
}

static void servicio_crear(t_servicio* servicio, char* nombre, t_operacion operacion) {
    servicio->nombre = nombre;
    servicio->operacion = operacion;
    servicio->cola = cola_servicio_crear(atender_servicio);
}

void servicios_init(int retardo_loader) {
    retardo_loader_ms = retardo_loader;
    servicio_crear(&servicio_loader,  "Loader",  ejecutar_loader);
    servicio_crear(&servicio_labeler, "Labeler", ejecutar_labeler);
    servicio_crear(&servicio_logger,  "Logger",  ejecutar_logger);
}

bool servicios_es_syscall_de_servicio(t_syscall_id syscall) {
    return syscall == SYSCALL_LOAD_BATCH || syscall == SYSCALL_LABEL || syscall == SYSCALL_REPORT;
}

static t_servicio* servicio_de(t_syscall_id syscall) {
    switch (syscall) {
        case SYSCALL_LOAD_BATCH: return &servicio_loader;
        case SYSCALL_LABEL:      return &servicio_labeler;
        default:                 return &servicio_logger;
    }
}

t_pedido_servicio* servicios_leer_pedido(t_job* job, t_syscall_id syscall, t_buffer* buffer) {
    t_pedido_servicio* pedido = malloc(sizeof(t_pedido_servicio));
    pedido->job = job;
    pedido->archivo = NULL;

    if (syscall == SYSCALL_LOAD_BATCH) {
        pedido->archivo = leer_parametros_load_batch(buffer, &pedido->tamanio, &pedido->tramos);
    } else {
        leer_parametros_memoria(buffer, &pedido->tamanio, &pedido->tramos);
    }
    return pedido;
}

void servicios_solicitar(t_syscall_id syscall, t_pedido_servicio* pedido) {
    job_cambiar_estado(pedido->job, BLOCKED);

    t_trabajo* trabajo = malloc(sizeof(t_trabajo));
    trabajo->servicio = servicio_de(syscall);
    trabajo->pedido = pedido;
    cola_servicio_encolar(trabajo->servicio->cola, trabajo);
}