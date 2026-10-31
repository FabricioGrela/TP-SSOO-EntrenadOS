#ifndef UTILS_MENSAJES_H_
#define UTILS_MENSAJES_H_

#include <stdint.h>
#include <stdbool.h>
#include <commons/collections/list.h>
#include <utils/paquete.h>
#include <utils/contexto.h>

typedef enum {
    MOTIVO_INTERRUPCION,
    MOTIVO_SYSCALL,
    MOTIVO_PAGE_FAULT,
    MOTIVO_ERROR
} t_motivo;

typedef enum {
    SYSCALL_EXIT,
    SYSCALL_LOAD_BATCH,
    SYSCALL_LABEL,
    SYSCALL_REPORT
} t_syscall_id;

// Un tramo de memoria física: lo que ocupa un rango lógico dentro de UNA página.
// El union permite usar los dos nombres de campo que existían:
// "dir_fisica" (Core) y "direccion_fisica" (Planificador). Son el mismo campo.
typedef struct {
    union {
        uint32_t dir_fisica;
        uint32_t direccion_fisica;
    };
    uint32_t tamanio;
} t_tramo;

typedef struct {
    uint32_t jid;
    t_contexto contexto;
    t_motivo motivo;
    t_syscall_id syscall;
    // "nro_pagina" (Planificador) y "pagina" (Core) son el mismo campo.
    union {
        uint32_t nro_pagina;
        uint32_t pagina;       // solo si motivo == MOTIVO_PAGE_FAULT
    };
} t_devolucion;

void enviar_dispatch(int fd, uint32_t jid, t_contexto* ctx);
void leer_dispatch(t_paquete* paquete, uint32_t* jid, t_contexto* ctx);

void enviar_interrupcion(int fd, uint32_t jid);
uint32_t leer_interrupcion(t_paquete* paquete);

void enviar_respuesta_syscall(int fd);
void enviar_respuesta_syscall_valor(int fd, uint32_t valor);   // ALLOC: dir. lógica

void enviar_devolucion_interrupcion(int fd, uint32_t jid, t_contexto* ctx);
void enviar_devolucion_page_fault(int fd, uint32_t jid, t_contexto* ctx, uint32_t nro_pagina);
t_paquete* crear_devolucion_syscall(uint32_t jid, t_contexto* ctx, t_syscall_id syscall, uint32_t tam_parametros);
void enviar_devolucion_error(int fd, uint32_t jid, t_contexto* ctx);
t_devolucion leer_devolucion(t_paquete* paquete);

// Tramos como lista de t_tramo* (lo usa el Planificador)
uint32_t tamanio_serializado_tramos(t_list* tramos);
void buffer_add_tramos(t_buffer* buffer, t_list* tramos);
t_list* buffer_read_tramos(t_buffer* buffer);

void enviar_devolucion_load_batch(int fd, uint32_t jid, t_contexto* ctx, char* archivo, uint32_t tamanio, t_list* tramos);
void enviar_devolucion_memoria(int fd, uint32_t jid, t_contexto* ctx, t_syscall_id syscall, uint32_t tamanio, t_list* tramos);
char* leer_parametros_load_batch(t_buffer* buffer, uint32_t* tamanio, t_list** tramos);
void leer_parametros_memoria(t_buffer* buffer, uint32_t* tamanio, t_list** tramos);

void enviar_init_job(int fd, uint32_t jid, char* nombre_archivo);
char* leer_init_job(t_paquete* paquete, uint32_t* jid);

// ---------------- Core -> Planificador: ALLOC / FREE ----------------
// (op_codes SOLICITAR_ALLOC / SOLICITAR_FREE)
void enviar_solicitar_alloc(int fd, uint32_t jid, uint32_t tamanio);
void leer_solicitar_alloc(t_paquete* paquete, uint32_t* jid, uint32_t* tamanio);
void enviar_solicitar_free(int fd, uint32_t jid, uint32_t dir_logica);
void leer_solicitar_free(t_paquete* paquete, uint32_t* jid, uint32_t* dir_logica);

// Parámetros de las syscalls que operan sobre memoria, a continuación del
// t_syscall_id en DEVOLVER_JOB: [nombre (solo LOAD_BATCH)] [tamanio total]
// [cant tramos] [cant x (dir_fisica, tamanio)]
// Versión con arreglo (la usa el Core). El formato en el cable es el mismo
// que el de la versión con lista de arriba.
uint32_t tam_parametros_tramos(uint32_t cant);
void buffer_add_tramos_array(t_buffer* buffer, uint32_t tamanio_total, t_tramo* tramos, uint32_t cant);
t_tramo* buffer_read_tramos_array(t_buffer* buffer, uint32_t* tamanio_total, uint32_t* cant);   // free() del resultado

// ---------------- Planificador -> Placa ----------------
void enviar_crear_job(int fd, uint32_t jid, char* nombre_archivo);
char* leer_crear_job(t_paquete* paquete, uint32_t* jid);

void enviar_finalizar_job(int fd, uint32_t jid);
uint32_t leer_finalizar_job(t_paquete* paquete);

void enviar_cargar_pagina(int fd, uint32_t jid, uint32_t nro_pagina);
void leer_cargar_pagina(t_paquete* paquete, uint32_t* jid, uint32_t* nro_pagina);

void enviar_alloc(int fd, uint32_t jid, uint32_t tamanio);
void leer_alloc(t_paquete* paquete, uint32_t* jid, uint32_t* tamanio);

void enviar_respuesta_alloc(int fd, uint32_t direccion_logica);
uint32_t leer_respuesta_alloc(t_paquete* paquete);

void enviar_free(int fd, uint32_t jid, uint32_t direccion_logica);
void leer_free(t_paquete* paquete, uint32_t* jid, uint32_t* direccion_logica);

void enviar_deslockear_paginas(int fd, uint32_t jid);
uint32_t leer_deslockear_paginas(t_paquete* paquete);

void enviar_pedir_instruccion(int fd, uint32_t jid, uint32_t pc);
void leer_pedir_instruccion(t_paquete* paquete, uint32_t* jid, uint32_t* pc);

void enviar_instruccion(int fd, char* instruccion);
char* leer_instruccion(t_paquete* paquete);

void enviar_respuesta(int fd, bool ok);
void enviar_escribir_memoria(int fd, uint32_t jid, uint32_t direccion_fisica, uint32_t tamanio, void* datos);
void* leer_escribir_memoria(t_paquete* paquete, uint32_t* jid, uint32_t* direccion_fisica, uint32_t* tamanio);
void enviar_pedido_lectura(int fd, uint32_t jid, uint32_t direccion_fisica, uint32_t tamanio);
void leer_pedido_lectura(t_paquete* paquete, uint32_t* jid, uint32_t* direccion_fisica, uint32_t* tamanio);
void enviar_datos(int fd, void* datos, uint32_t tamanio);
void* leer_datos(t_paquete* paquete, uint32_t* tamanio);

#endif