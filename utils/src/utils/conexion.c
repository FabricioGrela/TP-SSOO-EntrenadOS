#include "conexion.h"
 
int crear_conexion(char* ip, char* puerto, t_log* logger) {
    struct addrinfo hints, *servinfo;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
 
    if (getaddrinfo(ip, puerto, &hints, &servinfo) != 0) {
        if (logger) log_error(logger, "No se pudo resolver %s:%s", ip, puerto);
        return -1;
    }
 
    int socket_cliente = socket(servinfo->ai_family, servinfo->ai_socktype, servinfo->ai_protocol);
 
    if (connect(socket_cliente, servinfo->ai_addr, servinfo->ai_addrlen) == -1) {
        if (logger) log_error(logger, "No se pudo conectar a %s:%s", ip, puerto);
        freeaddrinfo(servinfo);
        close(socket_cliente);
        return -1;
    }
 
    freeaddrinfo(servinfo);
 
    return socket_cliente;
}
 
int iniciar_servidor(char* ip, char* puerto, t_log* logger) {
    struct addrinfo hints, *servinfo;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = AI_PASSIVE;
 
    // Si "ip" es NULL, getaddrinfo con AI_PASSIVE devuelve una dirección
    // que permite escuchar en todas las interfaces disponibles.
    if (getaddrinfo(ip, puerto, &hints, &servinfo) != 0) {
        if (logger) log_error(logger, "No se pudo resolver el puerto %s", puerto);
        return -1;
    }
 
    int socket_servidor = socket(servinfo->ai_family, servinfo->ai_socktype, servinfo->ai_protocol);
 
    int reuse = 1;
    setsockopt(socket_servidor, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
 
    if (bind(socket_servidor, servinfo->ai_addr, servinfo->ai_addrlen) != 0) {
        if (logger) log_error(logger, "No se pudo hacer bind en el puerto %s", puerto);
        freeaddrinfo(servinfo);
        close(socket_servidor);
        return -1;
    }
 
    if (listen(socket_servidor, SOMAXCONN) != 0) {
        if (logger) log_error(logger, "No se pudo escuchar en el puerto %s", puerto);
        freeaddrinfo(servinfo);
        close(socket_servidor);
        return -1;
    }
 
    freeaddrinfo(servinfo);
 
    if (logger) log_info(logger, "Servidor listo para escuchar en el puerto %s", puerto);
 
    return socket_servidor;
}
 
int esperar_cliente(int socket_servidor, t_log* logger) {
    struct sockaddr_storage direccion_cliente;
    socklen_t tam_direccion = sizeof(direccion_cliente);
 
    int socket_cliente = accept(socket_servidor, (struct sockaddr*) &direccion_cliente, &tam_direccion);
 
    if (socket_cliente == -1 && logger) {
        log_error(logger, "Fallo al aceptar una nueva conexión");
    }
 
    return socket_cliente;
}
