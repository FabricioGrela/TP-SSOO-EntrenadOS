#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <pthread.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/buffer.h>
#include <utils/paquete.h>
#include <utils/conexion.h>
#include <utils/hello.h>
#include "include/comunicacion.h"

typedef struct {
    char* puerto_escucha;
    char* log_level;
}   t_config_storage;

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

int main(int argc, char* argv[]) {

    if (argc < 1) {
        printf("Uso: ./bin/storage [Archivo Config] \n");
        return EXIT_FAILURE;
    }

// Config y logger

    char* path_config = argv[1];

    saludar("storage");
    
    config_storage = cargar_config(path_config);

    storageConfig.puerto_escucha = config_get_string_value(config_storage, "PUERTO_ESCUCHA");
    storageConfig.log_level = config_get_string_value(config_storage, "LOG_LEVEL");

    logger = log_create("storage.log", "STORAGE", true, log_level_from_string(storageConfig.log_level));
    
    if(logger == NULL) {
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


    while (1) {
        int socket_cliente = esperar_cliente(socket_servidor, logger);
        if (socket_cliente == -1) continue;

        t_args_cliente* args = malloc(sizeof(t_args_cliente));
        args->socket_cliente = socket_cliente;
        args->logger = logger;

        pthread_t hilo_cliente;
        if (pthread_create(&hilo_cliente, NULL, router_de_clientes, args) != 0) {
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