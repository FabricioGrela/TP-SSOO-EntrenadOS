#ifndef UTILS_CONEXION_H_
#define UTILS_CONEXION_H_
 
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>
#include <commons/log.h>
#include "paquete.h"

typedef struct
{
    int socket_cliente;
    t_log* logger;
    void* ctx;
} t_args_cliente;


// Crea un socket servidor: hace socket() + bind() + listen() en el puerto
// indicado. Devuelve el file descriptor del socket, o -1 si algo falla.
// El logger es opcional (puede ser NULL) y se usa solo para loguear errores.
int iniciar_servidor(char* ip, char* puerto, t_log* logger);
// Bloquea hasta que llegue una conexión entrante al socket servidor.
// Devuelve el file descriptor del socket del cliente ya conectado.
int esperar_cliente(int socket_servidor, t_log* logger);

// Se conecta, como cliente, a un servidor en ip:puerto.
// Devuelve el file descriptor del socket, o -1 si no se pudo conectar.
int crear_conexion(char* ip, char* puerto, t_log* logger);

char* nombre_modulo(op_code codigo);

int handshake(int fd, char* nombre, op_code codigo, t_log* logger);

void responder_mensaje_prueba(int socket_cliente);

void* atender_cliente(void* arg);

#endif