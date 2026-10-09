#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <unistd.h>
#include <pthread.h>
#include <semaphore.h>
#include <commons/collections/list.h>
#include <utils/mensajes.h>
#include "include/cores.h"
#include "include/colas.h"

static t_list* cores;
static pthread_mutex_t mutex_cores = PTHREAD_MUTEX_INITIALIZER;
static sem_t sem_cores_libres;

static bool es_rr;
static int quantum_ms;
static uint32_t generacion_global = 0;   // protegida por mutex_cores

typedef struct {
    uint32_t jid;
    uint32_t generacion;
} t_quantum_arg;

void cores_init(char* algoritmo, int quantum) {
    cores = list_create();
    sem_init(&sem_cores_libres, 0, 0);
    es_rr = strcmp(algoritmo, "RR") == 0;
    quantum_ms = quantum;
}

t_core* core_registrar(int fd) {
    t_core* core = malloc(sizeof(t_core));
    core->fd = fd;
    core->job_actual = NULL;
    core->generacion = 0;
    pthread_mutex_init(&core->mutex_envio, NULL);
    sem_init(&core->sem_job_asignado, 0, 0);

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
    generacion_global++;
    core->generacion = generacion_global;   // nueva ráfaga, número único
    pthread_mutex_unlock(&mutex_cores);

    sem_post(&core->sem_job_asignado);
}

void core_liberar(t_core* core) {
    pthread_mutex_lock(&mutex_cores);
    core->job_actual = NULL;
    pthread_mutex_unlock(&mutex_cores);

    sem_post(&sem_cores_libres);
}

// ---------------- Quantum ----------------

static void* hilo_quantum(void* arg) {
    t_quantum_arg datos = *(t_quantum_arg*) arg;
    free(arg);

    usleep(quantum_ms * 1000);

    // Al despertar, no se confía en nada: se busca si esa ráfaga sigue viva
    pthread_mutex_lock(&mutex_cores);
    for (int i = 0; i < list_size(cores); i++) {
        t_core* core = list_get(cores, i);
        if (core->job_actual != NULL
            && core->job_actual->jid == datos.jid
            && core->generacion == datos.generacion) {

            pthread_mutex_lock(&core->mutex_envio);
            enviar_interrupcion(core->fd, datos.jid);
            pthread_mutex_unlock(&core->mutex_envio);
            break;
        }
    }
    pthread_mutex_unlock(&mutex_cores);

    return NULL;
}

void core_lanzar_quantum(uint32_t jid, uint32_t generacion) {
    if (!es_rr) return;

    t_quantum_arg* arg = malloc(sizeof(t_quantum_arg));
    arg->jid = jid;
    arg->generacion = generacion;

    pthread_t hilo;
    pthread_create(&hilo, NULL, hilo_quantum, arg);
    pthread_detach(hilo);
}

// ---------------- Desconexión ----------------

void core_desconectar(t_core* core) {
    pthread_mutex_lock(&mutex_cores);
    list_remove_element(cores, core);
    t_job* job = core->job_actual;
    pthread_mutex_unlock(&mutex_cores);

    if (job != NULL) {
        job_cambiar_estado(job, READY);
        // TODO check 3: pedirle a la Placa el deslockeo de las páginas del Job
    } else {
        sem_trywait(&sem_cores_libres);   // estaba libre: descontar su lugar
    }

    close(core->fd);
    pthread_mutex_destroy(&core->mutex_envio);
    sem_destroy(&core->sem_job_asignado);
    free(core);
}