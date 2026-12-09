#include <commons/log.h>
#include "include/tramos.h"
#include "include/placa.h"

extern t_log* logger;

static bool tramos_suman(t_job* job, t_tramo* tramos, uint32_t cant, uint32_t tamanio) {
    uint32_t suma = 0;
    for (uint32_t i = 0; i < cant; i++) {
        suma += tramos[i].tamanio;
    }
    if (suma != tamanio) {
        log_error(logger, "Los tramos del Job %u suman %u bytes y se pidieron %u", job->jid, suma, tamanio);
        return false;
    }
    return true;
}

bool tramos_escribir(t_job* job, t_tramo* tramos, uint32_t cant, uint32_t tamanio, void* datos) {
    if (!tramos_suman(job, tramos, cant, tamanio)) return false;

    uint32_t desplazamiento = 0;
    for (uint32_t i = 0; i < cant; i++) {
        log_info(logger, "## (%u) - Escritura - Dirección Física: %u - Tamaño: %u",
                 job->jid, tramos[i].dir_fisica, tramos[i].tamanio);

        if (!placa_escribir_memoria(job->jid, tramos[i].dir_fisica, tramos[i].tamanio,
                                    (char*) datos + desplazamiento)) {
            return false;
        }
        desplazamiento += tramos[i].tamanio;
    }
    return true;
}

bool tramos_leer(t_job* job, t_tramo* tramos, uint32_t cant, uint32_t tamanio, void* datos) {
    if (!tramos_suman(job, tramos, cant, tamanio)) return false;

    uint32_t desplazamiento = 0;
    for (uint32_t i = 0; i < cant; i++) {
        log_info(logger, "## (%u) - Lectura - Dirección Física: %u - Tamaño: %u",
                 job->jid, tramos[i].dir_fisica, tramos[i].tamanio);

        if (!placa_leer_memoria(job->jid, tramos[i].dir_fisica, tramos[i].tamanio,
                                (char*) datos + desplazamiento)) {
            return false;
        }
        desplazamiento += tramos[i].tamanio;
    }
    return true;
}
