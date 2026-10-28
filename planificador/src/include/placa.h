#ifndef PLACA_H
#define PLACA_H

#include <stdint.h>
#include <stdbool.h>

void placa_init(int fd);
bool placa_crear_job(uint32_t jid, char* nombre_archivo);
bool placa_finalizar_job(uint32_t jid);
bool placa_cargar_pagina(uint32_t jid, uint32_t nro_pagina);

#endif