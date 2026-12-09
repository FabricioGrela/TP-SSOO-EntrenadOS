#ifndef COLAS_H
#define COLAS_H

#include <stdbool.h>
#include "job.h"

void colas_init(void);
void colas_agregar_nuevo(t_job* job);
void job_cambiar_estado(t_job* job, t_estado nuevo);

void colas_esperar_ready(void);
t_job* colas_elegir_ready(bool hrrn);
t_job* colas_esperar_new(void);
void colas_eliminar(t_job* job);

#endif
