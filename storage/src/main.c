#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <unistd.h>
#include <pthread.h>
#include <readline/readline.h>
#include <readline/history.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/buffer.h>
#include <utils/paquete.h>
#include <utils/conexion.h>

#include "filesystem.h"

#define MAX_WRITE_BYTES 20

typedef struct {
    char* puerto_escucha;
    char* log_level;
    char* path_storage;
    int cant_bloques;
    int tam_bloque;
    int bloques_directorio;
    int retardo_acceso_bloque;
    int retardo_commit;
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

// Verifica que estén todas las claves obligatorias antes de leerlas
static int config_completa(t_config* config) {
    const char* claves[] = {
        "PUERTO_ESCUCHA", "LOG_LEVEL", "PATH_STORAGE", "CANT_BLOQUES",
        "TAM_BLOQUE", "BLOQUES_DIRECTORIO", "RETARDO_ACCESO_BLOQUE", "RETARDO_COMMIT"
    };

    for (size_t i = 0; i < sizeof(claves) / sizeof(claves[0]); i++) {
        if (!config_has_property(config, (char*) claves[i])) {
            fprintf(stderr, "Falta la clave %s en el archivo de configuración\n", claves[i]);
            return 0;
        }
    }
    return 1;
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
    // prueba y a la desconexión. Acá se van a ir agregando las solicitudes
    // del Planificador (guardar/cargar/eliminar Checkpoint) en el check 4,
    // usando fs_guardar(), fs_cargar() y fs_eliminar().
    while (1) {
        t_paquete* paquete = recibir_paquete(socket_cliente);

        if (paquete == NULL) {
            log_info(logger_local, "Se desconectó un cliente (%s)", nombre_modulo(codigo_handshake));
            close(socket_cliente);
            return NULL;
        }

        switch (paquete->codigo_operacion) {
            case PAQUETE_PRUEBA: {
                log_info(logger_local, "Paquete de prueba recibido");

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

// --- Consola local (stdin) ----------------------------------------------------

static void comando_cat(const char* nombre, const char* cant_str) {
    if (nombre == NULL || cant_str == NULL) {
        printf("Uso: CAT <CheckpointName> <cantBytes>\n");
        return;
    }

    char* fin;
    if (!isdigit((unsigned char) cant_str[0])) {
        printf("cantBytes debe ser un número positivo\n");
        return;
    }
    unsigned long cant = strtoul(cant_str, &fin, 10);
    if (*fin != '\0') {
        printf("cantBytes debe ser un número positivo\n");
        return;
    }
    if (cant > UINT32_MAX) cant = UINT32_MAX;

    uint8_t* datos = NULL;
    uint32_t leidos = 0, total = 0;
    t_resultado_fs res = fs_leer(nombre, (uint32_t) cant, &datos, &leidos, &total);
    if (res != FS_OK) {
        printf("Error: %s\n", fs_mensaje_error(res));
        return;
    }

    printf("%s (%u de %u bytes): ", nombre, leidos, total);
    for (uint32_t i = 0; i < leidos; i++) {
        printf("%02X", datos[i]);
    }
    printf("\n");
    free(datos);
}

static void comando_write(const char* nombre, const char* hexa) {
    if (nombre == NULL || hexa == NULL) {
        printf("Uso: WRITE <CheckpointName> <hexaContent>\n");
        return;
    }

    size_t len = strlen(hexa);
    if (len == 0 || len % 2 != 0 || len > 2 * MAX_WRITE_BYTES) {
        printf("El contenido debe tener una cantidad par de dígitos hexadecimales, hasta %d bytes (%d dígitos)\n",
               MAX_WRITE_BYTES, 2 * MAX_WRITE_BYTES);
        return;
    }

    uint8_t bytes[MAX_WRITE_BYTES];
    for (size_t i = 0; i < len / 2; i++) {
        char par[3] = { hexa[2 * i], hexa[2 * i + 1], '\0' };
        if (!isxdigit((unsigned char) par[0]) || !isxdigit((unsigned char) par[1])) {
            printf("El contenido tiene caracteres que no son hexadecimales\n");
            return;
        }
        bytes[i] = (uint8_t) strtoul(par, NULL, 16);
    }

    t_resultado_fs res = fs_guardar(nombre, bytes, (uint32_t) (len / 2));
    if (res == FS_OK) {
        printf("Checkpoint %s guardado (%zu bytes)\n", nombre, len / 2);
    } else {
        printf("Error: %s\n", fs_mensaje_error(res));
    }
}

static void comando_rm(const char* nombre) {
    if (nombre == NULL) {
        printf("Uso: RM <CheckpointName>\n");
        return;
    }

    t_resultado_fs res = fs_eliminar(nombre);
    if (res == FS_OK) {
        printf("Checkpoint %s eliminado\n", nombre);
    } else {
        printf("Error: %s\n", fs_mensaje_error(res));
    }
}

static void ejecutar_comando(char* linea) {
    char* saveptr = NULL;
    char* comando = strtok_r(linea, " \t", &saveptr);
    if (comando == NULL) return;

    char* arg1 = strtok_r(NULL, " \t", &saveptr);
    char* arg2 = strtok_r(NULL, " \t", &saveptr);

    if (strcasecmp(comando, "INFO") == 0) {
        fs_mostrar_info();
    } else if (strcasecmp(comando, "LS") == 0) {
        fs_listar();
    } else if (strcasecmp(comando, "CAT") == 0) {
        comando_cat(arg1, arg2);
    } else if (strcasecmp(comando, "WRITE") == 0) {
        comando_write(arg1, arg2);
    } else if (strcasecmp(comando, "RM") == 0) {
        comando_rm(arg1);
    } else {
        printf("Comando desconocido: %s (disponibles: INFO, LS, CAT, WRITE, RM)\n", comando);
    }
}

void* consola(void* arg) {
    (void) arg;
    char* linea;

    while ((linea = readline("storage> ")) != NULL) {
        if (*linea) add_history(linea);
        ejecutar_comando(linea);
        free(linea);
    }
    return NULL;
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
    if (config_storage == NULL || !config_completa(config_storage)) {
        if (config_storage != NULL) config_destroy(config_storage);
        return EXIT_FAILURE;
    }

    storageConfig.puerto_escucha = config_get_string_value(config_storage, "PUERTO_ESCUCHA");
    storageConfig.log_level = config_get_string_value(config_storage, "LOG_LEVEL");
    storageConfig.path_storage = config_get_string_value(config_storage, "PATH_STORAGE");
    storageConfig.cant_bloques = config_get_int_value(config_storage, "CANT_BLOQUES");
    storageConfig.tam_bloque = config_get_int_value(config_storage, "TAM_BLOQUE");
    storageConfig.bloques_directorio = config_get_int_value(config_storage, "BLOQUES_DIRECTORIO");
    storageConfig.retardo_acceso_bloque = config_get_int_value(config_storage, "RETARDO_ACCESO_BLOQUE");
    storageConfig.retardo_commit = config_get_int_value(config_storage, "RETARDO_COMMIT");

    logger = log_create("storage.log", "STORAGE", true, log_level_from_string(storageConfig.log_level));
    if (logger == NULL) {
        fprintf(stderr, "No se pudo crear el archivo de log\n");
        config_destroy(config_storage);
        return EXIT_FAILURE;
    }

    // Filesystem: se crea y formatea el volumen si no existe

    if (fs_inicializar(storageConfig.path_storage, storageConfig.cant_bloques, storageConfig.tam_bloque,
                       storageConfig.bloques_directorio, storageConfig.retardo_acceso_bloque, logger) == -1) {
        log_error(logger, "No se pudo inicializar el filesystem. Cerrando módulo.");
        config_destroy(config_storage);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    // Servidor multihilo

    int socket_servidor = iniciar_servidor(NULL, storageConfig.puerto_escucha, logger);
    if (socket_servidor == -1) {
        log_error(logger, "Fallo al iniciar el servidor. Cerrando módulo.");
        fs_destruir();
        config_destroy(config_storage);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    log_debug(logger, "Storage listo para recibir conexiones");

    // Consola local en su propio hilo (el hilo principal queda atendiendo conexiones)

    pthread_t hilo_consola;
    if (pthread_create(&hilo_consola, NULL, consola, NULL) != 0) {
        log_error(logger, "No se pudo crear el hilo de la consola");
    } else {
        pthread_detach(hilo_consola);
    }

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

    fs_destruir();
    config_destroy(config_storage);
    close(socket_servidor);
    log_destroy(logger);
    return EXIT_SUCCESS;
}
