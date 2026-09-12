#include "conexion.h"

int iniciar_servidor(char* ip, char* puerto, t_log* logger) {
    int socket_servidor;
    struct addrinfo hints, *servinfo;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;

    getaddrinfo(ip, puerto, &hints, &servinfo);

    socket_servidor = socket(servinfo->ai_family, servinfo->ai_socktype, servinfo->ai_protocol);

    int yes = 1;
    setsockopt(socket_servidor, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

    if (bind(socket_servidor, servinfo->ai_addr, servinfo->ai_addrlen) == -1) {
        log_error(logger, "Error al intentar hacer bind en el puerto %s", puerto);
        freeaddrinfo(servinfo);
        return -1;
    }

    listen(socket_servidor, SOMAXCONN);

    log_info(logger, "Servidor levantado correctamente en el puerto %s", puerto);

    freeaddrinfo(servinfo);

    return socket_servidor;
}

 
int esperar_cliente(int socket_servidor, t_log* logger) {
    int socket_cliente = accept(socket_servidor, NULL, NULL);

    if (socket_cliente != -1) {
        log_info(logger, "¡Se conectó un nuevo cliente! (FD: %d)", socket_cliente);
    } else {
        log_error(logger, "Error al aceptar una nueva conexión de cliente");
    }

    return socket_cliente;
}
 
int crear_conexion(char* ip, char* puerto, t_log* logger) {
    struct addrinfo hints, *server_info;

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    int err = getaddrinfo(ip, puerto, &hints, &server_info);
    if (err != 0) {
        log_error(logger, "Error en getaddrinfo: %s", gai_strerror(err));
        return -1;
    }

    int fd_conexion = socket(server_info->ai_family,
                              server_info->ai_socktype,
                              server_info->ai_protocol);

    if (fd_conexion == -1) {
        log_error(logger, "No se pudo crear el socket");
        freeaddrinfo(server_info);
        return -1;
    }

    if (connect(fd_conexion, server_info->ai_addr, server_info->ai_addrlen) == -1) {
        log_error(logger, "No se pudo conectar a %s:%s", ip, puerto);
        freeaddrinfo(server_info);
        close(fd_conexion);
        return -1;
    }

    freeaddrinfo(server_info);
    return fd_conexion;
}

char* nombre_modulo(op_code codigo) {
    switch (codigo) {
        case HANDSHAKE_PLANIFICADOR: return "PLANIFICADOR";
        case HANDSHAKE_CORE:         return "CORE";
        case HANDSHAKE_PLACA:        return "PLACA";
        case HANDSHAKE_STORAGE:      return "STORAGE";
        default:                     return "DESCONOCIDO";
    }
}

int handshake(int fd, char* nombre, op_code codigo, t_log* logger) {
    
    t_paquete* paquete = paquete_create(codigo);
    paquete->buffer = buffer_create(0);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);

    t_paquete* rta = recibir_paquete(fd);
    if (rta == NULL) {
        log_error(logger, "%s cerró la conexión durante el handshake", nombre_modulo(codigo));
        close(fd);
        return -1;
    }
    if (rta->codigo_operacion != HANDSHAKE_OK) {
        log_error(logger, "Handshake con %s rechazado (código %d)", nombre_modulo(codigo), rta->codigo_operacion);
        paquete_destroy(rta);
        close(fd);
        return -1;
    }
    paquete_destroy(rta);

    log_info(logger, "Conectado a %s exitosamente", nombre);
    return fd;
}

void responder_mensaje_prueba(int socket_cliente) {
    char* texto = "Recibido OK";
    uint32_t tam_buffer = sizeof(uint32_t) + strlen(texto) + 1;
 
    t_buffer* buffer = buffer_create(tam_buffer);
    buffer_add_string(buffer, texto);
 
    t_paquete* respuesta = paquete_create(HANDSHAKE_OK);
    respuesta->buffer = buffer;
    enviar_paquete(respuesta, socket_cliente);
    paquete_destroy(respuesta);
}
 
 
void* atender_cliente(void* arg) {
    t_args_cliente *args = (t_args_cliente *)arg;
    int socket = args->socket_cliente;

    // Primer paquete esperado: el handshake de identificación.
    t_paquete* handshake = recibir_paquete(socket);
 
    if (handshake == NULL) {
        log_warning(args->logger, "Un cliente se desconectó antes de identificarse");
        close(socket);
        return NULL;
    }
 
    // Log obligatorio de conexión recibida
    log_info(args->logger, "## Módulo: %s", nombre_modulo(handshake->codigo_operacion));
    paquete_destroy(handshake);
 
    // Loop de atención: por ahora solo sabemos responder a PAQUETE_PRUEBA.
    // Acá se van a ir agregando el resto de las operaciones de la Placa
    // (ALLOC, obtener marco, etc.) en los próximos checks.

    t_paquete* paquete_ok = paquete_create(HANDSHAKE_OK);
    paquete_ok->buffer = buffer_create(0);
    enviar_paquete(paquete_ok, socket);
    paquete_destroy(paquete_ok);

    while (1) {
        t_paquete* paquete = recibir_paquete(socket);
 
        if (paquete == NULL) {
            log_info(args->logger, "## Se desconectó un cliente");
            close(socket);
            return NULL;
        }
 
        switch (paquete->codigo_operacion) {
            case PAQUETE_PRUEBA: {
                char* mensaje = buffer_read_string(paquete->buffer);
                log_info(args->logger, "## Mensaje de prueba recibido: %s", mensaje);
                free(mensaje);
                responder_mensaje_prueba(socket);
                break;
            }
            default: {
                log_warning(args->logger, "Se recibió una operación no soportada todavía: %d", paquete->codigo_operacion);
                break;
            }
        }
 
        paquete_destroy(paquete);
    }
}
