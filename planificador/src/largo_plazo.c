#include <semaphore.h>
#include "include/largo_plazo.h"
#include "include/colas.h"

static sem_t sem_multiprogramacion;

void largo_plazo_init(int grado_multiprogramacion) {
    sem_init(&sem_multiprogramacion, 0, grado_multiprogramacion);
}

void* planificador_largo_plazo(void* arg) {
    while (1) {
        t_job* job = colas_esperar_new();
        sem_wait(&sem_multiprogramacion);

        // TODO: pedirle a la Placa que cree el Job (JID + path)

        job_cambiar_estado(job, READY);
    }
    return NULL;
}