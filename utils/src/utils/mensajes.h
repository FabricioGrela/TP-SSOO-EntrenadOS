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
    SYSCALL_REPORT,
    SYSCALL_SAVE_CHECKPOINT,
    SYSCALL_LOAD_CHECKPOINT,
    SYSCALL_DELETE_CHECKPOINT
} t_syscall_id;

typedef struct {
    uint32_t dir_fisica;
    uint32_t tamanio;
} t_tramo;

typedef struct {
    uint32_t jid;
    t_contexto contexto;
    t_motivo motivo;
    t_syscall_id syscall;
    uint32_t pagina;
} t_devolucion;

void enviar_dispatch(int fd, uint32_t jid, t_contexto* ctx);
void leer_dispatch(t_paquete* paquete, uint32_t* jid, t_contexto* ctx);

void enviar_interrupcion(int fd, uint32_t jid);
uint32_t leer_interrupcion(t_paquete* paquete);

void enviar_respuesta_syscall(int fd);
void enviar_respuesta_syscall_valor(int fd, uint32_t valor);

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

uint32_t tam_parametros_tramos(uint32_t cant);
void buffer_add_tramos(t_buffer* buffer, uint32_t tamanio_total, t_tramo* tramos, uint32_t cant);
t_tramo* buffer_read_tramos(t_buffer* buffer, uint32_t* tamanio_total, uint32_t* cant);

void enviar_devolucion_load_batch(int fd, uint32_t jid, t_contexto* ctx, char* archivo,
                                  uint32_t tamanio, t_tramo* tramos, uint32_t cant);
void enviar_devolucion_memoria(int fd, uint32_t jid, t_contexto* ctx, t_syscall_id syscall,
                               uint32_t tamanio, t_tramo* tramos, uint32_t cant);
char* leer_parametros_load_batch(t_buffer* buffer, uint32_t* tamanio, t_tramo** tramos, uint32_t* cant);
void leer_parametros_memoria(t_buffer* buffer, uint32_t* tamanio, t_tramo** tramos, uint32_t* cant);

void enviar_crear_job(int fd, uint32_t jid, char* nombre_archivo);
char* leer_crear_job(t_paquete* paquete, uint32_t* jid);

void enviar_finalizar_job(int fd, uint32_t jid);
uint32_t leer_finalizar_job(t_paquete* paquete);

void enviar_cargar_pagina(int fd, uint32_t jid, uint32_t pagina);
void leer_cargar_pagina(t_paquete* paquete, uint32_t* jid, uint32_t* pagina);

void enviar_asignar_espacio(int fd, uint32_t jid, uint32_t tamanio);
void leer_asignar_espacio(t_paquete* paquete, uint32_t* jid, uint32_t* tamanio);

void enviar_liberar_espacio(int fd, uint32_t jid, uint32_t dir_logica);
void leer_liberar_espacio(t_paquete* paquete, uint32_t* jid, uint32_t* dir_logica);

void enviar_leer_datos(int fd, uint32_t jid, uint32_t dir_fisica, uint32_t tamanio);
void leer_pedido_leer_datos(t_paquete* paquete, uint32_t* jid, uint32_t* dir_fisica, uint32_t* tamanio);

void enviar_escribir_datos(int fd, uint32_t jid, uint32_t dir_fisica, uint32_t tamanio, void* datos);
void* leer_escribir_datos(t_paquete* paquete, uint32_t* jid, uint32_t* dir_fisica, uint32_t* tamanio);

void enviar_deslockear_paginas(int fd, uint32_t jid);
uint32_t leer_deslockear_paginas(t_paquete* paquete);

void enviar_pedir_instruccion(int fd, uint32_t jid, uint32_t pc);
void leer_pedir_instruccion(t_paquete* paquete, uint32_t* jid, uint32_t* pc);

void enviar_instruccion(int fd, char* instruccion);
char* leer_instruccion(t_paquete* paquete);

void enviar_respuesta(int fd, bool ok);
void enviar_respuesta_ok_valor(int fd, uint32_t valor);
uint32_t leer_respuesta_valor(t_paquete* paquete);
void enviar_respuesta_ok_datos(int fd, void* datos, uint32_t tamanio);
void* leer_respuesta_datos(t_paquete* paquete, uint32_t* tamanio);

void enviar_devolucion_checkpoint(int fd, uint32_t jid, t_contexto* ctx, t_syscall_id syscall,
                                  char* nombre, uint32_t tamanio, t_tramo* tramos, uint32_t cant);
void enviar_devolucion_delete_checkpoint(int fd, uint32_t jid, t_contexto* ctx, char* nombre);
char* leer_parametros_checkpoint(t_buffer* buffer, uint32_t* tamanio, t_tramo** tramos, uint32_t* cant);
char* leer_parametros_delete_checkpoint(t_buffer* buffer);

void enviar_guardar_checkpoint(int fd, char* nombre, uint32_t tamanio, void* datos);
void* leer_guardar_checkpoint(t_paquete* paquete, char** nombre, uint32_t* tamanio);
void enviar_cargar_checkpoint(int fd, char* nombre, uint32_t tamanio);
char* leer_cargar_checkpoint(t_paquete* paquete, uint32_t* tamanio);
void enviar_eliminar_checkpoint(int fd, char* nombre);
char* leer_eliminar_checkpoint(t_paquete* paquete);

void enviar_handshake_ok_valor(int fd, uint32_t valor);

#endif
