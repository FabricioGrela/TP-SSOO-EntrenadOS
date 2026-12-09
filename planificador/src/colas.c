#include <pthread.h>
#include <semaphore.h>
#include <commons/log.h>
#include <commons/collections/list.h>
#include "include/colas.h"

extern t_log* logger;

static t_list* colas[5];
static pthread_mutex_t mutex_colas = PTHREAD_MUTEX_INITIALIZER;
static sem_t sem_jobs_ready;
static sem_t sem_jobs_new;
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

    if (anterior == NEW)   temporal_stop(job->tiempo_new);
    if (anterior == READY) temporal_stop(job->tiempo_ready);
    if (nuevo == READY) {
        temporal_resume(job->tiempo_ready);
        temporal_destroy(job->espera_ready);
        job->espera_ready = temporal_create();
        sem_post(&sem_jobs_ready);
    }
    if (nuevo == EXIT) temporal_stop(job->tiempo_total);

    if (anterior == READY && nuevo == EXEC) job->cant_ready_a_exec++;

    log_info(logger, "## (%u) Pasa del estado %s al estado %s",
             job->jid, nombre_estado[anterior], nombre_estado[nuevo]);

    pthread_mutex_unlock(&mutex_colas);
}

void colas_esperar_ready(void) {
    sem_wait(&sem_jobs_ready);
}

static t_job* elegir_hrrn(void) {
    t_job* elegido = NULL;
    double mejor = -1;

    for (int i = 0; i < list_size(colas[READY]); i++) {
        t_job* job = list_get(colas[READY], i);
        double prioridad = job_prioridad_hrrn(job);

        log_info(logger, "## (%u) - Prioridad HRRN calculada: %.2f - Estimación próxima ráfaga: %.0f",
                 job->jid, prioridad, job->estimacion);

        if (prioridad > mejor) {
            mejor = prioridad;
            elegido = job;
        }
    }
    return elegido;
}

t_job* colas_elegir_ready(bool hrrn) {
    pthread_mutex_lock(&mutex_colas);
    t_job* job = hrrn ? elegir_hrrn() : list_get(colas[READY], 0);
    pthread_mutex_unlock(&mutex_colas);
    return job;
}

void colas_eliminar(t_job* job) {
    pthread_mutex_lock(&mutex_colas);
    list_remove_element(colas[job->estado], job);
    pthread_mutex_unlock(&mutex_colas);
}
