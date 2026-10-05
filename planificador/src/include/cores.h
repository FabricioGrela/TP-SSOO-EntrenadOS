#ifndef CORES_H
#define CORES_H

#include <pthread.h>
#include <semaphore.h>
#include "job.h"

typedef struct {
    int fd;
    t_job* job_actual;              
    pthread_mutex_t mutex_envio;    
    sem_t sem_job_asignado;         
} t_core;

void cores_init(void);
t_core* core_registrar(int fd);
t_core* cores_esperar_libre(void);
void core_asignar_job(t_core* core, t_job* job);
void core_desconectar(t_core* core);
void core_liberar(t_core* core);

#endif