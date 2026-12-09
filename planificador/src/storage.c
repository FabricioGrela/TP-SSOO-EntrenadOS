#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <commons/log.h>
#include <utils/paquete.h>
#include <utils/mensajes.h>
#include "include/storage.h"

extern t_log* logger;

static int fd_storage;
static pthread_mutex_t mutex_storage = PTHREAD_MUTEX_INITIALIZER;

void storage_init(int fd) {
    fd_storage = fd;
}

static bool respuesta_ok(t_paquete* respuesta, char* operacion, char* nombre) {
    if (respuesta == NULL) {
        log_error(logger, "El Storage se desconectó al %s el checkpoint %s", operacion, nombre);
        return false;
    }

    bool ok = respuesta->codigo_operacion == RESPUESTA_OK;
    paquete_destroy(respuesta);

    if (!ok) {
        log_error(logger, "El Storage no pudo %s el checkpoint %s", operacion, nombre);
    }
    return ok;
}

bool storage_guardar_checkpoint(char* nombre, uint32_t tamanio, void* datos) {
    pthread_mutex_lock(&mutex_storage);
    enviar_guardar_checkpoint(fd_storage, nombre, tamanio, datos);
    t_paquete* respuesta = recibir_paquete(fd_storage);
    pthread_mutex_unlock(&mutex_storage);

    return respuesta_ok(respuesta, "guardar", nombre);
}

bool storage_eliminar_checkpoint(char* nombre) {
    pthread_mutex_lock(&mutex_storage);
    enviar_eliminar_checkpoint(fd_storage, nombre);
    t_paquete* respuesta = recibir_paquete(fd_storage);
    pthread_mutex_unlock(&mutex_storage);

    return respuesta_ok(respuesta, "eliminar", nombre);
}

bool storage_cargar_checkpoint(char* nombre, uint32_t tamanio, void* destino) {
    pthread_mutex_lock(&mutex_storage);
    enviar_cargar_checkpoint(fd_storage, nombre, tamanio);
    t_paquete* respuesta = recibir_paquete(fd_storage);
    pthread_mutex_unlock(&mutex_storage);

    if (respuesta == NULL) {
        log_error(logger, "El Storage se desconectó al cargar el checkpoint %s", nombre);
        return false;
    }

    if (respuesta->codigo_operacion != RESPUESTA_OK) {
        log_error(logger, "El Storage no pudo cargar el checkpoint %s", nombre);
        paquete_destroy(respuesta);
        return false;
    }

    uint32_t recibidos;
    void* datos = leer_respuesta_datos(respuesta, &recibidos);
    paquete_destroy(respuesta);

    if (recibidos != tamanio) {
        log_error(logger, "El checkpoint %s tiene %u bytes y se pidieron %u", nombre, recibidos, tamanio);
        free(datos);
        return false;
    }

    memcpy(destino, datos, tamanio);
    free(datos);
    return true;
}
