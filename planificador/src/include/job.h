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
    t_temporal* espera_ready;
    double estimacion;
    uint32_t cant_syscalls;
    uint32_t cant_page_faults;
    uint32_t cant_ready_a_exec;
    t_list* asignaciones;
    uint32_t memoria_actual;
    uint32_t memoria_maxima;
    bool sin_memoria;
} t_job;

void job_configurar_hrrn(double estimacion_inicial, double alfa);
t_job* job_create(char* path);
void job_destroy(t_job* job);
void job_registrar_alloc(t_job* job, uint32_t direccion_logica, uint32_t tamanio);
bool job_registrar_free(t_job* job, uint32_t direccion_logica);
void job_registrar_rafaga(t_job* job, int64_t rafaga_ms);
double job_prioridad_hrrn(t_job* job);

#endif
