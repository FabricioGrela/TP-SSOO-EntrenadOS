#include <semaphore.h>
#include "include/largo_plazo.h"
#include "include/colas.h"
#include <commons/log.h>
#include "include/job.h"

extern t_log* logger;
static sem_t sem_multiprogramacion;

void largo_plazo_init(int grado_multiprogramacion) {
    sem_init(&sem_multiprogramacion, 0, grado_multiprogramacion);
}

void* planificador_largo_plazo(void* arg) {
    while (1) {
        t_job* job = colas_esperar_new();
        sem_wait(&sem_multiprogramacion);

        // TODO: pedirle a la Placa que cree el Job (JID + path)

        job_cambiar_estado(job, READY);
    }
    return NULL;
}

void largo_plazo_finalizar_job(t_job* job, char* motivo) {
    job_cambiar_estado(job, EXIT);

    log_info(logger,
        "## (%u) finalizó su ejecución con motivo de %s. Estadísticas: "
        "Tiempo total: %ld ms - Tiempo en NEW: %ld ms - Tiempo en READY: %ld ms - "
        "Syscalls: %u - Page Faults: %u - Transiciones READY->EXEC: %u",
        job->jid, motivo,
        (long) temporal_gettime(job->tiempo_total),
        (long) temporal_gettime(job->tiempo_new),
        (long) temporal_gettime(job->tiempo_ready),
        job->cant_syscalls, job->cant_page_faults, job->cant_ready_a_exec);

    // TODO: avisarle a la Placa que finalice el Job

    colas_eliminar(job);
    job_destroy(job);

    sem_post(&sem_multiprogramacion);   // se libera un cupo
}