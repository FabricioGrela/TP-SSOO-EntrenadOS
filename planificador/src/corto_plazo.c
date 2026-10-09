#include "include/corto_plazo.h"
#include "include/colas.h"
#include "include/cores.h"

void* planificador_corto_plazo(void* arg) {
    while (1) {
        t_job* job = colas_esperar_ready();
        t_core* core = cores_esperar_libre();
        job_cambiar_estado(job, EXEC);
        core_asignar_job(core, job);
    }
    return NULL;
}