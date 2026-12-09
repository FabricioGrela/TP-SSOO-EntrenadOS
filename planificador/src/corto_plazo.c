#include <string.h>
#include <stdbool.h>
#include "include/corto_plazo.h"
#include "include/colas.h"
#include "include/cores.h"

static bool es_hrrn = false;

void corto_plazo_init(char* algoritmo) {
    es_hrrn = strcmp(algoritmo, "HRRN") == 0;
}

void* planificador_corto_plazo(void* arg) {
    while (1) {
        colas_esperar_ready();
        t_core* core = cores_esperar_libre();
        t_job* job = colas_elegir_ready(es_hrrn);
        job_cambiar_estado(job, EXEC);
        core_asignar_job(core, job);
    }
    return NULL;
}
