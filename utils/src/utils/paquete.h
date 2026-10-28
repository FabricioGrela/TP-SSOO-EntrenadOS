#ifndef UTILS_PAQUETE_H_
#define UTILS_PAQUETE_H_

#include <utils/buffer.h>

typedef enum {
    HANDSHAKE_CORE = 0,
    HANDSHAKE_PLANIFICADOR,
    HANDSHAKE_PLACA,
    HANDSHAKE_STORAGE,
    PAQUETE_PRUEBA,
    PAQUETE_DESCONEXION,
    HANDSHAKE_OK,

    // Planificador <-> Core
    EJECUTAR_JOB,
    DEVOLVER_JOB,
    INTERRUPCION,
    INIT_JOB,
    RESPUESTA_SYSCALL,

    // Planificador <-> Placa
    CREAR_JOB,
    FINALIZAR_JOB,

    // Core <-> Placa
    FETCH_INSTRUCCION,
    INSTRUCCION,

    // Respuestas genericas
    RESPUESTA_OK,
    RESPUESTA_ERROR,

    ALLOC,
    FREE,
    RESPUESTA_ALLOC,
    CARGAR_PAGINA,
    LEER_MEMORIA,
    ESCRIBIR_MEMORIA,
    DATOS,
    DESLOCKEAR_PAGINAS
} op_code;

typedef struct {
    op_code codigo_operacion;
    t_buffer* buffer;
} t_paquete;

// Crea un paquete vacío con el código de operación indicado.
t_paquete* paquete_create(op_code codigo);

void agregar_a_paquete(t_paquete* paquete, void* valor, int tamanio);
// Envía el paquete completo (código de operación + buffer) por el socket.
int enviar_paquete(t_paquete* paquete, int socket_cliente);
// Libera toda la memoria asociada a un paquete.
void paquete_destroy(t_paquete* paquete);
// Atajo para mandar un único string sin tener que armar el paquete a mano.
// Útil para pruebas de conexión (Check 1).
void enviar_mensaje(char* mensaje, int socket_cliente, op_code codigo);

op_code recibir_operacion(int socket_cliente);

void* recibir_buffer(int* size, int socket_cliente);
// Atajo para leer un paquete armado con enviar_mensaje().
char* recibir_mensaje(int socket_cliente);
t_paquete* recibir_paquete(int);

#endif