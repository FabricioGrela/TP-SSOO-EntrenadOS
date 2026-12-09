#ifndef COLA_SERVICIO_H
#define COLA_SERVICIO_H

#include <pthread.h>
#include <semaphore.h>
#include <commons/collections/queue.h>

typedef void (*t_atender)(void* pedido);

typedef struct {
    t_queue* pedidos;
    pthread_mutex_t mutex;
    sem_t sem_pedidos;
    t_atender atender;
    pthread_t hilo;
} t_cola_servicio;

t_cola_servicio* cola_servicio_crear(t_atender atender);
void cola_servicio_encolar(t_cola_servicio* cola, void* pedido);

#endif
