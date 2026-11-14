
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

    EJECUTAR_JOB,
    DEVOLVER_JOB,
    INTERRUPCION,
    INIT_JOB,
    RESPUESTA_SYSCALL,
    SOLICITAR_ALLOC,
    SOLICITAR_FREE,

    CREAR_JOB,
    FINALIZAR_JOB,
    CARGAR_PAGINA,
    ASIGNAR_ESPACIO,
    LIBERAR_ESPACIO,

    FETCH_INSTRUCCION,
    INSTRUCCION,
    OBTENER_MARCO,

    LEER_DATOS,
    ESCRIBIR_DATOS,
    DESLOCKEAR_PAGINAS,

    RESPUESTA_OK,
    RESPUESTA_ERROR,
    RESPUESTA_PAGE_FAULT,
    RESPUESTA_SIN_ESPACIO,
    GUARDAR_CHECKPOINT,
    CARGAR_CHECKPOINT,
    ELIMINAR_CHECKPOINT
} op_code;

typedef struct {
    op_code codigo_operacion;
    t_buffer* buffer;
} t_paquete;

t_paquete* paquete_create(op_code codigo);
void agregar_a_paquete(t_paquete* paquete, void* valor, int tamanio);
int enviar_paquete(t_paquete* paquete, int socket_cliente);
void paquete_destroy(t_paquete* paquete);
void enviar_mensaje(char* mensaje, int socket_cliente, op_code codigo);
op_code recibir_operacion(int socket_cliente);
void* recibir_buffer(int* size, int socket_cliente);
char* recibir_mensaje(int socket_cliente);
t_paquete* recibir_paquete(int);

#endif