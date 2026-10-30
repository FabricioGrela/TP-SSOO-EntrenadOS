#ifndef CORE_MMU_H_
#define CORE_MMU_H_

#include <stdint.h>
#include <utils/mensajes.h>
#include "ciclo.h"

typedef enum {
    MMU_OK,
    MMU_PAGE_FAULT,
    MMU_ERROR          // error de conexion o pedido invalido
} t_res_mmu;

/**
 * Traduce el rango logico [dir_logica, dir_logica + tamanio) a tramos fisicos,
 * uno por pagina involucrada. Cada pagina obtenida queda lockeada en la Placa
 * (core->hay_locks = true). Si alguna pagina no es residente devuelve
 * MMU_PAGE_FAULT y deja su numero en *pagina_fault. Quien llama debe hacer
 * free(*tramos) (puede ser NULL si tamanio == 0).
 */
t_res_mmu mmu_traducir(t_core* core, uint32_t jid, uint32_t dir_logica, uint32_t tamanio,
                       t_tramo** tramos, uint32_t* cant, uint32_t* pagina_fault);

// Lee los tramos (en orden) y los concatena en "destino". 0 ok, -1 error.
int mmu_leer(t_core* core, uint32_t jid, t_tramo* tramos, uint32_t cant, void* destino);

// Escribe "origen" repartido en los tramos (en orden). 0 ok, -1 error.
int mmu_escribir(t_core* core, uint32_t jid, t_tramo* tramos, uint32_t cant, const void* origen);

// Pide a la Placa que libere el lock de las paginas del Job. 0 ok, -1 error.
int mmu_deslockear(t_core* core, uint32_t jid);

#endif