#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <commons/log.h>
#include <commons/collections/dictionary.h>
#include <utils/conexion.h>
#include <utils/paquete.h>
#include <utils/mensajes.h>

typedef struct {
    void* datos;
    uint32_t tamanio;
} t_checkpoint;

static t_dictionary* checkpoints;

static void responder_vacio(int fd, op_code codigo) {
    t_paquete* paquete = paquete_create(codigo);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}

static char* a_hexa(void* datos, uint32_t tamanio) {
    unsigned char* bytes = datos;
    char* hexa = malloc(tamanio * 2 + 1);
    hexa[0] = '\0';
    for (uint32_t i = 0; i < tamanio; i++) {
        sprintf(hexa + i * 2, "%02x", bytes[i]);
    }
    return hexa;
}

static void checkpoint_destroy(void* elemento) {
    t_checkpoint* checkpoint = elemento;
    free(checkpoint->datos);
    free(checkpoint);
}

static void atender_guardar(int fd, t_paquete* paquete, t_log* logger) {
    char* nombre;
    uint32_t tamanio;
    void* datos = leer_guardar_checkpoint(paquete, &nombre, &tamanio);

    if (dictionary_has_key(checkpoints, nombre)) {
        dictionary_remove_and_destroy(checkpoints, nombre, checkpoint_destroy);
    }

    t_checkpoint* checkpoint = malloc(sizeof(t_checkpoint));
    checkpoint->datos = datos;
    checkpoint->tamanio = tamanio;
    dictionary_put(checkpoints, nombre, checkpoint);

    char* hexa = a_hexa(datos, tamanio);
    log_info(logger, "Checkpoint %s guardado (%u bytes): %s", nombre, tamanio, hexa);
    free(hexa);
    free(nombre);

    enviar_respuesta(fd, true);
}

static void atender_cargar(int fd, t_paquete* paquete, t_log* logger) {
    uint32_t tamanio;
    char* nombre = leer_cargar_checkpoint(paquete, &tamanio);
    t_checkpoint* checkpoint = dictionary_get(checkpoints, nombre);

    if (checkpoint == NULL) {
        log_info(logger, "Checkpoint %s no existe", nombre);
        enviar_respuesta(fd, false);
    } else {
        uint32_t cantidad = tamanio < checkpoint->tamanio ? tamanio : checkpoint->tamanio;
        log_info(logger, "Checkpoint %s cargado (%u bytes)", nombre, cantidad);
        enviar_respuesta_ok_datos(fd, checkpoint->datos, cantidad);
    }

    free(nombre);
}

static void atender_eliminar(int fd, t_paquete* paquete, t_log* logger) {
    char* nombre = leer_eliminar_checkpoint(paquete);

    if (dictionary_has_key(checkpoints, nombre)) {
        dictionary_remove_and_destroy(checkpoints, nombre, checkpoint_destroy);
        log_info(logger, "Checkpoint %s eliminado", nombre);
        enviar_respuesta(fd, true);
    } else {
        log_info(logger, "Checkpoint %s no existe", nombre);
        enviar_respuesta(fd, false);
    }

    free(nombre);
}

int main(int argc, char* argv[]) {
    char* puerto = argc > 1 ? argv[1] : "8082";

    t_log* logger = log_create("storage_prueba.log", "STORAGE_PRUEBA", true, LOG_LEVEL_INFO);
    checkpoints = dictionary_create();

    int servidor = iniciar_servidor(NULL, puerto, logger);
    if (servidor == -1) {
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    int fd = esperar_cliente(servidor, logger);
    if (fd == -1) {
        close(servidor);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    t_paquete* handshake = recibir_paquete(fd);
    if (handshake == NULL) {
        log_error(logger, "El cliente se desconectó antes del handshake");
        close(fd);
        close(servidor);
        log_destroy(logger);
        return EXIT_FAILURE;
    }
    paquete_destroy(handshake);

    responder_vacio(fd, HANDSHAKE_OK);
    log_info(logger, "Handshake OK con el Planificador");

    while (1) {
        t_paquete* paquete = recibir_paquete(fd);
        if (paquete == NULL) {
            log_info(logger, "El Planificador se desconectó");
            break;
        }

        switch (paquete->codigo_operacion) {
            case GUARDAR_CHECKPOINT:
                atender_guardar(fd, paquete, logger);
                break;
            case CARGAR_CHECKPOINT:
                atender_cargar(fd, paquete, logger);
                break;
            case ELIMINAR_CHECKPOINT:
                atender_eliminar(fd, paquete, logger);
                break;
            default:
                log_warning(logger, "Mensaje inesperado - Opcode: %d", paquete->codigo_operacion);
                responder_vacio(fd, RESPUESTA_ERROR);
        }

        paquete_destroy(paquete);
    }

    dictionary_destroy_and_destroy_elements(checkpoints, checkpoint_destroy);
    close(fd);
    close(servidor);
    log_destroy(logger);
    return EXIT_SUCCESS;
}
