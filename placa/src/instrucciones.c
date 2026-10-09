#include "instrucciones.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <commons/collections/list.h>

typedef struct {
    uint32_t jid;
    t_list* lineas;   
} t_job_instrucciones;

static t_list* jobs = NULL;
static char* path_base = NULL;

// Varios hilos (Planificador y Cores) usan esta estructura a la vez.
static pthread_mutex_t mutex_jobs = PTHREAD_MUTEX_INITIALIZER;

// Llamar siempre con mutex_jobs tomado.
static t_job_instrucciones* buscar_job(uint32_t jid) {
    for (int i = 0; i < list_size(jobs); i++) {
        t_job_instrucciones* job = list_get(jobs, i);
        if (job->jid == jid) return job;
    }
    return NULL;
}

// Lee el archivo línea por línea. Cada línea es una instrucción; el número
// de instrucción (PC) es el índice de la línea. Se ignoran las líneas vacías.
static t_list* leer_archivo(char* ruta) {
    FILE* f = fopen(ruta, "r");
    if (f == NULL) return NULL;

    t_list* lineas = list_create();
    char* linea = NULL;
    size_t cap = 0;

    while (getline(&linea, &cap, f) != -1) {
        linea[strcspn(linea, "\r\n")] = '\0';
        if (linea[0] == '\0') continue;
        list_add(lineas, strdup(linea));
    }

    free(linea);
    fclose(f);
    return lineas;
}

void instrucciones_init(char* path) {
    path_base = strdup(path);
    jobs = list_create();
}

bool instrucciones_crear_job(uint32_t jid, char* nombre_archivo) {
    size_t largo = strlen(path_base) + strlen(nombre_archivo) + 2;
    char* ruta = malloc(largo);
    snprintf(ruta, largo, "%s/%s", path_base, nombre_archivo);

    t_list* lineas = leer_archivo(ruta);
    free(ruta);
    if (lineas == NULL) return false;

    pthread_mutex_lock(&mutex_jobs);

    if (buscar_job(jid) != NULL) {
        pthread_mutex_unlock(&mutex_jobs);
        list_destroy_and_destroy_elements(lineas, free);
        return false;
    }

    t_job_instrucciones* job = malloc(sizeof(t_job_instrucciones));
    job->jid = jid;
    job->lineas = lineas;
    list_add(jobs, job);

    pthread_mutex_unlock(&mutex_jobs);
    return true;
}

char* instrucciones_obtener(uint32_t jid, uint32_t pc) {
    char* copia = NULL;

    pthread_mutex_lock(&mutex_jobs);

    t_job_instrucciones* job = buscar_job(jid);
    if (job != NULL && pc < (uint32_t) list_size(job->lineas)) {
        copia = strdup(list_get(job->lineas, pc));
    }

    pthread_mutex_unlock(&mutex_jobs);
    return copia;
}

static void destruir_job(void* elemento) {
    t_job_instrucciones* job = elemento;
    list_destroy_and_destroy_elements(job->lineas, free);
    free(job);
}

bool instrucciones_finalizar_job(uint32_t jid) {
    pthread_mutex_lock(&mutex_jobs);
    t_job_instrucciones* job = buscar_job(jid);
    if (job != NULL) {
        list_remove_element(jobs, job);
    }
    pthread_mutex_unlock(&mutex_jobs);

    if (job == NULL) return false;

    destruir_job(job);
    return true;
}

void instrucciones_destroy(void) {
    list_destroy_and_destroy_elements(jobs, destruir_job);
    free(path_base);
}