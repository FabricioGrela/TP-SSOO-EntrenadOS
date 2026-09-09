#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <pthread.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/buffer.h>
#include <utils/paquete.h>
#include <utils/conexion.h>
#include "include/comunicacion.h"
#include "../../utils/src/utils/estructuras.h"

//  ./bin/planificador [Archivo Config] [Path Job Inicial]

// Se conecta a un módulo y completa el handshake (envío + confirmación).
// Devuelve el fd de la conexión, o -1 si algo falló.
static int conectar_y_handshake(char* ip, char* puerto, char* nombre, t_log* logger) {
    int fd = crear_conexion(ip, puerto, logger);
    if (fd == -1) {
        log_error(logger, "No se pudo conectar a %s (%s:%s)", nombre, ip, puerto);
        return -1;
    }

    t_paquete* handshake = paquete_create(HANDSHAKE_PLANIFICADOR);
    handshake->buffer = buffer_create(0);
    enviar_paquete(handshake, fd);
    paquete_destroy(handshake);

    t_paquete* rta = recibir_paquete(fd);
    if (rta == NULL) {
        log_error(logger, "%s cerró la conexión durante el handshake", nombre);
        close(fd);
        return -1;
    }
    if (rta->codigo_operacion != HANDSHAKE_OK) {
        log_error(logger, "Handshake con %s rechazado (código %d)", nombre, rta->codigo_operacion);
        paquete_destroy(rta);
        close(fd);
        return -1;
    }
    paquete_destroy(rta);

    log_info(logger, "Conectado a %s exitosamente", nombre);
    return fd;
}

int main(int argc, char* argv[]) {

    if (argc < 3) {
        printf("Uso: ./bin/planificador [Archivo Config] [Path Job Inicial]\n");
        return EXIT_FAILURE;
    }

    char* path_config = argv[1];
    char* path_job    = argv[2];   // se usa recién en el Check 2 (JID 0)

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

    t_log* logger = log_create("planificador.log", "PLANIFICADOR", true, nivel);
    if (logger == NULL) {
        fprintf(stderr, "No se pudo crear el archivo de log\n");
        config_destroy(config);
        return EXIT_FAILURE;
    }

    char* ip_storage      = config_get_string_value(config, "IP_STORAGE");
    char* puerto_storage  = config_get_string_value(config, "PUERTO_STORAGE");
    char* ip_placa        = config_get_string_value(config, "IP_PLACA");
    char* puerto_placa    = config_get_string_value(config, "PUERTO_PLACA");
    char* puerto_escucha  = config_get_string_value(config, "PUERTO_ESCUCHA");

    log_info(logger, "Config leído correctamente. Storage: %s:%s - Placa: %s:%s - Job inicial: %s",
             ip_storage, puerto_storage, ip_placa, puerto_placa, path_job);

    // ------------------------------------------------------------
    // Cliente de Storage y Placa
    // ------------------------------------------------------------
    int fd_storage = conectar_y_handshake(ip_storage, puerto_storage, "Storage", logger);
    if (fd_storage == -1) {
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    int fd_placa = conectar_y_handshake(ip_placa, puerto_placa, "Placa", logger);
    if (fd_placa == -1) {
        close(fd_storage);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    // ------------------------------------------------------------
    // Paquete de prueba (ida y vuelta) con el Storage
    // ------------------------------------------------------------
    t_paquete* paquete_prueba = paquete_create(PAQUETE_PRUEBA);
    paquete_prueba->buffer = buffer_create(0);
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
    // Servidor multihilo para los Cores
    // ------------------------------------------------------------
    int servidor = iniciar_servidor(NULL, puerto_escucha, logger);
    if (servidor == -1) {
        log_error(logger, "Fallo al iniciar el servidor. Cerrando módulo.");
        close(fd_storage);
        close(fd_placa);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    while (1) {
        int socket_cliente = esperar_cliente(servidor, logger);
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