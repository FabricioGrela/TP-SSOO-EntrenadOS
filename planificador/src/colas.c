#include <pthread.h>
#include <commons/log.h>
#include <commons/collections/list.h>
#include "include/colas.h"
#include <semaphore.h>

static sem_t sem_jobs_ready;
extern t_log* logger;
static sem_t sem_jobs_new;
static t_list* colas[5];
static pthread_mutex_t mutex_colas = PTHREAD_MUTEX_INITIALIZER;
static const char* nombre_estado[] = {"NEW", "READY", "EXEC", "BLOCKED", "EXIT"};

void colas_init(void) {
    for (int i = 0; i < 5; i++) {
        colas[i] = list_create();
    }
    sem_init(&sem_jobs_ready, 0, 0);
    sem_init(&sem_jobs_new, 0, 0);
}
void colas_agregar_nuevo(t_job* job) {
    pthread_mutex_lock(&mutex_colas);
    list_add(colas[NEW], job);
    log_info(logger, "## (%u) Se crea el Job - Estado: NEW", job->jid);
    sem_post(&sem_jobs_new);
    pthread_mutex_unlock(&mutex_colas);
}
t_job* colas_esperar_new(void) {
    sem_wait(&sem_jobs_new);

    pthread_mutex_lock(&mutex_colas);
    t_job* job = list_get(colas[NEW], 0);
    pthread_mutex_unlock(&mutex_colas);

    return job;
}
void job_cambiar_estado(t_job* job, t_estado nuevo) {
    pthread_mutex_lock(&mutex_colas);

    t_estado anterior = job->estado;

    list_remove_element(colas[anterior], job);
    list_add(colas[nuevo], job);
    job->estado = nuevo;

    // Cronómetros: se pausa el del estado que se deja, se reanuda el del que empieza
    if (anterior == NEW)   temporal_stop(job->tiempo_new);
    if (anterior == READY) temporal_stop(job->tiempo_ready);
    if (nuevo == READY){
         temporal_resume(job->tiempo_ready);
         sem_post(&sem_jobs_ready);

    }   
    if (nuevo == EXIT)     temporal_stop(job->tiempo_total);

    if (anterior == READY && nuevo == EXEC) job->cant_ready_a_exec++;

    log_info(logger, "## (%u) Pasa del estado %s al estado %s",
             job->jid, nombre_estado[anterior], nombre_estado[nuevo]);

    pthread_mutex_unlock(&mutex_colas);
}

t_job* colas_esperar_ready(void) {
    sem_wait(&sem_jobs_ready);

    pthread_mutex_lock(&mutex_colas);
    t_job* job = list_get(colas[READY], 0);
    pthread_mutex_unlock(&mutex_colas);

    return job;
}

void colas_eliminar(t_job* job) {
    pthread_mutex_lock(&mutex_colas);
    list_remove_element(colas[job->estado], job);
    pthread_mutex_unlock(&mutex_colas);
}