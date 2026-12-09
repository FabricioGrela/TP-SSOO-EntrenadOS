#ifndef CONEXION_H_
#define CONEXION_H_

#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <sys/socket.h>
#include <unistd.h>
#include <netdb.h>
#include <string.h>
#include <commons/log.h>
#include <utils/paquete.h>

typedef struct
{
    int socket_cliente;
    t_log* logger;
    void* ctx;
} t_args_cliente;

int crear_conexion(char* ip, char* puerto, t_log* logger);

int iniciar_servidor(char* ip, char* puerto, t_log* logger);

int esperar_cliente(int socket_servidor, t_log* logger);

int handshake(int fd, char* nombre, op_code codigo, t_log* logger);

int handshake_con_valor(int fd, char* nombre, op_code codigo, t_log* logger, uint32_t* valor);

#endif
