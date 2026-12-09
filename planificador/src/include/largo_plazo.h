#ifndef LARGO_PLAZO_H
#define LARGO_PLAZO_H

#include "job.h"

void largo_plazo_init(int grado_multiprogramacion);
void* planificador_largo_plazo(void* arg);
void largo_plazo_finalizar_job(t_job* job, char* motivo);

#endif
