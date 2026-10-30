#ifndef CORE_CICLO_H_
#define CORE_CICLO_H_

#include <stdint.h>
#include <stdbool.h>
#include <commons/log.h>
#include <utils/contexto.h>

typedef struct {
    int fd_planificador;
    int fd_placa;
    t_log* logger;
    uint32_t tam_pagina;   // TAM_PAGINA de core.config (debe coincidir con la Placa)
    bool hay_locks;        // la instruccion en curso dejo paginas lockeadas en la Placa
} t_core;

/**
 * Ejecuta el ciclo de instruccion (Fetch, Decode, Execute, Check Interrupt)
 * sobre el Job indicado hasta que haya que devolverlo al Planificador
 * (EXIT, syscall bloqueante, page fault o interrupcion). El contexto se va
 * actualizando in place y se devuelve al Planificador antes de retornar.
 *
 * Devuelve 0 si el Job fue devuelto correctamente, -1 si se perdio la
 * conexion con el Planificador o con la Placa.
 */
int ejecutar_job(t_core* core, uint32_t jid, t_contexto* ctx);

#endif