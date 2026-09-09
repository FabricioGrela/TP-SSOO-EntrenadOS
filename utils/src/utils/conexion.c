#include <utils/conexion.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <netdb.h>
#include <string.h>
#include <unistd.h>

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