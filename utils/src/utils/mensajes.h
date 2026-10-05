#ifndef UTILS_MENSAJES_H_
#define UTILS_MENSAJES_H_

#include <stdint.h>
#include <utils/paquete.h>
#include <utils/contexto.h>

typedef enum {
    MOTIVO_INTERRUPCION,
    MOTIVO_SYSCALL,
    MOTIVO_PAGE_FAULT      // check 3
} t_motivo;

typedef enum {
    SYSCALL_EXIT
    // check 3: SYSCALL_LOAD_BATCH, SYSCALL_LABEL, ...
} t_syscall_id;

typedef struct {
    uint32_t jid;
    t_contexto contexto;
    t_motivo motivo;
    t_syscall_id syscall;  // solo válido si motivo == MOTIVO_SYSCALL
} t_devolucion;

// Planificador -> Core
void enviar_dispatch(int fd, uint32_t jid, t_contexto* ctx);
void leer_dispatch(t_paquete* paquete, uint32_t* jid, t_contexto* ctx);

void enviar_interrupcion(int fd, uint32_t jid);
uint32_t leer_interrupcion(t_paquete* paquete);

void enviar_respuesta_syscall(int fd);

// Core -> Planificador
void enviar_devolucion_interrupcion(int fd, uint32_t jid, t_contexto* ctx);
t_paquete* crear_devolucion_syscall(uint32_t jid, t_contexto* ctx, t_syscall_id syscall, uint32_t tam_parametros);
t_devolucion leer_devolucion(t_paquete* paquete);

void enviar_init_job(int fd, uint32_t jid, char* nombre_archivo);
char* leer_init_job(t_paquete* paquete, uint32_t* jid);

#endif