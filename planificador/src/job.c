#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include "include/job.h"

static uint32_t proximo_jid = 0;
static pthread_mutex_t mutex_jid = PTHREAD_MUTEX_INITIALIZER;

static uint32_t generar_jid(void) {
    pthread_mutex_lock(&mutex_jid);
    uint32_t jid = proximo_jid;
    proximo_jid++;
    pthread_mutex_unlock(&mutex_jid);
    return jid;
}

t_job* job_create(char* path) {
    t_job* job = malloc(sizeof(t_job));

    job->jid = generar_jid();
    job->path = strdup(path);
    job->estado = NEW;

    job->contexto = (t_contexto){0};   // todos los registros en 0

    job->tiempo_total = temporal_create();
    job->tiempo_new   = temporal_create();
    job->tiempo_ready = temporal_create();
    temporal_stop(job->tiempo_ready);   // todavía no está en READY

    job->cant_syscalls     = 0;
    job->cant_page_faults  = 0;
    job->cant_ready_a_exec = 0;

    return job;
}

void job_destroy(t_job* job) {
    free(job->path);
    temporal_destroy(job->tiempo_total);
    temporal_destroy(job->tiempo_new);
    temporal_destroy(job->tiempo_ready);
    free(job);
}