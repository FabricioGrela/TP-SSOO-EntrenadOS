#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdbool.h>
#include <unistd.h>
#include <pthread.h>
#include <commons/log.h>
#include <commons/config.h>
#include <utils/conexion.h>
#include <utils/mensajes.h>
#include <utils/paquete.h>
#include <utils/buffer.h>
#include "instrucciones.h"
#include "memoria.h"
#include "offload.h"

// --- Estructuras y variables globales del módulo -----------------------

typedef struct {
    char* puerto_escucha;
    char* log_level;
    char* path_instrucciones;
    int retardo_memoria;
    int tam_memoria;
    int tam_pagina;
    char* algoritmo_reemplazo;
    char* path_offload;
    int tam_offload;
    int retardo_offload;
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
    nuevo->tam_memoria = config_get_int_value(config, "TAM_MEMORIA");
    nuevo->tam_pagina = config_get_int_value(config, "TAM_PAGINA");
    nuevo->algoritmo_reemplazo = config_get_string_value(config, "ALGORITMO_REEMPLAZO");
    nuevo->path_offload = config_get_string_value(config, "PATH_OFFLOAD");
    nuevo->tam_offload = config_get_int_value(config, "TAM_OFFLOAD");
    nuevo->retardo_offload = config_get_int_value(config, "RETARDO_OFFLOAD");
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

// Retardo de la memoria de instrucciones (fetch). Los retardos de acceso a
// páginas de usuario los aplica memoria.c.
static void esperar_retardo_fetch(void) {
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

// Responde con un paquete que lleva un único uint32.
static void responder_uint32(int socket_cliente, op_code codigo, uint32_t valor) {
    t_paquete* respuesta = paquete_create(codigo);
    respuesta->buffer = buffer_create(sizeof(uint32_t));
    buffer_add_uint32(respuesta->buffer, valor);
    enviar_paquete(respuesta, socket_cliente);
    paquete_destroy(respuesta);
}

// Traduce el resultado de memoria.c al código de respuesta del protocolo.
static void responder_resultado(int socket_cliente, t_resultado_mem resultado) {
    switch (resultado) {
        case MEM_OK:          responder_vacio(socket_cliente, RESPUESTA_OK);          break;
        case MEM_PAGE_FAULT:  responder_vacio(socket_cliente, RESPUESTA_PAGE_FAULT);  break;
        case MEM_SIN_ESPACIO: responder_vacio(socket_cliente, RESPUESTA_SIN_ESPACIO); break;
        default:              responder_vacio(socket_cliente, RESPUESTA_ERROR);       break;
    }
}

// Verifica que el paquete traiga al menos "minimo" bytes de payload.
// Si no, responde ERROR y devuelve false.
static bool payload_valido(t_log* log_local, int socket_cliente, t_paquete* paquete,
                           uint32_t minimo, char* operacion) {
    if (paquete->buffer == NULL || paquete->buffer->size < minimo) {
        log_error(log_local, "%s con datos insuficientes", operacion);
        responder_vacio(socket_cliente, RESPUESTA_ERROR);
        return false;
    }
    return true;
}

// --- Operaciones: memoria de instrucciones y Jobs ---------------------------

// Payload: JID (uint32) + nombre del archivo de pseudocódigo (string)
static void atender_crear_job(t_log* log_local, int socket_cliente, t_paquete* paquete) {
    if (!payload_valido(log_local, socket_cliente, paquete, sizeof(uint32_t), "CREAR_JOB")) return;

    uint32_t jid = buffer_read_uint32(paquete->buffer);
    char* archivo = buffer_read_string(paquete->buffer);

    if (instrucciones_crear_job(jid, archivo) && memoria_crear_job(jid)) {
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
    esperar_retardo_fetch();

    if (!payload_valido(log_local, socket_cliente, paquete, 2 * sizeof(uint32_t), "FETCH_INSTRUCCION")) return;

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

// Payload: JID (uint32). Libera instrucciones, marcos, Offload y tabla de páginas.
static void atender_finalizar_job(t_log* log_local, int socket_cliente, t_paquete* paquete) {
    if (!payload_valido(log_local, socket_cliente, paquete, sizeof(uint32_t), "FINALIZAR_JOB")) return;

    uint32_t jid = buffer_read_uint32(paquete->buffer);

    bool ok_memoria = memoria_finalizar_job(jid);
    bool ok_instrucciones = instrucciones_finalizar_job(jid);

    if (ok_memoria && ok_instrucciones) {
        log_debug(log_local, "JID: %u - Job Finalizado", jid);
        responder_vacio(socket_cliente, RESPUESTA_OK);
    } else {
        log_error(log_local, "No se pudo finalizar el Job %u: no existe", jid);
        responder_vacio(socket_cliente, RESPUESTA_ERROR);
    }
}

// --- Operaciones: memoria de usuario ------------------------------------------

// Payload: JID + tamaño en bytes. Responde OK + dirección lógica (uint32),
// SIN_ESPACIO si el Offload no alcanza, o ERROR.
static void atender_asignar_espacio(t_log* log_local, int socket_cliente, t_paquete* paquete) {
    if (!payload_valido(log_local, socket_cliente, paquete, 2 * sizeof(uint32_t), "ASIGNAR_ESPACIO")) return;

    uint32_t jid = buffer_read_uint32(paquete->buffer);
    uint32_t tamanio = buffer_read_uint32(paquete->buffer);
    uint32_t dir_logica = 0;

    t_resultado_mem r = memoria_asignar(jid, tamanio, &dir_logica);

    if (r == MEM_OK) {
        responder_uint32(socket_cliente, RESPUESTA_OK, dir_logica);
    } else {
        if (r == MEM_SIN_ESPACIO) log_warning(log_local, "JID: %u - Sin espacio en Offload para %u bytes", jid, tamanio);
        else                      log_error(log_local, "JID: %u - ASIGNAR_ESPACIO inválido (tamaño %u)", jid, tamanio);
        responder_resultado(socket_cliente, r);
    }
}

// Payload: JID + dirección lógica.
static void atender_liberar_espacio(t_log* log_local, int socket_cliente, t_paquete* paquete) {
    if (!payload_valido(log_local, socket_cliente, paquete, 2 * sizeof(uint32_t), "LIBERAR_ESPACIO")) return;

    uint32_t jid = buffer_read_uint32(paquete->buffer);
    uint32_t dir_logica = buffer_read_uint32(paquete->buffer);

    t_resultado_mem r = memoria_liberar(jid, dir_logica);
    if (r != MEM_OK) log_error(log_local, "JID: %u - LIBERAR_ESPACIO inválido (dir. lógica %u)", jid, dir_logica);
    responder_resultado(socket_cliente, r);
}

// Payload: JID + número de página. Responde OK + marco (uint32) y deja la
// página lockeada, o PAGE_FAULT, o ERROR.
static void atender_obtener_marco(t_log* log_local, int socket_cliente, t_paquete* paquete) {
    if (!payload_valido(log_local, socket_cliente, paquete, 2 * sizeof(uint32_t), "OBTENER_MARCO")) return;

    uint32_t jid = buffer_read_uint32(paquete->buffer);
    uint32_t pagina = buffer_read_uint32(paquete->buffer);
    uint32_t marco = 0;

    t_resultado_mem r = memoria_obtener_marco(jid, pagina, &marco);

    if (r == MEM_OK) {
        responder_uint32(socket_cliente, RESPUESTA_OK, marco);
    } else {
        if (r == MEM_ERROR) log_error(log_local, "JID: %u - OBTENER_MARCO inválido (página %u)", jid, pagina);
        responder_resultado(socket_cliente, r);
    }
}

// Payload: JID + número de página. Responde OK una vez cargada.
static void atender_cargar_pagina(t_log* log_local, int socket_cliente, t_paquete* paquete) {
    if (!payload_valido(log_local, socket_cliente, paquete, 2 * sizeof(uint32_t), "CARGAR_PAGINA")) return;

    uint32_t jid = buffer_read_uint32(paquete->buffer);
    uint32_t pagina = buffer_read_uint32(paquete->buffer);

    t_resultado_mem r = memoria_cargar_pagina(jid, pagina);

    if (r == MEM_SIN_VICTIMA) log_error(log_local, "JID: %u - No hay marco libre ni víctima posible (todo lockeado)", jid);
    else if (r == MEM_ERROR)  log_error(log_local, "JID: %u - CARGAR_PAGINA inválido (página %u)", jid, pagina);

    responder_resultado(socket_cliente, r);
}

// Payload: JID + dirección física + tamaño. Responde OK + tamaño (uint32) + bytes.
static void atender_leer_datos(t_log* log_local, int socket_cliente, t_paquete* paquete) {
    if (!payload_valido(log_local, socket_cliente, paquete, 3 * sizeof(uint32_t), "LEER_DATOS")) return;

    uint32_t jid = buffer_read_uint32(paquete->buffer);
    uint32_t dir_fisica = buffer_read_uint32(paquete->buffer);
    uint32_t tamanio = buffer_read_uint32(paquete->buffer);

    void* datos = malloc(tamanio > 0 ? tamanio : 1);
    t_resultado_mem r = memoria_leer(jid, dir_fisica, tamanio, datos);

    if (r == MEM_OK) {
        t_paquete* respuesta = paquete_create(RESPUESTA_OK);
        respuesta->buffer = buffer_create(sizeof(uint32_t) + tamanio);
        buffer_add_uint32(respuesta->buffer, tamanio);
        buffer_add(respuesta->buffer, datos, tamanio);
        enviar_paquete(respuesta, socket_cliente);
        paquete_destroy(respuesta);
    } else {
        log_error(log_local, "JID: %u - LEER_DATOS inválido (dir. física %u, tamaño %u)", jid, dir_fisica, tamanio);
        responder_vacio(socket_cliente, RESPUESTA_ERROR);
    }

    free(datos);
}

// Payload: JID + dirección física + tamaño + bytes (tamaño bytes).
static void atender_escribir_datos(t_log* log_local, int socket_cliente, t_paquete* paquete) {
    if (!payload_valido(log_local, socket_cliente, paquete, 3 * sizeof(uint32_t), "ESCRIBIR_DATOS")) return;

    uint32_t jid = buffer_read_uint32(paquete->buffer);
    uint32_t dir_fisica = buffer_read_uint32(paquete->buffer);
    uint32_t tamanio = buffer_read_uint32(paquete->buffer);

    if (paquete->buffer->size - paquete->buffer->offset < tamanio) {
        log_error(log_local, "ESCRIBIR_DATOS: el contenido es menor al tamaño indicado (%u)", tamanio);
        responder_vacio(socket_cliente, RESPUESTA_ERROR);
        return;
    }

    void* datos = malloc(tamanio > 0 ? tamanio : 1);
    buffer_read(paquete->buffer, datos, tamanio);

    t_resultado_mem r = memoria_escribir(jid, dir_fisica, tamanio, datos);
    if (r != MEM_OK) log_error(log_local, "JID: %u - ESCRIBIR_DATOS inválido (dir. física %u, tamaño %u)", jid, dir_fisica, tamanio);
    responder_resultado(socket_cliente, r);

    free(datos);
}

// Payload: JID.
static void atender_deslockear_paginas(t_log* log_local, int socket_cliente, t_paquete* paquete) {
    if (!payload_valido(log_local, socket_cliente, paquete, sizeof(uint32_t), "DESLOCKEAR_PAGINAS")) return;

    uint32_t jid = buffer_read_uint32(paquete->buffer);
    memoria_deslockear(jid);
    responder_vacio(socket_cliente, RESPUESTA_OK);
}

// --- Consola local (stdin) ---------------------------------------------------

static void* consola(void* arg) {
    (void) arg;
    char* linea = NULL;
    size_t cap = 0;

    while (getline(&linea, &cap, stdin) != -1) {
        linea[strcspn(linea, "\r\n")] = '\0';

        if (strcasecmp(linea, "INFO") == 0)      memoria_info();
        else if (strcasecmp(linea, "TLS") == 0)  memoria_tls();
        else if (linea[0] != '\0')               printf("Comando desconocido: %s (disponibles: INFO, TLS)\n", linea);
    }

    free(linea);
    return NULL;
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
    if (codigo_handshake == HANDSHAKE_CORE) {
        enviar_handshake_ok_valor(socket_cliente, (uint32_t) config_placa->tam_pagina);
    } else {
        t_paquete* ok = paquete_create(HANDSHAKE_OK);
        enviar_paquete(ok, socket_cliente);
        paquete_destroy(ok);
    }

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
                    log_debug(logger_local, "Paquete de prueba recibido: %s", mensaje);
                    free(mensaje);
                }
                responder_string(socket_cliente, PAQUETE_PRUEBA, "Recibido OK");
                break;
            }
            case CREAR_JOB:          atender_crear_job(logger_local, socket_cliente, paquete);          break;
            case FETCH_INSTRUCCION:  atender_obtener_instruccion(logger_local, socket_cliente, paquete); break;
            case FINALIZAR_JOB:      atender_finalizar_job(logger_local, socket_cliente, paquete);      break;
            case ASIGNAR_ESPACIO:    atender_asignar_espacio(logger_local, socket_cliente, paquete);    break;
            case LIBERAR_ESPACIO:    atender_liberar_espacio(logger_local, socket_cliente, paquete);    break;
            case OBTENER_MARCO:      atender_obtener_marco(logger_local, socket_cliente, paquete);      break;
            case CARGAR_PAGINA:      atender_cargar_pagina(logger_local, socket_cliente, paquete);      break;
            case LEER_DATOS:         atender_leer_datos(logger_local, socket_cliente, paquete);         break;
            case ESCRIBIR_DATOS:     atender_escribir_datos(logger_local, socket_cliente, paquete);     break;
            case DESLOCKEAR_PAGINAS: atender_deslockear_paginas(logger_local, socket_cliente, paquete); break;
            default: {
                log_warning(logger_local, "Se recibió una operación no soportada: %d", paquete->codigo_operacion);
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

    if (!offload_init(config_placa->path_offload, config_placa->tam_offload,
                      config_placa->tam_pagina, config_placa->retardo_offload)) {
        log_error(logger, "No se pudo inicializar el Offload (%s). Abortando.", config_placa->path_offload);
        return EXIT_FAILURE;
    }

    if (!memoria_init(config_placa->tam_memoria, config_placa->tam_pagina,
                      config_placa->retardo_memoria, config_placa->algoritmo_reemplazo, logger)) {
        log_error(logger, "No se pudo inicializar la memoria (TAM_MEMORIA debe ser múltiplo de TAM_PAGINA). Abortando.");
        return EXIT_FAILURE;
    }

    pthread_t hilo_consola;
    pthread_create(&hilo_consola, NULL, consola, NULL);
    pthread_detach(hilo_consola);

    int socket_servidor = iniciar_servidor(NULL, config_placa->puerto_escucha, logger);
    if (socket_servidor == -1) {
        log_error(logger, "No se pudo iniciar el servidor de la Placa. Abortando.");
        return EXIT_FAILURE;
    }

    log_debug(logger, "Placa lista para recibir conexiones");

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

    // (Inalcanzable mientras el loop sea infinito; queda por si se agrega un handler de SIGINT.)
    memoria_destroy();
    offload_destroy();
    instrucciones_destroy();
    config_destroy(config);
    free(config_placa);
    log_destroy(logger);
    close(socket_servidor);
    return EXIT_SUCCESS;
}
