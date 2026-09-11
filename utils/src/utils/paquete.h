#ifndef UTILS_PAQUETEH
#define UTILS_PAQUETEH

#include <utils/buffer.h>

/**
 

    Codigos de operacion del protocolo de EntrenadOS.
    Estos valores los tenemos que definir como equipo y tienen que ser
    EXACTAMENTE los mismos en core, planificador, placa y storage.*/

typedef enum {
    HANDSHAKE_CORE = 0,
    HANDSHAKE_PLANIFICADOR,
    HANDSHAKE_PLACA,
    HANDSHAKE_STORAGE,
    PAQUETE_PRUEBA,
    // Aca se van agregando el resto de las operaciones a medida que
    // avanza el TP (FETCH_INSTRUCCION, INIT_JOB, ALLOC, etc.)
} op_code;

typedef struct {
    op_code codigo_operacion;
    t_buffer* buffer;
} t_paquete;

t_paquete* paquete_create(op_code codigo);
void paquete_destroy(t_paquete* paquete);

int enviar_paquete(t_paquete* paquete, int fd_socket);
t_paquete* recibir_paquete(int fd_socket);

#endif
