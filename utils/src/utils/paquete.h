#ifndef UTILS_PAQUETE_H_
#define UTILS_PAQUETE_H_

#include <utils/buffer.h>

/**
 * Codigos de operacion del protocolo de EntrenadOS.
 * Estos valores los tenemos que definir como equipo y tienen que ser
 * EXACTAMENTE los mismos en core, planificador, placa y storage.
 */
typedef enum {
    HANDSHAKE_CORE = 0,
    HANDSHAKE_PLANIFICADOR,
    HANDSHAKE_PLACA,
    HANDSHAKE_STORAGE,
    PAQUETE_PRUEBA,
    PAQUETE_DESCONEXION,
    HANDSHAKE_OK,
     DISPATCH,
    INTERRUPCION,
    DEVOLUCION,
    INIT_JOB,
    RESPUESTA_SYSCALL
    // Aca se van agregando el resto de las operaciones a medida que
    // avanza el TP (FETCH_INSTRUCCION, INIT_JOB, ALLOC, etc.)
} op_code;

// Un paquete es un código de operación + un buffer con los datos asociados.
typedef struct {
    op_code codigo_operacion;
    t_buffer* buffer;
} t_paquete;
 
// Crea un paquete vacío con el código de operación indicado.
t_paquete* paquete_create(op_code codigo);
 
// Agrega un valor (de "tamanio" bytes) al final del paquete. Se puede llamar
// varias veces para ir agregando distintos campos (ej: primero un int,
// después un string, etc.). El orden en que se agregan es el orden en que
// hay que leerlos del otro lado.
void agregar_a_paquete(t_paquete* paquete, void* valor, int tamanio);
 
// Envía el paquete completo (código de operación + buffer) por el socket.
int enviar_paquete(t_paquete* paquete, int socket_cliente);
 
// Libera toda la memoria asociada a un paquete.
void paquete_destroy(t_paquete* paquete);
 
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
 
t_paquete* recibir_paquete(int);

#endif
