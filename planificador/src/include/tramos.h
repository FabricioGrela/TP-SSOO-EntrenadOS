#ifndef TRAMOS_H
#define TRAMOS_H

#include <stdint.h>
#include <stdbool.h>
#include <utils/mensajes.h>
#include "job.h"

bool tramos_escribir(t_job* job, t_tramo* tramos, uint32_t cant, uint32_t tamanio, void* datos);
bool tramos_leer(t_job* job, t_tramo* tramos, uint32_t cant, uint32_t tamanio, void* datos);

#endif
