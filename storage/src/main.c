#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <pthread.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/buffer.h>
#include <utils/paquete.h>
#include <utils/conexion.h>

typedef struct {
    char* puerto_escucha;
    char* log_level;
} t_config_storage;

t_log* logger;
t_config* config_storage;
t_config_storage storageConfig;

t_config* cargar_config(char* path) {
    t_config* config = config_create(path);
    if (config == NULL) {
        fprintf(stderr, "No se pudo encontrar el archivo de configuración: %s\n", path);
        return NULL;
    }

    return config;
}

// --- Utilidades ------------------------------------------------------------

char* nombre_modulo(op_code codigo) {
    switch (codigo) {
        case HANDSHAKE_PLANIFICADOR: return "PLANIFICADOR";
        case HANDSHAKE_CORE:         return "CORE";
        case HANDSHAKE_PLACA:        return "PLACA";
        case HANDSHAKE_STORAGE:      return "STORAGE";
        default:                     return "DESCONOCIDO";
    }
}

// --- Atención de un cliente (corre en su propio hilo) -----------------------

void* atender_cliente(void* arg) {
    t_args_cliente* args = (t_args_cliente*) arg;
    int socket_cliente = args->socket_cliente;
    t_log* logger_local = args->logger;
    free(args);

    // Primer paquete esperado: el handshake de identificación.
    t_paquete* handshake = recibir_paquete(socket_cliente);

    if (handshake == NULL) {
        log_warning(logger_local, "Un cliente se desconectó antes de identificarse");
        close(socket_cliente);
        return NULL;
    }

    op_code codigo_handshake = handshake->codigo_operacion;
    paquete_destroy(handshake);
     t_paquete* ok = paquete_create(HANDSHAKE_OK);
        enviar_paquete(ok, socket_cliente);
        paquete_destroy(ok);
    // Log obligatorio de conexión recibida
    log_info(logger_local, "## Módulo: %s", nombre_modulo(codigo_handshake));

    // Loop de atención: por ahora solo sabemos responder al paquete de
    // prueba y a la desconexión. Acá se van a ir agregando el resto de
    // las operaciones de Storage (guardar/cargar/eliminar Checkpoint) en
    // los próximos checks.
    while (1) {
        t_paquete* paquete = recibir_paquete(socket_cliente);

        if (paquete == NULL) {
            log_info(logger_local, "## Se desconectó un cliente (%s)", nombre_modulo(codigo_handshake));
            close(socket_cliente);
            return NULL;
        }

        switch (paquete->codigo_operacion) {
            case PAQUETE_PRUEBA: {
                log_info(logger_local, "## Paquete de prueba recibido");

                t_paquete* respuesta = paquete_create(PAQUETE_PRUEBA);
                respuesta->buffer = buffer_create(0);
                enviar_paquete(respuesta, socket_cliente);
                paquete_destroy(respuesta);
                break;
            }
            default: {
                log_warning(logger_local, "Se recibió una operación no soportada todavía: %d", paquete->codigo_operacion);
                break;
            }
        }

        paquete_destroy(paquete);
   
    }
}

// --- Main --------------------------------------------------------------

int main(int argc, char* argv[]) {

    if (argc < 2) {
        printf("Uso: ./bin/storage [Archivo Config] \n");
        return EXIT_FAILURE;
    }

    // Config y logger

    char* path_config = argv[1];

    config_storage = cargar_config(path_config);

    storageConfig.puerto_escucha = config_get_string_value(config_storage, "PUERTO_ESCUCHA");
    storageConfig.log_level = config_get_string_value(config_storage, "LOG_LEVEL");

    logger = log_create("storage.log", "STORAGE", true, log_level_from_string(storageConfig.log_level));
    if (logger == NULL) {
        fprintf(stderr, "No se pudo crear el archivo de log\n");
        config_destroy(config_storage);
        return EXIT_FAILURE;
    }

    // Servidor multihilo

    int socket_servidor = iniciar_servidor(NULL, storageConfig.puerto_escucha, logger);
    if (socket_servidor == -1) {
        log_error(logger, "Fallo al iniciar el servidor. Cerrando módulo.");
        config_destroy(config_storage);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    log_info(logger, "Storage listo para recibir conexiones");

    while (1) {
        int socket_cliente = esperar_cliente(socket_servidor, logger);
        if (socket_cliente == -1) continue;

        t_args_cliente* args = malloc(sizeof(t_args_cliente));
        args->socket_cliente = socket_cliente;
        args->logger = logger;

        pthread_t hilo_cliente;
        if (pthread_create(&hilo_cliente, NULL, atender_cliente, args) != 0) {
            log_error(logger, "No se pudo crear el hilo para atender al cliente");
            free(args);
            close(socket_cliente);
            continue;
        }
        pthread_detach(hilo_cliente);
    }

    config_destroy(config_storage);
    close(socket_servidor);
    log_destroy(logger);
    return EXIT_SUCCESS;
}