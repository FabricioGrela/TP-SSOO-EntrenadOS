#include "include/comunicacion.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <utils/conexion.h>
#include <utils/paquete.h>
#include <utils/mensajes.h>
#include "include/cores.h"
#include "include/colas.h"
#include "include/largo_plazo.h"
#include "include/page_fault.h"

void manejar_core(t_args_cliente* args);

void *router_de_clientes(void *arg) {
    t_args_cliente *args = (t_args_cliente *)arg;
    int socket = args->socket_cliente;

    t_paquete* handshake = recibir_paquete(socket);

    if (handshake == NULL) {
        log_error(args->logger, "El cliente se desconectó antes del handshake");
        close(socket);
        free(args);
        return NULL;
    }

    op_code codigo = handshake->codigo_operacion;
    paquete_destroy(handshake);

    switch (codigo) {
        case HANDSHAKE_CORE:
            manejar_core(args);
            break;
        default:
            log_error(args->logger, "Cliente desconocido (Opcode: %d)", codigo);
            close(socket);
            free(args);
    }
    return NULL;
}

static void atender_init_job(t_core* core, t_job* job, t_paquete* paquete, t_log* logger) {
    uint32_t jid;
    char* nombre_archivo = leer_init_job(paquete, &jid);

    if (jid != job->jid) {
        log_warning(logger, "INIT_JOB con JID %u, pero el Core ejecuta el JID %u", jid, job->jid);
    }

    log_info(logger, "## (%u) - Solicitó syscall: INIT_JOB", job->jid);
    job->cant_syscalls++;

    t_job* nuevo = job_create(nombre_archivo);
    free(nombre_archivo);
    colas_agregar_nuevo(nuevo);

    pthread_mutex_lock(&core->mutex_envio);
    enviar_respuesta_syscall(core->fd);
    pthread_mutex_unlock(&core->mutex_envio);
}

static t_paquete* esperar_devolucion(t_core* core, t_job* job, t_log* logger) {
    while (1) {
        t_paquete* paquete = recibir_paquete(core->fd);
        if (paquete == NULL) return NULL;

        switch (paquete->codigo_operacion) {
            case DEVOLVER_JOB:
                return paquete;
            case INIT_JOB:
                atender_init_job(core, job, paquete, logger);
                break;
            default:
                log_warning(logger, "Mensaje inesperado del Core - Opcode: %d",
                            paquete->codigo_operacion);
        }
        paquete_destroy(paquete);
    }
}

void manejar_core(t_args_cliente* args) {
    int socket = args->socket_cliente;

    log_info(args->logger, "## Módulo: CORE");
    t_paquete* ok = paquete_create(HANDSHAKE_OK);
    enviar_paquete(ok, socket);
    paquete_destroy(ok);

    t_core* core = core_registrar(socket);

    while (1) {
        sem_wait(&core->sem_job_asignado);
        t_job* job = core->job_actual;
        uint32_t generacion = core->generacion;

        pthread_mutex_lock(&core->mutex_envio);
        enviar_dispatch(socket, job->jid, &job->contexto);
        pthread_mutex_unlock(&core->mutex_envio);
        core_lanzar_quantum(job->jid, generacion);

        t_paquete* paquete = esperar_devolucion(core, job, args->logger);
        if (paquete == NULL) {
            log_warning(args->logger, "Core desconectado (FD: %d)", socket);
            break;
        }

        t_devolucion dev = leer_devolucion(paquete);
        paquete_destroy(paquete);

        job->contexto = dev.contexto;
        core_liberar(core);

        switch (dev.motivo) {
            case MOTIVO_INTERRUPCION:
                log_info(args->logger, "## (%u) - Desalojado por fin de quantum", job->jid);
                job_cambiar_estado(job, READY);
                break;

            case MOTIVO_PAGE_FAULT:
                page_fault_registrar(job, dev.nro_pagina);
                break;

            case MOTIVO_SYSCALL:
                job->cant_syscalls++;
                switch (dev.syscall) {
                    case SYSCALL_EXIT:
                        log_info(args->logger, "## (%u) - Solicitó syscall: EXIT", job->jid);
                        largo_plazo_finalizar_job(job, "EXIT");
                        break;
                    default:
                        log_warning(args->logger, "Syscall desconocida: %d", dev.syscall);
                }
                break;

            default:
                log_warning(args->logger, "Motivo de devolución desconocido: %d", dev.motivo);
        }
    }

    core_desconectar(core);
    free(args);
}