#ifndef JOB_H
#define JOB_H

#include <stdint.h>
#include <stdbool.h>
#include <commons/temporal.h>
#include <commons/collections/list.h>
#include <utils/contexto.h>

typedef enum {
    NEW,
    READY,
    EXEC,
    BLOCKED,
    EXIT
} t_estado;

typedef struct {
    uint32_t jid;
    char* path;
    t_estado estado;
    t_contexto contexto;
    t_temporal* tiempo_total;
    t_temporal* tiempo_new;
    t_temporal* tiempo_ready;
    uint32_t cant_syscalls;
    uint32_t cant_page_faults;
    uint32_t cant_ready_a_exec;
    t_list* asignaciones;
    uint32_t memoria_actual;
    uint32_t memoria_maxima;
        bool sin_memoria;
} t_job;

t_job* job_create(char* path);
void job_destroy(t_job* job);
void job_registrar_alloc(t_job* job, uint32_t direccion_logica, uint32_t tamanio);
bool job_registrar_free(t_job* job, uint32_t direccion_logica);

#endif