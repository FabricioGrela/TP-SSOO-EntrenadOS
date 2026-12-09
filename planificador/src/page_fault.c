#include <stdlib.h>
#include "include/page_fault.h"
#include "include/cola_servicio.h"
#include "include/colas.h"
#include "include/largo_plazo.h"
#include "include/placa.h"

typedef struct {
    t_job* job;
    uint32_t nro_pagina;
} t_pedido_page_fault;

static t_cola_servicio* cola_page_faults;

static void atender_page_fault(void* arg) {
    t_pedido_page_fault* pedido = arg;
    t_job* job = pedido->job;

    if (placa_cargar_pagina(job->jid, pedido->nro_pagina)) {
        job_cambiar_estado(job, READY);
    } else {
        largo_plazo_finalizar_job(job, "ERROR_PLACA");
    }

    free(pedido);
}

void page_fault_init(void) {
    cola_page_faults = cola_servicio_crear(atender_page_fault);
}

void page_fault_registrar(t_job* job, uint32_t nro_pagina) {
    job->cant_page_faults++;
    job_cambiar_estado(job, BLOCKED);

    t_pedido_page_fault* pedido = malloc(sizeof(t_pedido_page_fault));
    pedido->job = job;
    pedido->nro_pagina = nro_pagina;
    cola_servicio_encolar(cola_page_faults, pedido);
}
