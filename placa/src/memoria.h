#ifndef PLACA_MEMORIA_H_
#define PLACA_MEMORIA_H_

#include <stdint.h>
#include <stdbool.h>
#include <commons/log.h>

typedef enum {
    MEM_OK,
    MEM_PAGE_FAULT,
    MEM_SIN_ESPACIO,
    MEM_SIN_VICTIMA,
    MEM_ERROR
} t_resultado_mem;

bool memoria_init(uint32_t tam_memoria, uint32_t tam_pagina, uint32_t retardo_ms,
                  char* algoritmo, t_log* logger);
void memoria_destroy(void);

bool memoria_crear_job(uint32_t jid);

bool memoria_finalizar_job(uint32_t jid);

t_resultado_mem memoria_asignar(uint32_t jid, uint32_t tamanio, uint32_t* dir_logica);

t_resultado_mem memoria_liberar(uint32_t jid, uint32_t dir_logica);

t_resultado_mem memoria_obtener_marco(uint32_t jid, uint32_t pagina, uint32_t* marco);

t_resultado_mem memoria_cargar_pagina(uint32_t jid, uint32_t pagina);

t_resultado_mem memoria_leer(uint32_t jid, uint32_t dir_fisica, uint32_t tamanio, void* destino);
t_resultado_mem memoria_escribir(uint32_t jid, uint32_t dir_fisica, uint32_t tamanio, void* origen);

void memoria_deslockear(uint32_t jid);

void memoria_info(void);
void memoria_tls(void);

#endif
