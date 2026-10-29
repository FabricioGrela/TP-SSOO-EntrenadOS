#include <stdio.h>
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

static bool respuesta_ok(t_paquete* respuesta, char* operacion) {
    if (respuesta == NULL) {
        log_error(logger, "La Placa se desconectó al %s", operacion);
        return false;
    }

    bool ok = respuesta->codigo_operacion == RESPUESTA_OK;
    paquete_destroy(respuesta);

    if (!ok) {
        log_error(logger, "La Placa no pudo %s", operacion);
    }
    return ok;
}

bool placa_crear_job(uint32_t jid, char* nombre_archivo) {
    pthread_mutex_lock(&mutex_placa);
    enviar_crear_job(fd_placa, jid, nombre_archivo);
    t_paquete* respuesta = recibir_paquete(fd_placa);
    pthread_mutex_unlock(&mutex_placa);

    char operacion[256];
    snprintf(operacion, sizeof(operacion), "crear el Job %u (archivo: %s)", jid, nombre_archivo);
    return respuesta_ok(respuesta, operacion);
}

bool placa_finalizar_job(uint32_t jid) {
    pthread_mutex_lock(&mutex_placa);
    enviar_finalizar_job(fd_placa, jid);
    t_paquete* respuesta = recibir_paquete(fd_placa);
    pthread_mutex_unlock(&mutex_placa);

    char operacion[64];
    snprintf(operacion, sizeof(operacion), "finalizar el Job %u", jid);
    return respuesta_ok(respuesta, operacion);
}

bool placa_cargar_pagina(uint32_t jid, uint32_t nro_pagina) {
    pthread_mutex_lock(&mutex_placa);
    enviar_cargar_pagina(fd_placa, jid, nro_pagina);
    t_paquete* respuesta = recibir_paquete(fd_placa);
    pthread_mutex_unlock(&mutex_placa);

    char operacion[64];
    snprintf(operacion, sizeof(operacion), "cargar la página %u del Job %u", nro_pagina, jid);
    return respuesta_ok(respuesta, operacion);
}

bool placa_free(uint32_t jid, uint32_t direccion_logica) {
    pthread_mutex_lock(&mutex_placa);
    enviar_free(fd_placa, jid, direccion_logica);
    t_paquete* respuesta = recibir_paquete(fd_placa);
    pthread_mutex_unlock(&mutex_placa);

    char operacion[64];
    snprintf(operacion, sizeof(operacion), "liberar la dirección %u del Job %u", direccion_logica, jid);
    return respuesta_ok(respuesta, operacion);
}

bool placa_alloc(uint32_t jid, uint32_t tamanio, uint32_t* direccion_logica) {
    pthread_mutex_lock(&mutex_placa);
    enviar_alloc(fd_placa, jid, tamanio);
    t_paquete* respuesta = recibir_paquete(fd_placa);
    pthread_mutex_unlock(&mutex_placa);

    if (respuesta == NULL) {
        log_error(logger, "La Placa se desconectó al reservar %u bytes para el Job %u", tamanio, jid);
        return false;
    }

    bool ok = respuesta->codigo_operacion == RESPUESTA_ALLOC;
    if (ok) {
        *direccion_logica = leer_respuesta_alloc(respuesta);
    } else {
        log_error(logger, "La Placa no pudo reservar %u bytes para el Job %u", tamanio, jid);
    }

    paquete_destroy(respuesta);
    return ok;
}
bool placa_deslockear_paginas(uint32_t jid) {
    pthread_mutex_lock(&mutex_placa);
    enviar_deslockear_paginas(fd_placa, jid);
    t_paquete* respuesta = recibir_paquete(fd_placa);
    pthread_mutex_unlock(&mutex_placa);

    char operacion[64];
    snprintf(operacion, sizeof(operacion), "deslockear las páginas del Job %u", jid);
    return respuesta_ok(respuesta, operacion);
}