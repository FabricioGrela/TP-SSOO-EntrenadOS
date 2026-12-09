#ifndef STORAGE_H
#define STORAGE_H

#include <stdint.h>
#include <stdbool.h>

void storage_init(int fd);
bool storage_guardar_checkpoint(char* nombre, uint32_t tamanio, void* datos);
bool storage_cargar_checkpoint(char* nombre, uint32_t tamanio, void* destino);
bool storage_eliminar_checkpoint(char* nombre);

#endif
