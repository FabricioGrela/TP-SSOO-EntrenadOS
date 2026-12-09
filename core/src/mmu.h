#ifndef CORE_MMU_H_
#define CORE_MMU_H_

#include <stdint.h>
#include <utils/mensajes.h>
#include "ciclo.h"

typedef enum {
    MMU_OK,
    MMU_PAGE_FAULT,
    MMU_ERROR
} t_res_mmu;

t_res_mmu mmu_traducir(t_core* core, uint32_t jid, uint32_t dir_logica, uint32_t tamanio,
                       t_tramo** tramos, uint32_t* cant, uint32_t* pagina_fault);

int mmu_leer(t_core* core, uint32_t jid, t_tramo* tramos, uint32_t cant, void* destino);

int mmu_escribir(t_core* core, uint32_t jid, t_tramo* tramos, uint32_t cant, const void* origen);

int mmu_deslockear(t_core* core, uint32_t jid);

#endif
