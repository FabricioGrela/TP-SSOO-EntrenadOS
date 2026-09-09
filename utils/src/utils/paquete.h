#ifndef UTILS_PAQUETE_H_
#define UTILS_PAQUETE_H_
 
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "op_code.h"
 
// Buffer crudo de bytes: lo que efectivamente viaja por el socket como
// payload, además del código de operación.
typedef struct {
    uint32_t size;
    void* stream;
} t_buffer;
 
// Un paquete es un código de operación + un buffer con los datos asociados.
typedef struct {
    op_code codigo_operacion;
    t_buffer* buffer;
} t_paquete;
 
// Crea un paquete vacío con el código de operación indicado.
t_paquete* crear_paquete(op_code codigo);
 
// Agrega un valor (de "tamanio" bytes) al final del paquete. Se puede llamar
// varias veces para ir agregando distintos campos (ej: primero un int,
// después un string, etc.). El orden en que se agregan es el orden en que
// hay que leerlos del otro lado.
void agregar_a_paquete(t_paquete* paquete, void* valor, int tamanio);
 
// Envía el paquete completo (código de operación + buffer) por el socket.
void enviar_paquete(t_paquete* paquete, int socket_cliente);
 
// Libera toda la memoria asociada a un paquete.
void eliminar_paquete(t_paquete* paquete);
 
// Atajo para mandar un único string sin tener que armar el paquete a mano.
// Útil para pruebas de conexión (Check 1).
void enviar_mensaje(char* mensaje, int socket_cliente, op_code codigo);
 
// Lee el código de operación del próximo paquete que llegue por el socket.
// Devuelve PAQUETE_DESCONEXION si el otro extremo cerró la conexión.
op_code recibir_operacion(int socket_cliente);
 
// Lee el buffer crudo asociado al paquete cuyo código ya fue leído con
// recibir_operacion(). "size" queda seteado con el tamaño total del buffer.
void* recibir_buffer(int* size, int socket_cliente);
 
// Atajo para leer un paquete armado con enviar_mensaje().
char* recibir_mensaje(int socket_cliente);
 
#endif
