#ifndef UTILS_MENSAJES_H_
#define UTILS_MENSAJES_H_

#include <stdint.h>
#include <stdbool.h>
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

typedef struct {
    uint32_t jid;
    t_contexto contexto;
    t_motivo motivo;
    t_syscall_id syscall;  // solo válido si motivo == MOTIVO_SYSCALL
    uint32_t nro_pagina;   
} t_devolucion;

// ---------------- Planificador -> Core ----------------
void enviar_dispatch(int fd, uint32_t jid, t_contexto* ctx);
void leer_dispatch(t_paquete* paquete, uint32_t* jid, t_contexto* ctx);

void enviar_interrupcion(int fd, uint32_t jid);
uint32_t leer_interrupcion(t_paquete* paquete);

void enviar_respuesta_syscall(int fd);

// ---------------- Core -> Planificador ----------------
void enviar_devolucion_interrupcion(int fd, uint32_t jid, t_contexto* ctx);
t_paquete* crear_devolucion_syscall(uint32_t jid, t_contexto* ctx, t_syscall_id syscall, uint32_t tam_parametros);
void enviar_devolucion_page_fault(int fd, uint32_t jid, t_contexto* ctx, uint32_t nro_pagina);   
t_devolucion leer_devolucion(t_paquete* paquete);

void enviar_init_job(int fd, uint32_t jid, char* nombre_archivo);
char* leer_init_job(t_paquete* paquete, uint32_t* jid);

// ---------------- Planificador -> Placa ----------------
void enviar_crear_job(int fd, uint32_t jid, char* nombre_archivo);
char* leer_crear_job(t_paquete* paquete, uint32_t* jid);

void enviar_finalizar_job(int fd, uint32_t jid);
uint32_t leer_finalizar_job(t_paquete* paquete);

void enviar_cargar_pagina(int fd, uint32_t jid, uint32_t nro_pagina);                     
void leer_cargar_pagina(t_paquete* paquete, uint32_t* jid, uint32_t* nro_pagina);         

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