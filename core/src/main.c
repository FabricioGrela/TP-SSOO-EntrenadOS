#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/buffer.h>
#include <utils/paquete.h>
#include <utils/conexion.h>
#include <utils/contexto.h>
#include "ciclo.h"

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

    t_config* config = config_create(path_config);
    if (config == NULL) {
        fprintf(stderr, "No se pudo abrir el archivo de configuracion: %s\n", path_config);
        return EXIT_FAILURE;
    }

    t_log_level nivel = log_level_from_string(config_get_string_value(config, "LOG_LEVEL"));
    if ((int) nivel == -1) nivel = LOG_LEVEL_INFO;

    char nombre_log[64];
    snprintf(nombre_log, sizeof(nombre_log), "core_%s.log", identificador);
    t_log* logger = log_create(nombre_log, "CORE", true, nivel);

    char* ip_planificador = config_get_string_value(config, "IP_PLANIFICADOR");
    char* puerto_planificador = config_get_string_value(config, "PUERTO_PLANIFICADOR");
    char* ip_placa = config_get_string_value(config, "IP_PLACA");
    char* puerto_placa = config_get_string_value(config, "PUERTO_PLACA");

    if (!config_has_property(config, "TAM_PAGINA")) {
        fprintf(stderr, "Falta TAM_PAGINA en el archivo de configuracion\n");
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }
    int tam_pagina = config_get_int_value(config, "TAM_PAGINA");
    if (tam_pagina <= 0) {
        fprintf(stderr, "TAM_PAGINA debe ser mayor a 0\n");
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    log_debug(logger, "Config leído correctamente. Planificador: %s:%s - Placa: %s:%s - Tam. página: %d",
              ip_planificador, puerto_planificador, ip_placa, puerto_placa, tam_pagina);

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

    // handshake() ya espera el HANDSHAKE_OK. Antes se leía a mano acá;
    // si se deja esa lectura, el Core queda esperando un segundo OK que nunca llega.
    if (handshake(fd_planificador, "Planificador", HANDSHAKE_CORE, logger) == -1) {
        close(fd_planificador);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }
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

    if (handshake(fd_placa, "Placa", HANDSHAKE_CORE, logger) == -1) {
        close(fd_placa);
        close(fd_planificador);
        config_destroy(config);
        log_destroy(logger);
        return EXIT_FAILURE;
    }
    log_info(logger, "## Conectado a Placa exitosamente");

    t_core core = {
        .fd_planificador = fd_planificador,
        .fd_placa = fd_placa,
        .logger = logger,
        .tam_pagina = (uint32_t) tam_pagina,
        .hay_locks = false
    };

    int seguir = 1;
    while (seguir) {
        t_paquete* p = recibir_paquete(fd_planificador);
        if (p == NULL) {
            log_warning(logger, "Se perdió la conexión con el Planificador. Finalizando Core.");
            break;
        }

        switch (p->codigo_operacion) {
            case EJECUTAR_JOB: {
                uint32_t jid = buffer_read_uint32(p->buffer);
                t_contexto ctx = contexto_deserializar(p->buffer);
                paquete_destroy(p);
                p = NULL;

                if (ejecutar_job(&core, jid, &ctx) == -1) {
                    log_error(logger, "Se perdió una conexión durante la ejecución del Job %u. Finalizando Core.", jid);
                    seguir = 0;
                }
                break;
            }
            case INTERRUPCION:
                log_debug(logger, "Interrupción descartada (no hay Job en ejecución)");
                break;
            default:
                log_warning(logger, "Operación no soportada del Planificador: %d", p->codigo_operacion);
                break;
        }

        if (p != NULL) paquete_destroy(p);
    }

    config_destroy(config);
    close(fd_planificador);
    close(fd_placa);
    log_destroy(logger);

    return EXIT_SUCCESS;
}