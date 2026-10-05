#include "include/comunicacion.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <utils/conexion.h>
#include <utils/paquete.h>
#include "include/cores.h"

// Declaracion adelantada: le avisamos al compilador que esta funcion existe
// (y con que firma) antes de usarla en router_de_clientes, que esta definida
// mas abajo en el archivo.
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

void manejar_core(t_args_cliente* args) {
    int socket = args->socket_cliente;

    log_info(args->logger, "## Módulo: CORE");
    t_paquete* ok = paquete_create(HANDSHAKE_OK);
    enviar_paquete(ok, socket);
    paquete_destroy(ok);

    t_core* core = core_registrar(socket);

    while (1) {
        t_paquete* p = recibir_paquete(socket);

        if (p == NULL) {
            log_warning(args->logger, "Core desconectado (FD: %d)", socket);
            break;
        }

        log_info(args->logger, "Paquete recibido del Core - Opcode: %d", p->codigo_operacion);
        if (p->codigo_operacion == PAQUETE_PRUEBA) {
            t_paquete* eco = paquete_create(PAQUETE_PRUEBA);
            eco->buffer = buffer_create(0);
            enviar_paquete(eco, socket);
            paquete_destroy(eco);
        }

        paquete_destroy(p);
    }

    core_desconectar(core);
    free(args);
}