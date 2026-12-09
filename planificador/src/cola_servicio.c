#include <stdlib.h>
#include "include/cola_servicio.h"

static void* atender_pedidos(void* arg) {
    t_cola_servicio* cola = arg;

    while (1) {
        sem_wait(&cola->sem_pedidos);

        pthread_mutex_lock(&cola->mutex);
        void* pedido = queue_pop(cola->pedidos);
        pthread_mutex_unlock(&cola->mutex);

        cola->atender(pedido);
    }
    return NULL;
}

t_cola_servicio* cola_servicio_crear(t_atender atender) {
    t_cola_servicio* cola = malloc(sizeof(t_cola_servicio));
    cola->pedidos = queue_create();
    pthread_mutex_init(&cola->mutex, NULL);
    sem_init(&cola->sem_pedidos, 0, 0);
    cola->atender = atender;

    pthread_create(&cola->hilo, NULL, atender_pedidos, cola);
    pthread_detach(cola->hilo);
    return cola;
}

void cola_servicio_encolar(t_cola_servicio* cola, void* pedido) {
    pthread_mutex_lock(&cola->mutex);
    queue_push(cola->pedidos, pedido);
    pthread_mutex_unlock(&cola->mutex);

    sem_post(&cola->sem_pedidos);
}
