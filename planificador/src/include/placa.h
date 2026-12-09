#ifndef PLACA_H
#define PLACA_H

#include <stdint.h>
#include <stdbool.h>

void placa_init(int fd);
bool placa_crear_job(uint32_t jid, char* nombre_archivo);
bool placa_finalizar_job(uint32_t jid);
bool placa_cargar_pagina(uint32_t jid, uint32_t nro_pagina);
bool placa_alloc(uint32_t jid, uint32_t tamanio, uint32_t* direccion_logica);
bool placa_free(uint32_t jid, uint32_t direccion_logica);
bool placa_deslockear_paginas(uint32_t jid);
bool placa_escribir_memoria(uint32_t jid, uint32_t direccion_fisica, uint32_t tamanio, void* datos);
bool placa_leer_memoria(uint32_t jid, uint32_t direccion_fisica, uint32_t tamanio, void* destino);
#endif
