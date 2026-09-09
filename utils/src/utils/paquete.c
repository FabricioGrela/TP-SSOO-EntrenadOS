#include "paquete.h"
#include <sys/socket.h>
#include <unistd.h>
 
t_paquete* crear_paquete(op_code codigo) {
    t_paquete* paquete = malloc(sizeof(t_paquete));
    paquete->codigo_operacion = codigo;
    paquete->buffer = malloc(sizeof(t_buffer));
    paquete->buffer->size = 0;
    paquete->buffer->stream = NULL;
    return paquete;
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
 
void enviar_paquete(t_paquete* paquete, int socket_cliente) {
    int bytes = paquete->buffer->size + sizeof(int) + sizeof(op_code);
    void* a_enviar = malloc(bytes);
 
    int desplazamiento = 0;
    memcpy(a_enviar + desplazamiento, &(paquete->codigo_operacion), sizeof(op_code));
    desplazamiento += sizeof(op_code);
    memcpy(a_enviar + desplazamiento, &(paquete->buffer->size), sizeof(int));
    desplazamiento += sizeof(int);
    memcpy(a_enviar + desplazamiento, paquete->buffer->stream, paquete->buffer->size);
 
    send(socket_cliente, a_enviar, bytes, 0);
 
    free(a_enviar);
}
 
void eliminar_paquete(t_paquete* paquete) {
    free(paquete->buffer->stream);
    free(paquete->buffer);
    free(paquete);
}
 
void enviar_mensaje(char* mensaje, int socket_cliente, op_code codigo) {
    t_paquete* paquete = crear_paquete(codigo);
    agregar_a_paquete(paquete, mensaje, strlen(mensaje) + 1);
    enviar_paquete(paquete, socket_cliente);
    eliminar_paquete(paquete);
}
 
op_code recibir_operacion(int socket_cliente) {
    op_code cod_op;
    if (recv(socket_cliente, &cod_op, sizeof(op_code), MSG_WAITALL) > 0) {
        return cod_op;
    }
    return PAQUETE_DESCONEXION;
}
 
void* recibir_buffer(int* size, int socket_cliente) {
    if (recv(socket_cliente, size, sizeof(int), MSG_WAITALL) <= 0) {
        *size = 0;
        return NULL;
    }
 
    void* buffer = malloc(*size);
    recv(socket_cliente, buffer, *size, MSG_WAITALL);
    return buffer;
}
 
char* recibir_mensaje(int socket_cliente) {
    int size_total;
    void* buffer = recibir_buffer(&size_total, socket_cliente);
 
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
