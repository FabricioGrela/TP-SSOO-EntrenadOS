#ifndef PLACA_OFFLOAD_H_
#define PLACA_OFFLOAD_H_

#include <stdint.h>
#include <stdbool.h>

// Crea (o trunca) el archivo de Offload de "tam_offload" bytes. Se divide en
// "slots" de "tam_pagina" bytes: cada página asignada a un Job tiene reservado
// uno. "retardo_ms" se aplica a cada lectura/escritura.
bool offload_init(char* path, uint32_t tam_offload, uint32_t tam_pagina, uint32_t retardo_ms);

// Reserva un slot libre. Devuelve false si el Offload está lleno.
bool offload_reservar(uint32_t* slot);

// Marca el slot como libre.
void offload_liberar(uint32_t slot);

// Lee / escribe una página completa (tam_pagina bytes) del slot indicado.
// Estas operaciones están serializadas: nunca hay dos en paralelo.
bool offload_leer(uint32_t slot, void* destino);
bool offload_escribir(uint32_t slot, void* origen);

// Estadísticas para el comando INFO.
uint32_t offload_slots_ocupados(void);
uint32_t offload_slots_totales(void);

void offload_destroy(void);

#endif
