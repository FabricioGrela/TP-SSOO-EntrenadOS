#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include "include/job.h"

typedef struct {
    uint32_t direccion_logica;
    uint32_t tamanio;
} t_asignacion;

static uint32_t proximo_jid = 0;
static pthread_mutex_t mutex_jid = PTHREAD_MUTEX_INITIALIZER;
static double estimacion_inicial = 0;
static double alfa = 0.5;

static uint32_t generar_jid(void) {
    pthread_mutex_lock(&mutex_jid);
    uint32_t jid = proximo_jid;
    proximo_jid++;
    pthread_mutex_unlock(&mutex_jid);
    return jid;
}

void job_configurar_hrrn(double estimacion, double alfa_config) {
    estimacion_inicial = estimacion;
    alfa = alfa_config;
}

t_job* job_create(char* path) {
    t_job* job = malloc(sizeof(t_job));

    job->jid = generar_jid();
    job->path = strdup(path);
    job->estado = NEW;
    contexto_inicializar(&job->contexto);

    job->tiempo_total = temporal_create();
    job->tiempo_new   = temporal_create();
    job->tiempo_ready = temporal_create();
    temporal_stop(job->tiempo_ready);
    job->espera_ready = temporal_create();
    job->estimacion   = estimacion_inicial;

    job->cant_syscalls     = 0;
    job->cant_page_faults  = 0;
    job->cant_ready_a_exec = 0;

    job->asignaciones   = list_create();
    job->memoria_actual = 0;
    job->memoria_maxima = 0;
    job->sin_memoria    = false;

    return job;
}

void job_destroy(t_job* job) {
    free(job->path);
    temporal_destroy(job->tiempo_total);
    temporal_destroy(job->tiempo_new);
    temporal_destroy(job->tiempo_ready);
    temporal_destroy(job->espera_ready);
    list_destroy_and_destroy_elements(job->asignaciones, free);
    free(job);
}

void job_registrar_alloc(t_job* job, uint32_t direccion_logica, uint32_t tamanio) {
    t_asignacion* asignacion = malloc(sizeof(t_asignacion));
    asignacion->direccion_logica = direccion_logica;
    asignacion->tamanio = tamanio;
    list_add(job->asignaciones, asignacion);

    job->memoria_actual += tamanio;
    if (job->memoria_actual > job->memoria_maxima) {
        job->memoria_maxima = job->memoria_actual;
    }
}

bool job_registrar_free(t_job* job, uint32_t direccion_logica) {
    for (int i = 0; i < list_size(job->asignaciones); i++) {
        t_asignacion* asignacion = list_get(job->asignaciones, i);
        if (asignacion->direccion_logica == direccion_logica) {
            job->memoria_actual -= asignacion->tamanio;
            list_remove(job->asignaciones, i);
            free(asignacion);
            return true;
        }
    }
    return false;
}

void job_registrar_rafaga(t_job* job, int64_t rafaga_ms) {
    job->estimacion = alfa * rafaga_ms + (1 - alfa) * job->estimacion;
}

double job_prioridad_hrrn(t_job* job) {
    double estimacion = job->estimacion > 0 ? job->estimacion : 1;
    return (temporal_gettime(job->espera_ready) + estimacion) / estimacion;
}
