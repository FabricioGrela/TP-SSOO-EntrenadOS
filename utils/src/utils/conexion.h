#ifndef CONEXIONH
#define CONEXIONH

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


/*

    @brief Se conecta como cliente TCP a la IP/puerto indicados.
    @return El file descriptor de la conexion, o -1 si falla.*/

int crear_conexion(char* ip, char* puerto, t_log* logger);

/*

    @brief Crea un socket servidor: hace socket() + bind() + listen().
    Pasar NULL como ip para escuchar en todas las interfaces disponibles.
    @return El file descriptor del socket servidor, o -1 si falla.*/

int iniciar_servidor(char* ip, char* puerto, t_log* logger);

/*
 

    @brief Bloquea hasta que llegue una conexión entrante al socket servidor.
    @return El file descriptor del socket del cliente ya conectado.*/

int esperar_cliente(int socket_servidor, t_log* logger);

#endif