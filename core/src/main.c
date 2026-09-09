#include <stdio.h>
#include <stdlib.h>
#include <commons/log.h>
#include <commons/config.h>

// ----------------------------------------------------------------------
// ./bin/core [Archivo Config] [Identificador]
// ----------------------------------------------------------------------

int main(int argc, char* argv[]) {

    if (argc < 3) {
        printf("Uso: %s [archivo_config] [identificador]\n", argv[0]);
        return EXIT_FAILURE;
    }

    char* path_config = argv[1];
    char* identificador = argv[2];

    // Un archivo de log distinto por cada instancia de Core
    char nombre_log[64];
    snprintf(nombre_log, sizeof(nombre_log), "core_%s.log", identificador);

    t_log* logger = log_create(nombre_log, "CORE", true, LOG_LEVEL_INFO);

    t_config* config = config_create(path_config);
    if (config == NULL) {
        log_error(logger, "No se pudo abrir el archivo de configuración: %s", path_config);
        return EXIT_FAILURE;
    }

    char* ip_planificador = config_get_string_value(config, "IP_PLANIFICADOR");
    char* puerto_planificador = config_get_string_value(config, "PUERTO_PLANIFICADOR");
    char* ip_placa = config_get_string_value(config, "IP_PLACA");
    char* puerto_placa = config_get_string_value(config, "PUERTO_PLACA");

    log_info(logger, "Config leído correctamente. Planificador: %s:%s - Placa: %s:%s",
             ip_planificador, puerto_planificador, ip_placa, puerto_placa);

    // Acá en el próximo paso vamos a agregar la conexión real

    config_destroy(config);
    log_destroy(logger);

    return EXIT_SUCCESS;
}