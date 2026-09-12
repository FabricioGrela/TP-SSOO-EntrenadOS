#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/conexion.h>
#include <utils/paquete.h>
#include <utils/buffer.h>
 
// --- Estructuras y variables globales del módulo -----------------------
 
typedef struct {
    char* puerto_escucha;
    char* log_level;
} t_config_placa;
 
static t_log* logger;
static t_config* config;
static t_config_placa* config_placa;
 
// --- Carga de configuración ----------------------------------------------
 
t_config_placa* cargar_config(char* path) {
    config = config_create(path);
    if (config == NULL) {
        fprintf(stderr, "No se pudo encontrar el archivo de configuración: %s\n", path);
        exit(EXIT_FAILURE);
    }
 
    t_config_placa* nuevo = malloc(sizeof(t_config_placa));
    nuevo->puerto_escucha = config_get_string_value(config, "PUERTO_ESCUCHA");
    nuevo->log_level = config_get_string_value(config, "LOG_LEVEL");
    return nuevo;
}
 
// --- Main --------------------------------------------------------------
 
int main(int argc, char* argv[]) {
    if (argc < 2) {
        fprintf(stderr, "Uso: %s [archivo_config]\n", argv[0]);
        return EXIT_FAILURE;
    }
 
    config_placa = cargar_config(argv[1]);
 
    logger = log_create(
        "placa.log",
        "PLACA",
        true,
        log_level_from_string(config_placa->log_level)
    );
 
    int socket_servidor = iniciar_servidor(NULL, config_placa->puerto_escucha, logger);
    if (socket_servidor == -1) {
        log_error(logger, "No se pudo iniciar el servidor de la Placa. Abortando.");
        return EXIT_FAILURE;
    }
 
    log_info(logger, "Placa lista para recibir conexiones");
 
    // Escucha activa e infinita de nuevas conexiones (Core y Planificador
    // se pueden conectar/desconectar durante toda la ejecución).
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
 
    config_destroy(config);
    free(config_placa);
    log_destroy(logger);
    close(socket_servidor);
    return EXIT_SUCCESS;
}