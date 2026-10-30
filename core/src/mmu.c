#include "mmu.h"
#include <stdlib.h>
#include <utils/buffer.h>
#include <utils/paquete.h>

// 0 = marco obtenido (queda lockeado), 1 = page fault, -1 = error
static int pedir_marco(t_core* core, uint32_t jid, uint32_t pagina, uint32_t* marco) {
    t_paquete* pedido = paquete_create(OBTENER_MARCO);
    pedido->buffer = buffer_create(2 * sizeof(uint32_t));
    buffer_add_uint32(pedido->buffer, jid);
    buffer_add_uint32(pedido->buffer, pagina);
    int enviados = enviar_paquete(pedido, core->fd_placa);
    paquete_destroy(pedido);
    if (enviados <= 0) return -1;

    t_paquete* r = recibir_paquete(core->fd_placa);
    if (r == NULL) return -1;

    int resultado = -1;
    if (r->codigo_operacion == RESPUESTA_OK && r->buffer != NULL) {
        *marco = buffer_read_uint32(r->buffer);
        resultado = 0;
    } else if (r->codigo_operacion == RESPUESTA_PAGE_FAULT) {
        resultado = 1;
    }
    paquete_destroy(r);
    return resultado;
}

t_res_mmu mmu_traducir(t_core* core, uint32_t jid, uint32_t dir_logica, uint32_t tamanio,
                       t_tramo** tramos_out, uint32_t* cant_out, uint32_t* pagina_fault) {
    *tramos_out = NULL;
    *cant_out = 0;
    if (tamanio == 0) return MMU_OK;

    uint32_t tp = core->tam_pagina;
    t_tramo* tramos = malloc((tamanio / tp + 2) * sizeof(t_tramo));
    uint32_t cant = 0;
    uint32_t actual = dir_logica;
    uint32_t restante = tamanio;

    while (restante > 0) {
        uint32_t nro_pagina = actual / tp;                 // floor(dir_logica / tam_pagina)
        uint32_t desplazamiento = actual % tp;
        uint32_t en_pagina = tp - desplazamiento;          // lo que entra en esta pagina
        uint32_t bytes = restante < en_pagina ? restante : en_pagina;

        uint32_t marco = 0;
        int r = pedir_marco(core, jid, nro_pagina, &marco);
        if (r == 1) {
            *pagina_fault = nro_pagina;
            free(tramos);
            return MMU_PAGE_FAULT;
        }
        if (r == -1) {
            free(tramos);
            return MMU_ERROR;
        }
        core->hay_locks = true;

        tramos[cant].dir_fisica = marco * tp + desplazamiento;
        tramos[cant].tamanio = bytes;
        cant++;

        actual += bytes;
        restante -= bytes;
    }

    *tramos_out = tramos;
    *cant_out = cant;
    return MMU_OK;
}

int mmu_leer(t_core* core, uint32_t jid, t_tramo* tramos, uint32_t cant, void* destino) {
    uint32_t off = 0;
    for (uint32_t i = 0; i < cant; i++) {
        log_info(core->logger, "## JID: %u - Acción: Lectura - Dirección Física: %u - Tamaño: %u",
                 jid, tramos[i].dir_fisica, tramos[i].tamanio);

        t_paquete* pedido = paquete_create(LEER_DATOS);
        pedido->buffer = buffer_create(3 * sizeof(uint32_t));
        buffer_add_uint32(pedido->buffer, jid);
        buffer_add_uint32(pedido->buffer, tramos[i].dir_fisica);
        buffer_add_uint32(pedido->buffer, tramos[i].tamanio);
        int enviados = enviar_paquete(pedido, core->fd_placa);
        paquete_destroy(pedido);
        if (enviados <= 0) return -1;

        t_paquete* r = recibir_paquete(core->fd_placa);
        if (r == NULL) return -1;

        int ok = 0;
        if (r->codigo_operacion == RESPUESTA_OK && r->buffer != NULL) {
            uint32_t recibido = buffer_read_uint32(r->buffer);
            if (recibido == tramos[i].tamanio) {
                buffer_read(r->buffer, (char*) destino + off, recibido);
                ok = 1;
            }
        }
        paquete_destroy(r);
        if (!ok) return -1;
        off += tramos[i].tamanio;
    }
    return 0;
}

int mmu_escribir(t_core* core, uint32_t jid, t_tramo* tramos, uint32_t cant, const void* origen) {
    uint32_t off = 0;
    for (uint32_t i = 0; i < cant; i++) {
        log_info(core->logger, "## JID: %u - Acción: Escritura - Dirección Física: %u - Tamaño: %u",
                 jid, tramos[i].dir_fisica, tramos[i].tamanio);

        t_paquete* pedido = paquete_create(ESCRIBIR_DATOS);
        pedido->buffer = buffer_create(3 * sizeof(uint32_t) + tramos[i].tamanio);
        buffer_add_uint32(pedido->buffer, jid);
        buffer_add_uint32(pedido->buffer, tramos[i].dir_fisica);
        buffer_add_uint32(pedido->buffer, tramos[i].tamanio);
        buffer_add(pedido->buffer, (char*) origen + off, tramos[i].tamanio);
        int enviados = enviar_paquete(pedido, core->fd_placa);
        paquete_destroy(pedido);
        if (enviados <= 0) return -1;

        t_paquete* r = recibir_paquete(core->fd_placa);
        if (r == NULL) return -1;
        int ok = (r->codigo_operacion == RESPUESTA_OK);
        paquete_destroy(r);
        if (!ok) return -1;
        off += tramos[i].tamanio;
    }
    return 0;
}

int mmu_deslockear(t_core* core, uint32_t jid) {
    t_paquete* pedido = paquete_create(DESLOCKEAR_PAGINAS);
    pedido->buffer = buffer_create(sizeof(uint32_t));
    buffer_add_uint32(pedido->buffer, jid);
    int enviados = enviar_paquete(pedido, core->fd_placa);
    paquete_destroy(pedido);
    if (enviados <= 0) return -1;

    t_paquete* r = recibir_paquete(core->fd_placa);
    if (r == NULL) return -1;
    int ok = (r->codigo_operacion == RESPUESTA_OK);
    paquete_destroy(r);

    core->hay_locks = false;
    return ok ? 0 : -1;
}