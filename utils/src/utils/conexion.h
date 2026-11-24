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


// Se conecta como cliente TCP a la IP/puerto indicados.
// Devuelve el file descriptor de la conexion, o -1 si falla.
int crear_conexion(char* ip, char* puerto, t_log* logger);

// Crea un socket servidor: hace socket() + bind() + listen().
// Pasar NULL como ip para escuchar en todas las interfaces disponibles.
// Devuelve el file descriptor del socket servidor, o -1 si falla.
int iniciar_servidor(char* ip, char* puerto, t_log* logger);

// Bloquea hasta que llegue una conexion entrante al socket servidor.
// Devuelve el file descriptor del socket del cliente ya conectado.
int esperar_cliente(int socket_servidor, t_log* logger);

// Manda el paquete de identificación (handshake) a un módulo al que ya
// estamos conectados como cliente (fd), usando el op_code que corresponda
// (ej: HANDSHAKE_PLANIFICADOR). "nombre" es solo para loguear con claridad
// a quién nos conectamos. Devuelve 0 si se pudo enviar, -1 si falló.
int handshake(int fd, char* nombre, op_code codigo, t_log* logger);

int handshake_con_valor(int fd, char* nombre, op_code codigo, t_log* logger, uint32_t* valor);

#endif