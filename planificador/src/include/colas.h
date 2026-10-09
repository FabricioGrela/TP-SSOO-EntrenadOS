#ifndef COLAS_H
#define COLAS_H

#include "job.h"

void colas_init(void);
void colas_agregar_nuevo(t_job* job);
void job_cambiar_estado(t_job* job, t_estado nuevo);

t_job* colas_esperar_ready(void);
t_job* colas_esperar_new(void);
void colas_eliminar(t_job* job);

#endif