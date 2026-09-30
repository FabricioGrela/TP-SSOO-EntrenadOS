#ifndef CORES_H
#define CORES_H

#include <pthread.h>
#include <semaphore.h>
#include "job.h"

typedef struct {
    int fd;
    t_job* job_actual;              // NULL si el Core está libre
    pthread_mutex_t mutex_envio;    // se toma para cualquier send a este Core
    sem_t sem_job_asignado;         // el corto plazo hace post cuando le asigna un Job
} t_core;

void cores_init(void);
t_core* core_registrar(int fd);
t_core* cores_esperar_libre(void);
void core_asignar_job(t_core* core, t_job* job);

#endif