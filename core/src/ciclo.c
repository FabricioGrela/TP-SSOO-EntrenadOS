#include "ciclo.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <ctype.h>
#include <poll.h>
#include <utils/buffer.h>
#include <utils/paquete.h>
#include <utils/mensajes.h>

#define MAX_TOKENS 6

typedef enum {
    RES_CONTINUAR,
    RES_EXIT,
    RES_ERROR      
} t_resultado;


static bool interrupcion_pendiente = false;

// ----------------------------------------------------------------------
// Registros
// ----------------------------------------------------------------------

static uint32_t* registro(t_contexto* ctx, const char* nombre) {
    if (!strcmp(nombre, "PC")) return &ctx->PC;
    if (!strcmp(nombre, "P0")) return &ctx->P0;
    if (!strcmp(nombre, "P1")) return &ctx->P1;
    if (!strcmp(nombre, "P2")) return &ctx->P2;
    if (!strcmp(nombre, "P3")) return &ctx->P3;
    if (!strcmp(nombre, "P4")) return &ctx->P4;
    if (!strcmp(nombre, "P5")) return &ctx->P5;
    if (!strcmp(nombre, "AX")) return &ctx->AX;
    if (!strcmp(nombre, "BX")) return &ctx->BX;
    if (!strcmp(nombre, "CX")) return &ctx->CX;
    if (!strcmp(nombre, "DX")) return &ctx->DX;
    if (!strcmp(nombre, "E1")) return &ctx->E1;
    if (!strcmp(nombre, "E2")) return &ctx->E2;
    if (!strcmp(nombre, "E3")) return &ctx->E3;
    return NULL;
}

// El valor de un parametro puede ser un numero o el contenido de otro registro.
static int valor_de(t_contexto* ctx, const char* token, uint32_t* out) {
    if (isdigit((unsigned char) token[0])) {
        *out = (uint32_t) strtoul(token, NULL, 10);
        return 0;
    }
    uint32_t* reg = registro(ctx, token);
    if (reg == NULL) return -1;
    *out = *reg;
    return 0;
}

// ----------------------------------------------------------------------
// Fetch
// ----------------------------------------------------------------------

// Pide a la Placa la instruccion numero "pc" del Job. NULL si falla la conexion.
static char* fetch(t_core* core, uint32_t jid, uint32_t pc) {
    log_info(core->logger, "## JID: %u - FETCH - Program Counter: %u", jid, pc);

    t_paquete* pedido = paquete_create(FETCH_INSTRUCCION);
    pedido->buffer = buffer_create(2 * sizeof(uint32_t));
    buffer_add_uint32(pedido->buffer, jid);
    buffer_add_uint32(pedido->buffer, pc);
    int enviados = enviar_paquete(pedido, core->fd_placa);
    paquete_destroy(pedido);
    if (enviados <= 0) return NULL;

    t_paquete* respuesta = recibir_paquete(core->fd_placa);
    if (respuesta == NULL) return NULL;

    char* instruccion = NULL;
    if (respuesta->codigo_operacion == INSTRUCCION && respuesta->buffer != NULL) {
        instruccion = buffer_read_string(respuesta->buffer);
    }
    paquete_destroy(respuesta);
    return instruccion;
}

// ----------------------------------------------------------------------
// Syscalls no bloqueantes
// ----------------------------------------------------------------------

// una interrupción para este Job, no se puede atender todavía (falta la
// respuesta): se guarda como pendiente. Devuelve -1 si se perdió la conexión.
static int esperar_respuesta_syscall(t_core* core, uint32_t jid) {
    while (1) {
        t_paquete* p = recibir_paquete(core->fd_planificador);
        if (p == NULL) return -1;

        op_code codigo = p->codigo_operacion;

        if (codigo == INTERRUPCION && p->buffer != NULL) {
            uint32_t jid_interrumpido = buffer_read_uint32(p->buffer);
            if (jid_interrumpido == jid) {
                log_info(core->logger, "## Interrupción recibida");
                interrupcion_pendiente = true;
            }
        }
        paquete_destroy(p);

        if (codigo == RESPUESTA_SYSCALL) return 0;
    }
}

// ----------------------------------------------------------------------
// Decode + Execute
// ----------------------------------------------------------------------

static int tokenizar(char* linea, char* tokens[]) {
    int n = 0;
    char* save = NULL;
    for (char* t = strtok_r(linea, " \t\r\n", &save); t != NULL && n < MAX_TOKENS;
         t = strtok_r(NULL, " \t\r\n", &save)) {
        tokens[n++] = t;
    }
    return n;
}

// Ejecuta una instruccion ya decodificada. Pone *pc_modificado en 1 si la
// instruccion toco el PC (en ese caso no se le suma 1 al final del ciclo).
static t_resultado ejecutar_instruccion(t_core* core, uint32_t jid, t_contexto* ctx,
                                        char* tokens[], int n, int* pc_modificado) {
    const char* op = tokens[0];

    if (!strcmp(op, "NOOP")) {
        return RES_CONTINUAR;
    }

    if (!strcmp(op, "SET") || !strcmp(op, "SUM") || !strcmp(op, "SUB")) {
        uint32_t* destino = (n >= 3) ? registro(ctx, tokens[1]) : NULL;
        uint32_t valor;
        if (destino == NULL || valor_de(ctx, tokens[2], &valor) == -1) {
            log_error(core->logger, "## JID: %u - Parametros invalidos en %s", jid, op);
            return RES_CONTINUAR;
        }
        if (!strcmp(op, "SET")) *destino = valor;
        else if (!strcmp(op, "SUM")) *destino += valor;
        else *destino -= valor;

        if (destino == &ctx->PC) *pc_modificado = 1;
        return RES_CONTINUAR;
    }

    if (!strcmp(op, "JNZ")) {
        uint32_t* reg = (n >= 3) ? registro(ctx, tokens[1]) : NULL;
        if (reg == NULL) {
            log_error(core->logger, "## JID: %u - Parametros invalidos en JNZ", jid);
            return RES_CONTINUAR;
        }
        if (*reg != 0) {
            ctx->PC = (uint32_t) strtoul(tokens[2], NULL, 10);
            *pc_modificado = 1;
        }
        return RES_CONTINUAR;
    }

    // Planificador que cree el Job, se espera su respuesta y se sigue ejecutando.
    if (!strcmp(op, "INIT_JOB")) {
        if (n < 2) {
            log_error(core->logger, "## JID: %u - Falta el archivo en INIT_JOB", jid);
            return RES_CONTINUAR;
        }
        enviar_init_job(core->fd_planificador, jid, tokens[1]);
        if (esperar_respuesta_syscall(core, jid) == -1) return RES_ERROR;
        return RES_CONTINUAR;
    }

    if (!strcmp(op, "EXIT")) {
        return RES_EXIT;
    }

    // FORWARD, BACKWARD, UPDATE y el resto de las syscalls llegan en checks posteriores.
    log_warning(core->logger, "## JID: %u - Instruccion %s no implementada todavia", jid, op);
    return RES_CONTINUAR;
}

// ----------------------------------------------------------------------
// Devolucion del Job y Check Interrupt
// ----------------------------------------------------------------------

// Arma la devolución con las funciones de mensajes.h, con el formato
// que espera el Planificador: JID, contexto, motivo (+ id de syscall).
static int devolver_job(t_core* core, uint32_t jid, t_motivo motivo, t_contexto* ctx) {
    if (motivo == MOTIVO_INTERRUPCION) {
        enviar_devolucion_interrupcion(core->fd_planificador, jid, ctx);
        return 0;
    }

    // Por ahora la unica syscall que devuelve el Job es EXIT (sin parametros)
    t_paquete* p = crear_devolucion_syscall(jid, ctx, SYSCALL_EXIT, 0);
    int enviados = enviar_paquete(p, core->fd_planificador);
    paquete_destroy(p);
    return enviados <= 0 ? -1 : 0;
}

// Devuelve 1 si hay una interrupcion para este Job, 0 si no hay, -1 si se
// perdio la conexion con el Planificador. Nunca bloquea.
static int check_interrupt(t_core* core, uint32_t jid) {
    // AGREGADO: interrupción que llegó mientras se esperaba una syscall
    if (interrupcion_pendiente) {
        interrupcion_pendiente = false;
        return 1;
    }

    struct pollfd pfd = { .fd = core->fd_planificador, .events = POLLIN, .revents = 0 };

    while (poll(&pfd, 1, 0) > 0) {
        t_paquete* p = recibir_paquete(core->fd_planificador);
        if (p == NULL) return -1;

        int interrumpido = 0;
        if (p->codigo_operacion == INTERRUPCION && p->buffer != NULL) {
            uint32_t jid_interrumpido = buffer_read_uint32(p->buffer);
            // Una interrupcion de un Job que ya no esta en este Core (llego tarde) se descarta.
            if (jid_interrumpido == jid) interrumpido = 1;
        }
        paquete_destroy(p);

        if (interrumpido) {
            log_info(core->logger, "## Interrupción recibida");
            return 1;
        }
        pfd.revents = 0;
    }
    return 0;
}

// ----------------------------------------------------------------------
// Ciclo de instruccion
// ----------------------------------------------------------------------

int ejecutar_job(t_core* core, uint32_t jid, t_contexto* ctx) {
    interrupcion_pendiente = false;   

    while (1) {
        // FETCH
        char* instruccion = fetch(core, jid, ctx->PC);
        if (instruccion == NULL) {
            log_error(core->logger, "## JID: %u - No se pudo obtener la instruccion (Placa desconectada)", jid);
            return -1;
        }

        // DECODE
        char* copia = strdup(instruccion);
        char* tokens[MAX_TOKENS];
        int n = tokenizar(copia, tokens);
        if (n == 0) {
            free(copia);
            free(instruccion);
            ctx->PC++;
            continue;
        }

        char* params = strchr(instruccion, ' ');
        params = (params != NULL) ? params + 1 : "";
        log_info(core->logger, "## JID: %u - Ejecutando: %s - %s", jid, tokens[0], params);

        // EXECUTE
        int pc_modificado = 0;
        t_resultado res = ejecutar_instruccion(core, jid, ctx, tokens, n, &pc_modificado);
        free(copia);
        free(instruccion);

        if (res == RES_EXIT) {
            return devolver_job(core, jid, MOTIVO_SYSCALL, ctx);
        }

        if (res == RES_ERROR) {   // AGREGADO
            log_error(core->logger, "## JID: %u - Se perdió la conexión con el Planificador durante una syscall", jid);
            return -1;
        }

        if (!pc_modificado) ctx->PC++;

        // CHECK INTERRUPT
        int interrupcion = check_interrupt(core, jid);
        if (interrupcion == -1) return -1;
        if (interrupcion == 1) {
            return devolver_job(core, jid, MOTIVO_INTERRUPCION, ctx);
        }
    }
}