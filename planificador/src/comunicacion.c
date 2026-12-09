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
#include "include/placa.h"
#include "include/servicios.h"
#include "include/checkpoints.h"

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

static char* nombre_syscall(t_syscall_id syscall) {
    switch (syscall) {
        case SYSCALL_EXIT:              return "EXIT";
        case SYSCALL_LOAD_BATCH:        return "LOAD_BATCH";
        case SYSCALL_LABEL:             return "LABEL";
        case SYSCALL_REPORT:            return "REPORT";
        case SYSCALL_SAVE_CHECKPOINT:   return "SAVE_CHECKPOINT";
        case SYSCALL_LOAD_CHECKPOINT:   return "LOAD_CHECKPOINT";
        case SYSCALL_DELETE_CHECKPOINT: return "DELETE_CHECKPOINT";
        default:                        return "DESCONOCIDA";
    }
}

static void advertir_jid_distinto(uint32_t jid, t_job* job, char* syscall, t_log* logger) {
    if (jid != job->jid) {
        log_warning(logger, "%s con JID %u, pero el Core ejecuta el JID %u", syscall, jid, job->jid);
    }
}

static void atender_init_job(t_core* core, t_job* job, t_paquete* paquete, t_log* logger) {
    uint32_t jid;
    char* nombre_archivo = leer_init_job(paquete, &jid);
    advertir_jid_distinto(jid, job, "INIT_JOB", logger);

    log_info(logger, "## (%u) - Solicitó syscall: INIT_JOB", job->jid);
    job->cant_syscalls++;

    t_job* nuevo = job_create(nombre_archivo);
    free(nombre_archivo);
    colas_agregar_nuevo(nuevo);

    pthread_mutex_lock(&core->mutex_envio);
    enviar_respuesta_syscall(core->fd);
    pthread_mutex_unlock(&core->mutex_envio);
}

static void atender_alloc(t_core* core, t_job* job, t_paquete* paquete, t_log* logger) {
    uint32_t jid, tamanio;
    leer_alloc(paquete, &jid, &tamanio);
    advertir_jid_distinto(jid, job, "ALLOC", logger);

    log_info(logger, "## (%u) - Solicitó syscall: ALLOC", job->jid);
    job->cant_syscalls++;

    uint32_t direccion_logica;
    bool ok = placa_alloc(job->jid, tamanio, &direccion_logica);
    if (ok) {
        job_registrar_alloc(job, direccion_logica, tamanio);
    } else {
        job->sin_memoria = true;
    }

    pthread_mutex_lock(&core->mutex_envio);
    if (ok) {
        enviar_respuesta_syscall_valor(core->fd, direccion_logica);
    } else {
        enviar_respuesta(core->fd, false);
    }
    pthread_mutex_unlock(&core->mutex_envio);
}

static void atender_free(t_core* core, t_job* job, t_paquete* paquete, t_log* logger) {
    uint32_t jid, direccion_logica;
    leer_free(paquete, &jid, &direccion_logica);
    advertir_jid_distinto(jid, job, "FREE", logger);

    log_info(logger, "## (%u) - Solicitó syscall: FREE", job->jid);
    job->cant_syscalls++;

    if (placa_free(job->jid, direccion_logica) && !job_registrar_free(job, direccion_logica)) {
        log_warning(logger, "FREE de la dirección %u, que el Job %u no tenía asignada",
                    direccion_logica, job->jid);
    }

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
            case SOLICITAR_ALLOC:
                atender_alloc(core, job, paquete, logger);
                break;
            case SOLICITAR_FREE:
                atender_free(core, job, paquete, logger);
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
        t_temporal* rafaga = temporal_create();

        t_paquete* paquete = esperar_devolucion(core, job, args->logger);
        if (paquete == NULL) {
            log_warning(args->logger, "Core desconectado (FD: %d)", socket);
            temporal_destroy(rafaga);
            break;
        }

        t_devolucion dev = leer_devolucion(paquete);
        job_registrar_rafaga(job, temporal_gettime(rafaga));
        temporal_destroy(rafaga);
        t_pedido_servicio* pedido_servicio = NULL;
        t_pedido_checkpoint* pedido_checkpoint = NULL;
        if (!job->sin_memoria && dev.motivo == MOTIVO_SYSCALL) {
            if (servicios_es_syscall_de_servicio(dev.syscall)) {
                pedido_servicio = servicios_leer_pedido(job, dev.syscall, paquete->buffer);
            } else if (checkpoints_es_syscall_de_checkpoint(dev.syscall)) {
                pedido_checkpoint = checkpoints_leer_pedido(job, dev.syscall, paquete->buffer);
            }
        }
        paquete_destroy(paquete);

        job->contexto = dev.contexto;

        if (job->sin_memoria) {
            largo_plazo_finalizar_job(job, "OUT_OF_MEMORY");
            core_liberar(core);
            continue;
        }

        switch (dev.motivo) {
            case MOTIVO_INTERRUPCION:
                log_info(args->logger, "## (%u) - Desalojado por fin de quantum", job->jid);
                job_cambiar_estado(job, READY);
                break;

            case MOTIVO_PAGE_FAULT:
                page_fault_registrar(job, dev.pagina);
                break;

            case MOTIVO_SYSCALL:
                job->cant_syscalls++;
                log_info(args->logger, "## (%u) - Solicitó syscall: %s", job->jid, nombre_syscall(dev.syscall));
                switch (dev.syscall) {
                    case SYSCALL_EXIT:
                        largo_plazo_finalizar_job(job, "EXIT");
                        break;
                    case SYSCALL_LOAD_BATCH:
                    case SYSCALL_LABEL:
                    case SYSCALL_REPORT:
                        servicios_solicitar(dev.syscall, pedido_servicio);
                        break;
                    case SYSCALL_SAVE_CHECKPOINT:
                    case SYSCALL_LOAD_CHECKPOINT:
                    case SYSCALL_DELETE_CHECKPOINT:
                        checkpoints_solicitar(pedido_checkpoint);
                        break;
                    default:
                        log_warning(args->logger, "Syscall desconocida: %d", dev.syscall);
                }
                break;

            default:
                log_warning(args->logger, "Motivo de devolución desconocido: %d", dev.motivo);
        }
        core_liberar(core);
    }

    core_desconectar(core);
    free(args);
}
