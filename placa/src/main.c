#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <unistd.h>
#include <pthread.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/conexion.h>
#include <utils/paquete.h>
#include <utils/buffer.h>
#include "instrucciones.h"

// --- Estructuras y variables globales del módulo -----------------------

typedef struct {
    char* puerto_escucha;
    char* log_level;
    char* path_instrucciones;
    int retardo_memoria;   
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
    nuevo->path_instrucciones = config_get_string_value(config, "PATH_INSTRUCCIONES");
    nuevo->retardo_memoria = config_get_int_value(config, "RETARDO_MEMORIA");   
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

static void esperar_retardo(void) {
    usleep(config_placa->retardo_memoria * 1000);
}

// Responde con un paquete sin datos (sirve como "OK" o como "ERROR").
static void responder_vacio(int socket_cliente, op_code codigo) {
    t_paquete* respuesta = paquete_create(codigo);
    enviar_paquete(respuesta, socket_cliente);
    paquete_destroy(respuesta);
}

// Responde con un paquete que lleva un único string.
static void responder_string(int socket_cliente, op_code codigo, char* texto) {
    t_paquete* respuesta = paquete_create(codigo);
    respuesta->buffer = buffer_create(sizeof(uint32_t) + strlen(texto) + 1);
    buffer_add_string(respuesta->buffer, texto);
    enviar_paquete(respuesta, socket_cliente);
    paquete_destroy(respuesta);
}

// --- Operaciones de la Placa -----------------------------------------------

// Payload: JID (uint32) + nombre del archivo de pseudocódigo (string)
static void atender_crear_job(t_log* log_local, int socket_cliente, t_paquete* paquete) {
    esperar_retardo();   

    if (paquete->buffer == NULL) {
        log_error(log_local, "CREAR_JOB sin datos");
        responder_vacio(socket_cliente, RESPUESTA_ERROR);
        return;
    }

    uint32_t jid = buffer_read_uint32(paquete->buffer);
    char* archivo = buffer_read_string(paquete->buffer);

    if (instrucciones_crear_job(jid, archivo)) {
        log_info(log_local, "## JID: %u - Job Creado", jid);
        responder_vacio(socket_cliente, RESPUESTA_OK);
    } else {
        log_error(log_local, "No se pudo crear el Job %u (archivo: %s)", jid, archivo);
        responder_vacio(socket_cliente, RESPUESTA_ERROR);
    }

    free(archivo);
}

// Payload: JID (uint32) + PC (uint32). Responde la instrucción como string.
static void atender_obtener_instruccion(t_log* log_local, int socket_cliente, t_paquete* paquete) {
    esperar_retardo();   

    if (paquete->buffer == NULL) {
        log_error(log_local, "FETCH_INSTRUCCION sin datos");
        responder_vacio(socket_cliente, RESPUESTA_ERROR);
        return;
    }

    uint32_t jid = buffer_read_uint32(paquete->buffer);
    uint32_t pc = buffer_read_uint32(paquete->buffer);

    char* instruccion = instrucciones_obtener(jid, pc);

    if (instruccion != NULL) {
        log_info(log_local, "## JID: %u - Obtener instrucción: %u - Instrucción: %s", jid, pc, instruccion);
        responder_string(socket_cliente, INSTRUCCION, instruccion);
        free(instruccion);
    } else {
        log_error(log_local, "JID: %u - No existe la instrucción %u", jid, pc);
        responder_vacio(socket_cliente, RESPUESTA_ERROR);
    }
}

static void atender_finalizar_job(t_log* log_local, int socket_cliente, t_paquete* paquete) {
    esperar_retardo();

    if (paquete->buffer == NULL) {
        log_error(log_local, "FINALIZAR_JOB sin datos");
        responder_vacio(socket_cliente, RESPUESTA_ERROR);
        return;
    }

    uint32_t jid = buffer_read_uint32(paquete->buffer);

    if (instrucciones_finalizar_job(jid)) {
        log_info(log_local, "JID: %u - Job Finalizado", jid);
        responder_vacio(socket_cliente, RESPUESTA_OK);
    } else {
        log_error(log_local, "No se pudo finalizar el Job %u: no existe", jid);
        responder_vacio(socket_cliente, RESPUESTA_ERROR);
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

    // Confirmación del handshake: una sola vez, antes del loop
    t_paquete* ok = paquete_create(HANDSHAKE_OK);
    enviar_paquete(ok, socket_cliente);
    paquete_destroy(ok);

    // Log obligatorio de conexión recibida
    log_info(logger_local, "## Módulo: %s", nombre_modulo(codigo_handshake));

    while (1) {
        t_paquete* paquete = recibir_paquete(socket_cliente);

        if (paquete == NULL) {
            log_info(logger_local, "Se desconectó un cliente (%s)", nombre_modulo(codigo_handshake));
            close(socket_cliente);
            return NULL;
        }

        switch (paquete->codigo_operacion) {
            case PAQUETE_PRUEBA: {
                if (paquete->buffer != NULL && paquete->buffer->size > 0) {
                    char* mensaje = buffer_read_string(paquete->buffer);
                    log_info(logger_local, "Paquete de prueba recibido: %s", mensaje);
                    free(mensaje);
                }
                responder_string(socket_cliente, PAQUETE_PRUEBA, "Recibido OK");
                break;
            }
            case CREAR_JOB: {
                atender_crear_job(logger_local, socket_cliente, paquete);
                break;
            }
            case FETCH_INSTRUCCION: {
                atender_obtener_instruccion(logger_local, socket_cliente, paquete);
                break;
            }
            case FINALIZAR_JOB: {   
                atender_finalizar_job(logger_local, socket_cliente, paquete);
                break;
            }
            default: {
                log_warning(logger_local, "Se recibió una operación no soportada todavía: %d", paquete->codigo_operacion);
                // Siempre se responde, para que el que preguntó no quede bloqueado
                responder_vacio(socket_cliente, RESPUESTA_ERROR);
                break;
            }
        }

        paquete_destroy(paquete);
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

    instrucciones_init(config_placa->path_instrucciones);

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

    instrucciones_destroy();
    config_destroy(config);
    free(config_placa);
    log_destroy(logger);
    close(socket_servidor);
    return EXIT_SUCCESS;
}