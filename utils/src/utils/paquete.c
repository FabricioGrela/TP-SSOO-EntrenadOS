#include "paquete.h"
#include <sys/socket.h>
#include <unistd.h>
 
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

void agregar_a_paquete(t_paquete* paquete, void* valor, int tamanio) {
    paquete->buffer->stream = realloc(
        paquete->buffer->stream,
        paquete->buffer->size + tamanio + sizeof(int)
    );
 
    // Antes de cada campo se guarda su tamaño, para poder desarmarlo
    // correctamente del otro lado.
    memcpy(paquete->buffer->stream + paquete->buffer->size, &tamanio, sizeof(int));
    memcpy(
        paquete->buffer->stream + paquete->buffer->size + sizeof(int),
        valor,
        tamanio
    );
 
    paquete->buffer->size += tamanio + sizeof(int);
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
 
void enviar_mensaje(char* mensaje, int socket_cliente, op_code codigo) {
    t_paquete* paquete = paquete_create(codigo);
    agregar_a_paquete(paquete, mensaje, strlen(mensaje) + 1);
    enviar_paquete(paquete, socket_cliente);
    paquete_destroy(paquete);
}
 
op_code recibir_operacion(int socket_cliente) {
    op_code cod_op;
    if (recv(socket_cliente, &cod_op, sizeof(op_code), MSG_WAITALL) > 0) {
        return cod_op;
    }
    return PAQUETE_DESCONEXION;
}
 
void* recibir_buffer(int* size, int socket_cliente) {
    
    void* buffer;
    if (recv(socket_cliente, size, sizeof(int), MSG_WAITALL) <= 0) {
        *size = 0;
        return NULL;
    }
 
    buffer = malloc(*size);
    recv(socket_cliente, buffer, *size, MSG_WAITALL);
    return buffer;
}
 
char* recibir_mensaje(int socket_cliente) {
    int size;
    void* buffer = recibir_buffer(&size, socket_cliente);
 
    if (buffer == NULL) {
        return NULL;
    }
 
    int size_mensaje;
    memcpy(&size_mensaje, buffer, sizeof(int));
 
    char* mensaje = malloc(size_mensaje);
    memcpy(mensaje, buffer + sizeof(int), size_mensaje);
 
    free(buffer);
    return mensaje;
}

void enviar_pedido_lectura(int fd, uint32_t jid, uint32_t direccion_fisica, uint32_t tamanio) {
    t_paquete* paquete = paquete_create(LEER_DATOS);
    paquete->buffer = buffer_create(3 * sizeof(uint32_t));
    buffer_add_uint32(paquete->buffer, jid);
    buffer_add_uint32(paquete->buffer, direccion_fisica);
    buffer_add_uint32(paquete->buffer, tamanio);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}

void leer_pedido_lectura(t_paquete* paquete, uint32_t* jid, uint32_t* direccion_fisica, uint32_t* tamanio) {
    *jid              = buffer_read_uint32(paquete->buffer);
    *direccion_fisica = buffer_read_uint32(paquete->buffer);
    *tamanio          = buffer_read_uint32(paquete->buffer);
}

void enviar_datos(int fd, void* datos, uint32_t tamanio) {
    t_paquete* paquete = paquete_create(RESPUESTA_OK);
    paquete->buffer = buffer_create(sizeof(uint32_t) + tamanio);
    buffer_add_uint32(paquete->buffer, tamanio);
    buffer_add(paquete->buffer, datos, tamanio);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}

void* leer_datos(t_paquete* paquete, uint32_t* tamanio) {
    *tamanio = buffer_read_uint32(paquete->buffer);
    void* datos = malloc(*tamanio);
    buffer_read(paquete->buffer, datos, *tamanio);
    return datos;
}