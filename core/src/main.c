#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/buffer.h>
#include <utils/paquete.h>
#include <utils/conexion.h>

// ----------------------------------------------------------------------
// ./bin/core [Archivo Config] [Identificador]
// ----------------------------------------------------------------------

int main(int argc, char* argv[]) {

    // ------------------------------------------------------------
    // Base
    // ------------------------------------------------------------

    if (argc < 3) {
        printf("Uso: %s [archivo_config] [identificador]\n", argv[0]);
        return EXIT_FAILURE;
    }

    char* path_config = argv[1];
    char* identificador = argv[2];

    char nombre_log[64];
    snprintf(nombre_log, sizeof(nombre_log), "core_%s.log", identificador);

    t_log* logger = log_create(nombre_log, "CORE", true, LOG_LEVEL_INFO);

    t_config* config = config_create(path_config);
    if (config == NULL) {
        log_error(logger, "No se pudo abrir el archivo de configuracion: %s", path_config);
        return EXIT_FAILURE;
    }

    char* ip_planificador = config_get_string_value(config, "IP_PLANIFICADOR");
    char* puerto_planificador = config_get_string_value(config, "PUERTO_PLANIFICADOR");
    char* ip_placa = config_get_string_value(config, "IP_PLACA");
    char* puerto_placa = config_get_string_value(config, "PUERTO_PLACA");

    log_info(logger, "Config leído correctamente. Planificador: %s:%s - Placa: %s:%s",
             ip_planificador, puerto_planificador, ip_placa, puerto_placa);

    // ------------------------------------------------------------
    // Conexion + Handshake con el Planificador
    // ------------------------------------------------------------
    int fd_planificador = crear_conexion(ip_planificador, puerto_planificador, logger);
    if (fd_planificador == -1) {
        log_error(logger, "No se pudo conectar al Planificador");
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    t_paquete* handshake_planificador = paquete_create(HANDSHAKE_CORE);
    handshake_planificador->buffer = buffer_create(0);
    enviar_paquete(handshake_planificador, fd_planificador);
    paquete_destroy(handshake_planificador);

    log_info(logger, "## Conectado a Planificador exitosamente");

    // ------------------------------------------------------------
    // Conexion + Handshake con la Placa
    // ------------------------------------------------------------
    int fd_placa = crear_conexion(ip_placa, puerto_placa, logger);
    if (fd_placa == -1) {
        log_error(logger, "No se pudo conectar a la Placa");
        close(fd_planificador);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    t_paquete* handshake_placa = paquete_create(HANDSHAKE_CORE);
    handshake_placa->buffer = buffer_create(0);
    enviar_paquete(handshake_placa, fd_placa);
    paquete_destroy(handshake_placa);

    log_info(logger, "## Conectado a Placa exitosamente");

    // ------------------------------------------------------------
    // Paquete de prueba (ida y vuelta) con el Planificador
    // ------------------------------------------------------------
    t_paquete* paquete_prueba = paquete_create(PAQUETE_PRUEBA);
    paquete_prueba->buffer = buffer_create(0);
    enviar_paquete(paquete_prueba, fd_planificador);
    paquete_destroy(paquete_prueba);

    t_paquete* respuesta = recibir_paquete(fd_planificador);
    if (respuesta == NULL) {
        log_error(logger, "El Planificador se desconecto durante la prueba");
    } else {
        log_info(logger, "Respuesta recibida del Planificador - Codigo: %d", respuesta->codigo_operacion);
        paquete_destroy(respuesta);
    }

    // ------------------------------------------------------------
    // Limpieza
    // ------------------------------------------------------------
    config_destroy(config);
    close(fd_planificador);
    close(fd_placa);
    log_destroy(logger);

    return EXIT_SUCCESS;
}