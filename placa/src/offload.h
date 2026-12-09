#ifndef PLACA_OFFLOAD_H_
#define PLACA_OFFLOAD_H_

#include <stdint.h>
#include <stdbool.h>

bool offload_init(char* path, uint32_t tam_offload, uint32_t tam_pagina, uint32_t retardo_ms);

bool offload_reservar(uint32_t* slot);

void offload_liberar(uint32_t slot);

bool offload_leer(uint32_t slot, void* destino);
bool offload_escribir(uint32_t slot, void* origen);

uint32_t offload_slots_ocupados(void);
uint32_t offload_slots_totales(void);

void offload_destroy(void);

#endif
