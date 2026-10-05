#include <stdlib.h>
#include <pthread.h>
#include <semaphore.h>
#include <commons/collections/list.h>
#include "include/cores.h"
#include <stdbool.h>
#include <unistd.h>
#include "include/colas.h"

static t_list* cores;
static pthread_mutex_t mutex_cores = PTHREAD_MUTEX_INITIALIZER;
static sem_t sem_cores_libres;

void cores_init(void) {
    cores = list_create();
    sem_init(&sem_cores_libres, 0, 0);
}

t_core* core_registrar(int fd) {
    t_core* core = malloc(sizeof(t_core));
    core->fd = fd;
    core->job_actual = NULL;
    sem_init(&core->sem_job_asignado, 0, 0);
    pthread_mutex_init(&core->mutex_envio, NULL);
    pthread_mutex_lock(&mutex_cores);
    list_add(cores, core);
    pthread_mutex_unlock(&mutex_cores);

    sem_post(&sem_cores_libres);   // hay un Core libre más
    return core;
}

static bool core_esta_libre(void* elemento) {
    t_core* core = elemento;
    return core->job_actual == NULL;
}

t_core* cores_esperar_libre(void) {
    sem_wait(&sem_cores_libres);

    pthread_mutex_lock(&mutex_cores);
    t_core* core = list_find(cores, core_esta_libre);
    pthread_mutex_unlock(&mutex_cores);

    return core;
}

void core_asignar_job(t_core* core, t_job* job) {
    pthread_mutex_lock(&mutex_cores);
    core->job_actual = job;
    pthread_mutex_unlock(&mutex_cores);

    sem_post(&core->sem_job_asignado);
}

void core_desconectar(t_core* core) {
    pthread_mutex_lock(&mutex_cores);
    list_remove_element(cores, core);
    t_job* job = core->job_actual;
    pthread_mutex_unlock(&mutex_cores);

    if (job != NULL) {
        job_cambiar_estado(job, READY);
        // TODO check 3: pedirle a la Placa el deslockeo de las páginas del Job
    } else {
        sem_trywait(&sem_cores_libres);   
    }

    close(core->fd);
    pthread_mutex_destroy(&core->mutex_envio);
    sem_destroy(&core->sem_job_asignado);
    free(core);
}

void core_liberar(t_core* core) {
    pthread_mutex_lock(&mutex_cores);
    core->job_actual = NULL;
    pthread_mutex_unlock(&mutex_cores);

    sem_post(&sem_cores_libres);
}