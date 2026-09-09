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


typedef struct
{
    int socket_cliente;
    t_log* logger;
    void* ctx;
} t_args_cliente;


/**
 * @brief Se conecta como cliente TCP a la IP/puerto indicados.
 * @return El file descriptor de la conexion, o -1 si falla.
 */
int crear_conexion(char* ip, char* puerto, t_log* logger);
int iniciar_servidor(char* ip, char* puerto, t_log* logger);

#endif