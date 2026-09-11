
#include <utils/paquete.h>
#include <sys/socket.h>
#include <string.h>

t_paquete* paquete_create(op_code codigo) {
    t_paquete* paquete = malloc(sizeof(t_paquete));
    paquete->codigo_operacion = codigo;
    paquete->buffer = NULL;
    return paquete;
}

void paquete_destroy(t_paquete* paquete) {
    if (paquete->buffer != NULL) {
        buffer_destroy(paquete->buffer);
    }
    free(paquete);
}

int enviar_paquete(t_paquete* paquete, int fd_socket) {
    uint32_t buffer_size = paquete->buffer != NULL ? paquete->buffer->size : 0;
    uint32_t total_size = sizeof(op_code) + sizeof(uint32_t) + buffer_size;

    void* a_enviar = malloc(total_size);
    int offset = 0;

    memcpy(a_enviar + offset, &(paquete->codigo_operacion), sizeof(op_code));
    offset += sizeof(op_code);

    memcpy(a_enviar + offset, &buffer_size, sizeof(uint32_t));
    offset += sizeof(uint32_t);

    if (buffer_size > 0) {
        memcpy(a_enviar + offset, paquete->buffer->stream, buffer_size);
    }

    int bytes_enviados = send(fd_socket, a_enviar, total_size, MSG_NOSIGNAL);
    free(a_enviar);

    return bytes_enviados;
}

t_paquete* recibir_paquete(int fd_socket) {
    op_code codigo;
    int bytes = recv(fd_socket, &codigo, sizeof(op_code), MSG_WAITALL);
    if (bytes <= 0) {
        return NULL; // el otro extremo se desconectó
    }

    uint32_t buffer_size;
    recv(fd_socket, &buffer_size, sizeof(uint32_t), MSG_WAITALL);

    t_paquete* paquete = paquete_create(codigo);

    if (buffer_size > 0) {
        paquete->buffer = buffer_create(buffer_size);
        recv(fd_socket, paquete->buffer->stream, buffer_size, MSG_WAITALL);
    }

    return paquete;
}