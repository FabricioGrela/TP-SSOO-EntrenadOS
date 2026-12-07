#include "conexion.h"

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
        log_debug(logger, "¡Se conectó un nuevo cliente! (FD: %d)", socket_cliente);
    } else {
        log_error(logger, "Error al aceptar una nueva conexión de cliente");
    }

    return socket_cliente;
}

int handshake(int fd, char* nombre, op_code codigo, t_log* logger) {
    t_paquete* paquete = paquete_create(codigo);
    int bytes_enviados = enviar_paquete(paquete, fd);
    paquete_destroy(paquete);

    if (bytes_enviados <= 0) {
        log_error(logger, "No se pudo enviar el handshake a %s", nombre);
        return -1;
    }

    t_paquete* respuesta = recibir_paquete(fd);
    if (respuesta == NULL) {
        log_error(logger, "%s cerró la conexión durante el handshake", nombre);
        return -1;
    }

    op_code codigo_respuesta = respuesta->codigo_operacion;
    paquete_destroy(respuesta);

    if (codigo_respuesta != HANDSHAKE_OK) {
        log_error(logger, "%s rechazó el handshake (código %d)", nombre, codigo_respuesta);
        return -1;
    }

    log_debug(logger, "Conectado a %s exitosamente", nombre);
    return 0;
}
int handshake_con_valor(int fd, char* nombre, op_code codigo, t_log* logger, uint32_t* valor) {
    t_paquete* paquete = paquete_create(codigo);
    int bytes_enviados = enviar_paquete(paquete, fd);
    paquete_destroy(paquete);

    if (bytes_enviados <= 0) {
        log_error(logger, "No se pudo enviar el handshake a %s", nombre);
        return -1;
    }

    t_paquete* respuesta = recibir_paquete(fd);
    if (respuesta == NULL) {
        log_error(logger, "%s cerró la conexión durante el handshake", nombre);
        return -1;
    }

    if (respuesta->codigo_operacion != HANDSHAKE_OK) {
        log_error(logger, "%s rechazó el handshake (código %d)", nombre, respuesta->codigo_operacion);
        paquete_destroy(respuesta);
        return -1;
    }

    *valor = buffer_read_uint32(respuesta->buffer);
    paquete_destroy(respuesta);

    log_debug(logger, "Conectado a %s exitosamente", nombre);
    return 0;
}
