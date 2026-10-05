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

// Espera hasta que llegue una DEVOLUCION del Core.
// Devuelve NULL si el Core se desconectó.
static t_paquete* esperar_devolucion(int socket, t_log* logger) {
    while (1) {
        t_paquete* paquete = recibir_paquete(socket);
        if (paquete == NULL) return NULL;

        if (paquete->codigo_operacion == DEVOLUCION) return paquete;

        // Paso 4: acá se atienden las syscalls no bloqueantes (INIT_JOB)
        log_warning(logger, "Mensaje inesperado del Core - Opcode: %d", paquete->codigo_operacion);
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
        // 1. Dormir hasta que el corto plazo le asigne un Job
        sem_wait(&core->sem_job_asignado);
        t_job* job = core->job_actual;

        // 2. Mandarle el Job al Core
        pthread_mutex_lock(&core->mutex_envio);
        enviar_dispatch(socket, job->jid, &job->contexto);
        pthread_mutex_unlock(&core->mutex_envio);

        // 3. Esperar a que lo devuelva
        t_paquete* paquete = esperar_devolucion(socket, args->logger);
        if (paquete == NULL) {
            log_warning(args->logger, "Core desconectado (FD: %d)", socket);
            break;
        }

        t_devolucion dev = leer_devolucion(paquete);
        paquete_destroy(paquete);

        // 4. Guardar la foto y liberar el Core
        job->contexto = dev.contexto;
        core_liberar(core);

        // 5. Mover el Job según el motivo
        switch (dev.motivo) {
            case MOTIVO_INTERRUPCION:
                job_cambiar_estado(job, READY);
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