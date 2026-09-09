#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/conexion.h>
#include <utils/paquete.h>
#include <utils/op_code.h>
 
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
 
// --- Atención de un cliente (corre en su propio hilo) ----------------------
 
void* atender_cliente(void* arg) {
    int socket_cliente = *(int*) arg;
    free(arg);
 
        // Primer paquete esperado: el handshake de identificación.
    op_code codigo_handshake = recibir_operacion(socket_cliente);

    if (codigo_handshake == PAQUETE_DESCONEXION) {
        log_warning(logger, "Un cliente se desconectó antes de identificarse");
        close(socket_cliente);
        return NULL;
    }

    // El handshake no trae datos útiles, pero igual sigue el formato de
    // paquete (código + tamaño + payload). Hay que leer y descartar ese
    // buffer, aunque esté vacío, para no desincronizar la lectura de los
    // próximos paquetes que lleguen por este socket.
    int size_handshake;
    void* buffer_handshake = recibir_buffer(&size_handshake, socket_cliente);
    free(buffer_handshake);

    // Log obligatorio de conexión recibida
    log_info(logger, "## Módulo: %s", nombre_modulo(codigo_handshake));
 
    // Loop de atención: por ahora solo sabemos responder a MENSAJE (prueba
    // de conexión) y a la desconexión. Acá se van a ir agregando el resto
    // de las operaciones de la Placa (ALLOC, obtener marco, etc.) en los
    // próximos checks.
    while (1) {
        op_code cod_op = recibir_operacion(socket_cliente);
 
        switch (cod_op) {
            case MENSAJE: {
                char* mensaje = recibir_mensaje(socket_cliente);
                log_info(logger, "## Mensaje de prueba recibido: %s", mensaje);
                free(mensaje);
 
                // Devolvemos algo como prueba de ida y vuelta.
                enviar_mensaje("Recibido OK", socket_cliente, MENSAJE);
                break;
            }
            case PAQUETE_DESCONEXION: {
                log_info(logger, "## Se desconectó un cliente (%s)", nombre_modulo(codigo_handshake));
                close(socket_cliente);
                return NULL;
            }
            default: {
                log_warning(logger, "Se recibió una operación no soportada todavía: %d", cod_op);
                break;
            }
        }
    }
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
 
    int socket_servidor = iniciar_servidor(config_placa->puerto_escucha, logger);
    if (socket_servidor == -1) {
        log_error(logger, "No se pudo iniciar el servidor de la Placa. Abortando.");
        return EXIT_FAILURE;
    }
 
    log_info(logger, "Placa lista para recibir conexiones");
 
    // Escucha activa e infinita de nuevas conexiones (Core y Planificador
    // se pueden conectar/desconectar durante toda la ejecución).
    while (1) {
        int* socket_cliente = malloc(sizeof(int));
        *socket_cliente = esperar_cliente(socket_servidor, logger);
 
        if (*socket_cliente == -1) {
            free(socket_cliente);
            continue;
        }
 
        pthread_t hilo_cliente;
        pthread_create(&hilo_cliente, NULL, atender_cliente, socket_cliente);
        pthread_detach(hilo_cliente);
    }
 
    // Inalcanzable con el while(1) actual, pero queda documentado para
    // cuando se agregue una condición de corte prolija.
    config_destroy(config);
    free(config_placa);
    log_destroy(logger);
    close(socket_servidor);
    return EXIT_SUCCESS;
}

