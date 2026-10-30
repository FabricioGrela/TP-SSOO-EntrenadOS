#ifndef UTILS_MENSAJES_H_
#define UTILS_MENSAJES_H_

#include <stdint.h>
#include <stdbool.h>
#include <utils/paquete.h>
#include <utils/contexto.h>

typedef enum {
    MOTIVO_INTERRUPCION,
    MOTIVO_SYSCALL,
    MOTIVO_PAGE_FAULT
} t_motivo;

typedef enum {
    SYSCALL_EXIT,
    SYSCALL_LOAD_BATCH,
    SYSCALL_LABEL,
    SYSCALL_REPORT
} t_syscall_id;

// Un tramo de memoria física: lo que ocupa un rango lógico dentro de UNA página.
typedef struct {
    uint32_t dir_fisica;
    uint32_t tamanio;
} t_tramo;

typedef struct {
    uint32_t jid;
    t_contexto contexto;
    t_motivo motivo;
    t_syscall_id syscall;
    uint32_t pagina;       // solo si motivo == MOTIVO_PAGE_FAULT
} t_devolucion;

// ---------------- Planificador -> Core ----------------
void enviar_dispatch(int fd, uint32_t jid, t_contexto* ctx);
void leer_dispatch(t_paquete* paquete, uint32_t* jid, t_contexto* ctx);

void enviar_interrupcion(int fd, uint32_t jid);
uint32_t leer_interrupcion(t_paquete* paquete);

void enviar_respuesta_syscall(int fd);
void enviar_respuesta_syscall_valor(int fd, uint32_t valor);   // ALLOC: dir. lógica

// ---------------- Core -> Planificador ----------------
void enviar_devolucion_interrupcion(int fd, uint32_t jid, t_contexto* ctx);
void enviar_devolucion_page_fault(int fd, uint32_t jid, t_contexto* ctx, uint32_t pagina);
t_paquete* crear_devolucion_syscall(uint32_t jid, t_contexto* ctx, t_syscall_id syscall, uint32_t tam_parametros);
t_devolucion leer_devolucion(t_paquete* paquete);

void enviar_init_job(int fd, uint32_t jid, char* nombre_archivo);
char* leer_init_job(t_paquete* paquete, uint32_t* jid);

void enviar_alloc(int fd, uint32_t jid, uint32_t tamanio);
void leer_alloc(t_paquete* paquete, uint32_t* jid, uint32_t* tamanio);
void enviar_free(int fd, uint32_t jid, uint32_t dir_logica);
void leer_free(t_paquete* paquete, uint32_t* jid, uint32_t* dir_logica);

// Parámetros de las syscalls que operan sobre memoria, a continuación del
// t_syscall_id en DEVOLVER_JOB: [nombre (solo LOAD_BATCH)] [tamanio total]
// [cant tramos] [cant x (dir_fisica, tamanio)]
uint32_t tam_parametros_tramos(uint32_t cant);
void buffer_add_tramos(t_buffer* buffer, uint32_t tamanio_total, t_tramo* tramos, uint32_t cant);
t_tramo* buffer_read_tramos(t_buffer* buffer, uint32_t* tamanio_total, uint32_t* cant);   // free() del resultado

// ---------------- Planificador -> Placa ----------------
void enviar_crear_job(int fd, uint32_t jid, char* nombre_archivo);
char* leer_crear_job(t_paquete* paquete, uint32_t* jid);

void enviar_finalizar_job(int fd, uint32_t jid);
uint32_t leer_finalizar_job(t_paquete* paquete);

// ---------------- Core -> Placa ----------------
void enviar_pedir_instruccion(int fd, uint32_t jid, uint32_t pc);
void leer_pedir_instruccion(t_paquete* paquete, uint32_t* jid, uint32_t* pc);

// ---------------- Placa -> Core ----------------
void enviar_instruccion(int fd, char* instruccion);
char* leer_instruccion(t_paquete* paquete);

// ---------------- Respuestas genéricas ----------------
// Manda RESPUESTA_OK si ok es true, RESPUESTA_ERROR si es false. Sin datos.
void enviar_respuesta(int fd, bool ok);

#endif