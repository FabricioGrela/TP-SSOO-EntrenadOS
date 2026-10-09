#include "include/comunicacion.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/buffer.h>
#include <utils/paquete.h>
#include <utils/conexion.h>
#include "include/colas.h"
#include "include/cores.h"
#include "include/corto_plazo.h"
#include "include/job.h"
#include "include/largo_plazo.h"
#include "include/placa.h"


t_log* logger;

int main(int argc, char* argv[]) {

    if (argc < 3) {
        printf("Uso: ./bin/planificador [Archivo Config] [Path Job Inicial]\n");
        return EXIT_FAILURE;
    }

    char* path_config = argv[1];
    char* path_job    = argv[2];

    // ------------------------------------------------------------
    // Config y logger
    // ------------------------------------------------------------
    t_config* config = config_create(path_config);
    if (config == NULL) {
        fprintf(stderr, "No se pudo abrir el archivo de configuracion: %s\n", path_config);
        return EXIT_FAILURE;
    }

    t_log_level nivel = log_level_from_string(config_get_string_value(config, "LOG_LEVEL"));
    if ((int) nivel == -1) nivel = LOG_LEVEL_INFO;

    logger = log_create("planificador.log", "PLANIFICADOR", true, nivel);
    if (logger == NULL) {
        fprintf(stderr, "No se pudo crear el archivo de log\n");
        config_destroy(config);
        return EXIT_FAILURE;
    }

    colas_init();
    cores_init(config_get_string_value(config, "ALGORITMO_PLANIFICACION"),
               config_get_int_value(config, "RR_QUANTUM"));

    pthread_t hilo_corto_plazo;
    pthread_create(&hilo_corto_plazo, NULL, planificador_corto_plazo, NULL);
    pthread_detach(hilo_corto_plazo);

    char* ip_storage      = config_get_string_value(config, "IP_STORAGE");
    char* puerto_storage  = config_get_string_value(config, "PUERTO_STORAGE");
    char* ip_placa        = config_get_string_value(config, "IP_PLACA");
    char* puerto_placa    = config_get_string_value(config, "PUERTO_PLACA");
    char* puerto_escucha  = config_get_string_value(config, "PUERTO_ESCUCHA");

    log_info(logger, "Config leído correctamente. Storage: %s:%s - Placa: %s:%s - Job inicial: %s",
             ip_storage, puerto_storage, ip_placa, puerto_placa, path_job);

    // ------------------------------------------------------------
    // Cliente de Placa y Storage
    // ------------------------------------------------------------
    int fd_placa = crear_conexion(ip_placa, puerto_placa, logger);
    if (fd_placa == -1) {
        log_error(logger, "No se pudo conectar a la Placa");
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    if (handshake(fd_placa, "Placa", HANDSHAKE_PLANIFICADOR, logger) == -1) {
        close(fd_placa);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    placa_init(fd_placa);

    int fd_storage = crear_conexion(ip_storage, puerto_storage, logger);
    if (fd_storage == -1) {
        log_error(logger, "No se pudo conectar al Storage");
        close(fd_placa);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    if (handshake(fd_storage, "Storage", HANDSHAKE_PLANIFICADOR, logger) == -1) {
        close(fd_storage);
        close(fd_placa);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    // ------------------------------------------------------------
    // Paquete de prueba (ida y vuelta) con el Storage
    // ------------------------------------------------------------
    t_paquete* paquete_prueba = paquete_create(PAQUETE_PRUEBA);
    char* mensaje = "Mensaje de prueba";
    uint32_t tam_buffer = sizeof(uint32_t) + strlen(mensaje) + 1;
    t_buffer* buffer = buffer_create(tam_buffer);
    buffer_add_string(buffer, mensaje);

    paquete_prueba->buffer = buffer;

    enviar_paquete(paquete_prueba, fd_storage);
    paquete_destroy(paquete_prueba);

    t_paquete* respuesta = recibir_paquete(fd_storage);
    if (respuesta == NULL) {
        log_error(logger, "El Storage se desconectó durante la prueba");
    } else {
        log_info(logger, "Respuesta recibida del Storage - Codigo: %d", respuesta->codigo_operacion);
        paquete_destroy(respuesta);
    }

    // ------------------------------------------------------------
    // Largo plazo y Job inicial
    // ------------------------------------------------------------
    largo_plazo_init(config_get_int_value(config, "GRADO_MULTIPROGRAMACION"));

    pthread_t hilo_largo_plazo;
    pthread_create(&hilo_largo_plazo, NULL, planificador_largo_plazo, NULL);
    pthread_detach(hilo_largo_plazo);

    t_job* job_inicial = job_create(path_job);
    colas_agregar_nuevo(job_inicial);

    // ------------------------------------------------------------
    // Servidor multihilo para los Cores
    // ------------------------------------------------------------
    int socket_servidor = iniciar_servidor(NULL, puerto_escucha, logger);
    if (socket_servidor == -1) {
        log_error(logger, "Fallo al iniciar el servidor. Cerrando módulo.");
        close(fd_storage);
        close(fd_placa);
        config_destroy(config);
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

    // Inalcanzable mientras el servidor esté activo. Queda para cuando
    // implementemos el apagado ordenado del módulo.
    config_destroy(config);
    close(fd_storage);
    close(fd_placa);
    log_destroy(logger);

    return EXIT_SUCCESS;
}