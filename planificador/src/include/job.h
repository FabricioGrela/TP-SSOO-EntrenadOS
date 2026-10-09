#ifndef JOB_H
#define JOB_H

#include <stdint.h>
#include <commons/temporal.h>
#include <utils/contexto.h>

typedef enum {
    NEW,
    READY,
    EXEC,
    BLOCKED,
    EXIT
} t_estado;

typedef struct {
    // Identificación
    uint32_t jid;
    char* path;

    // Estado
    t_estado estado;

    // Ejecución
    t_contexto contexto;

    // Métricas de tiempo
    t_temporal* tiempo_total;
    t_temporal* tiempo_new;
    t_temporal* tiempo_ready;

    // Métricas de contadores
    uint32_t cant_syscalls;
    uint32_t cant_page_faults;
    uint32_t cant_ready_a_exec;
} t_job;

t_job* job_create(char* path);
void job_destroy(t_job* job);

#endif