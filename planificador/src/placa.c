#include <pthread.h>
#include <commons/log.h>
#include <utils/paquete.h>
#include <utils/mensajes.h>
#include "include/placa.h"

extern t_log* logger;

static int fd_placa;
static pthread_mutex_t mutex_placa = PTHREAD_MUTEX_INITIALIZER;

void placa_init(int fd) {
    fd_placa = fd;
}

bool placa_crear_job(uint32_t jid, char* nombre_archivo) {
    // Pedido y respuesta, juntos dentro del mutex
    pthread_mutex_lock(&mutex_placa);
    enviar_crear_job(fd_placa, jid, nombre_archivo);
    t_paquete* respuesta = recibir_paquete(fd_placa);
    pthread_mutex_unlock(&mutex_placa);

    if (respuesta == NULL) {
        log_error(logger, "La Placa se desconectó al crear el Job %u", jid);
        return false;
    }

    bool ok = respuesta->codigo_operacion == RESPUESTA_OK;
    paquete_destroy(respuesta);

    if (!ok) {
        log_error(logger, "La Placa no pudo crear el Job %u (archivo: %s)", jid, nombre_archivo);
    }
    return ok;
}

bool placa_finalizar_job(uint32_t jid) {
    pthread_mutex_lock(&mutex_placa);
    enviar_finalizar_job(fd_placa, jid);
    t_paquete* respuesta = recibir_paquete(fd_placa);
    pthread_mutex_unlock(&mutex_placa);

    if (respuesta == NULL) {
        log_error(logger, "La Placa se desconectó al finalizar el Job %u", jid);
        return false;
    }

    bool ok = respuesta->codigo_operacion == RESPUESTA_OK;
    paquete_destroy(respuesta);

    if (!ok) {
        log_error(logger, "La Placa no pudo finalizar el Job %u", jid);
    }
    return ok;
}

bool placa_cargar_pagina(uint32_t jid, uint32_t nro_pagina) {
    pthread_mutex_lock(&mutex_placa);
    enviar_cargar_pagina(fd_placa, jid, nro_pagina);
    t_paquete* respuesta = recibir_paquete(fd_placa);
    pthread_mutex_unlock(&mutex_placa);

    if (respuesta == NULL) {
        log_error(logger, "La Placa se desconectó al cargar la página %u del Job %u", nro_pagina, jid);
        return false;
    }

    bool ok = respuesta->codigo_operacion == RESPUESTA_OK;
    paquete_destroy(respuesta);

    if (!ok) {
        log_error(logger, "La Placa no pudo cargar la página %u del Job %u", nro_pagina, jid);
    }
    return ok;
}