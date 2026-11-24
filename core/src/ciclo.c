#include "ciclo.h"
#include "mmu.h"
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
    RES_DEVUELTO,   // el Job ya se le devolvio al Planificador (page fault o syscall bloqueante)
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

// Espera la respuesta del Planificador a una syscall no bloqueante. Si llega
// una interrupcion para este Job no se puede atender todavia (falta la
// respuesta): se guarda como pendiente.
// Devuelve 0 si llego RESPUESTA_SYSCALL (con "valor" si trae un uint32 y
// valor != NULL), 1 si el Planificador respondio RESPUESTA_ERROR, y -1 si se
// perdio la conexion.
static int esperar_respuesta_syscall(t_core* core, uint32_t jid, uint32_t* valor) {
    while (1) {
        t_paquete* p = recibir_paquete(core->fd_planificador);
        if (p == NULL) return -1;

        op_code codigo = p->codigo_operacion;
        int resultado = -2;   // -2: todavia no llego la respuesta

        if (codigo == INTERRUPCION && p->buffer != NULL) {
            uint32_t jid_interrumpido = buffer_read_uint32(p->buffer);
            if (jid_interrumpido == jid) {
                log_info(core->logger, "## Interrupción recibida");
                interrupcion_pendiente = true;
            }
        } else if (codigo == RESPUESTA_SYSCALL) {
            if (valor != NULL && p->buffer != NULL && p->buffer->size >= sizeof(uint32_t)) {
                *valor = buffer_read_uint32(p->buffer);
            }
            resultado = 0;
        } else if (codigo == RESPUESTA_ERROR) {
            resultado = 1;
        }
        paquete_destroy(p);

        if (resultado != -2) return resultado;
    }
}

// ----------------------------------------------------------------------
// Devolucion del Job al Planificador
// ----------------------------------------------------------------------

// Arma la devolución con las funciones de mensajes.h, con el formato
// que espera el Planificador: JID, contexto, motivo (+ id de syscall).
static int devolver_job(t_core* core, uint32_t jid, t_motivo motivo, t_contexto* ctx) {
    if (motivo == MOTIVO_INTERRUPCION) {
        enviar_devolucion_interrupcion(core->fd_planificador, jid, ctx);
        return 0;
    }

    // EXIT (sin parametros)
    t_paquete* p = crear_devolucion_syscall(jid, ctx, SYSCALL_EXIT, 0);
    int enviados = enviar_paquete(p, core->fd_planificador);
    paquete_destroy(p);
    return enviados <= 0 ? -1 : 0;
}

// Page Fault: se liberan los locks que la instruccion ya hubiera tomado y se
// devuelve el Job SIN avanzar el PC (la instruccion se re-ejecuta al volver).
static t_resultado devolver_por_page_fault(t_core* core, uint32_t jid, t_contexto* ctx, uint32_t pagina) {
    if (core->hay_locks && mmu_deslockear(core, jid) == -1) return RES_ERROR;

    log_info(core->logger, "## JID: %u - Page Fault - Página: %u", jid, pagina);
    enviar_devolucion_page_fault(core->fd_planificador, jid, ctx, pagina);
    return RES_DEVUELTO;
}

// Syscall bloqueante sobre memoria: LOAD_BATCH (con nombre), LABEL y REPORT.
// Las paginas quedan lockeadas hasta que el Planificador pida el deslockeo.
static int devolver_syscall_memoria(t_core* core, uint32_t jid, t_contexto* ctx, t_syscall_id id,
                                    const char* nombre, uint32_t tamanio, t_tramo* tramos, uint32_t cant) {
    uint32_t tam_params = tam_parametros_tramos(cant);
    if (nombre != NULL) tam_params += sizeof(uint32_t) + strlen(nombre) + 1;

    t_paquete* p = crear_devolucion_syscall(jid, ctx, id, tam_params);
    if (nombre != NULL) buffer_add_string(p->buffer, (char*) nombre);
    buffer_add_tramos(p->buffer, tamanio, tramos, cant);

    int enviados = enviar_paquete(p, core->fd_planificador);
    paquete_destroy(p);

    core->hay_locks = false;   // el deslockeo lo hace el Planificador
    return enviados <= 0 ? -1 : 0;
}

// ----------------------------------------------------------------------
// Instrucciones de memoria
// ----------------------------------------------------------------------

static bool lleva_nombre(t_syscall_id id) {
    return id == SYSCALL_LOAD_BATCH || id == SYSCALL_SAVE_CHECKPOINT || id == SYSCALL_LOAD_CHECKPOINT;
}

// LOAD_BATCH nombre Pn Reg / LABEL Pn Reg / REPORT Pn Reg
static t_resultado ejecutar_syscall_memoria(t_core* core, uint32_t jid, t_contexto* ctx,
                                            char* tokens[], int n, t_syscall_id id) {
    const char* nombre = NULL;
    int i = 1;
    if (lleva_nombre(id)) {
        nombre = (n >= 2) ? tokens[1] : NULL;
        i = 2;
    }

    uint32_t* reg_dir = (n >= i + 2) ? registro(ctx, tokens[i]) : NULL;
    uint32_t tamanio = 0;
    if (reg_dir == NULL || (lleva_nombre(id) && nombre == NULL) ||
        valor_de(ctx, tokens[i + 1], &tamanio) == -1) {
        log_error(core->logger, "## JID: %u - Parametros invalidos en %s", jid, tokens[0]);
        return RES_CONTINUAR;
    }

    // Se traduce TODO el rango antes de devolver el Job
    t_tramo* tramos = NULL;
    uint32_t cant = 0, pagina = 0;
    t_res_mmu r = mmu_traducir(core, jid, *reg_dir, tamanio, &tramos, &cant, &pagina);
    if (r == MMU_PAGE_FAULT) return devolver_por_page_fault(core, jid, ctx, pagina);
    if (r == MMU_ERROR) return RES_ERROR;

    ctx->PC++;   // al volver, el Job sigue con la instruccion siguiente
    int e = devolver_syscall_memoria(core, jid, ctx, id, nombre, tamanio, tramos, cant);
    free(tramos);
    return e == -1 ? RES_ERROR : RES_DEVUELTO;
}

static t_resultado ejecutar_delete_checkpoint(t_core* core, uint32_t jid, t_contexto* ctx, char* tokens[], int n) {
    if (n < 2) {
        log_error(core->logger, "JID: %u - Parametros invalidos en DELETE_CHECKPOINT", jid);
        return RES_CONTINUAR;
    }
    ctx->PC++;
    enviar_devolucion_delete_checkpoint(core->fd_planificador, jid, ctx, tokens[1]);
    return RES_DEVUELTO;
}

static t_resultado ejecutar_alloc(t_core* core, uint32_t jid, t_contexto* ctx, char* tokens[], int n) {
    uint32_t* reg_dir = (n >= 3) ? registro(ctx, tokens[1]) : NULL;
    uint32_t tamanio;
    if (reg_dir == NULL || valor_de(ctx, tokens[2], &tamanio) == -1) {
        log_error(core->logger, "## JID: %u - Parametros invalidos en ALLOC", jid);
        return RES_CONTINUAR;
    }

    enviar_alloc(core->fd_planificador, jid, tamanio);

    uint32_t dir_logica = 0;
    int r = esperar_respuesta_syscall(core, jid, &dir_logica);
    if (r == -1) return RES_ERROR;
    if (r == 1) {
        // Sin espacio en el Offload: el Job no puede continuar
        log_warning(core->logger, "## JID: %u - ALLOC rechazado por la Placa, se finaliza el Job", jid);
        return RES_EXIT;
    }

    *reg_dir = dir_logica;
    return RES_CONTINUAR;
}

static t_resultado ejecutar_free(t_core* core, uint32_t jid, t_contexto* ctx, char* tokens[], int n) {
    uint32_t dir_logica;
    if (n < 2 || valor_de(ctx, tokens[1], &dir_logica) == -1) {
        log_error(core->logger, "## JID: %u - Parametros invalidos en FREE", jid);
        return RES_CONTINUAR;
    }

    enviar_free(core->fd_planificador, jid, dir_logica);
    int r = esperar_respuesta_syscall(core, jid, NULL);
    if (r == -1) return RES_ERROR;
    if (r == 1) log_warning(core->logger, "## JID: %u - FREE rechazado (dir. lógica %u)", jid, dir_logica);
    return RES_CONTINUAR;
}

// ----------------------------------------------------------------------
// Instrucciones de entrenamiento
// ----------------------------------------------------------------------

// FORWARD/BACKWARD Pesos Entrada/Activ. Salida/Grad. Acumulador
// UPDATE Gradientes Estado Pesos
// Los tres primeros parametros apuntan a un uint32 en memoria (E1, E2, E3).
static t_resultado ejecutar_entrenamiento(t_core* core, uint32_t jid, t_contexto* ctx,
                                          char* tokens[], int n) {
    const char* op = tokens[0];
    bool es_update = !strcmp(op, "UPDATE");

    if (n < (es_update ? 4 : 5)) {
        log_error(core->logger, "## JID: %u - Parametros invalidos en %s", jid, op);
        return RES_CONTINUAR;
    }

    uint32_t* acumulador = NULL;
    if (!es_update) acumulador = registro(ctx, tokens[4]);

    uint32_t* dir[3];
    for (int i = 0; i < 3; i++) dir[i] = registro(ctx, tokens[1 + i]);
    if (dir[0] == NULL || dir[1] == NULL || dir[2] == NULL || (!es_update && acumulador == NULL)) {
        log_error(core->logger, "## JID: %u - Parametros invalidos en %s", jid, op);
        return RES_CONTINUAR;
    }

    t_tramo* tramos[3] = { NULL, NULL, NULL };
    uint32_t cant[3] = { 0, 0, 0 };
    uint32_t pagina = 0;
    uint32_t e1 = ctx->E1, e2 = ctx->E2, e3 = ctx->E3;
    t_resultado res = RES_CONTINUAR;

    // 1) Traducir TODAS las direcciones antes de tocar memoria o registros
    t_res_mmu r = MMU_OK;
    for (int i = 0; i < 3 && r == MMU_OK; i++) {
        r = mmu_traducir(core, jid, *dir[i], sizeof(uint32_t), &tramos[i], &cant[i], &pagina);
    }

    if (r == MMU_PAGE_FAULT) {
        res = devolver_por_page_fault(core, jid, ctx, pagina);
        goto liberar;
    }
    if (r == MMU_ERROR) {
        res = RES_ERROR;
        goto liberar;
    }

    // 2) Leer solo lo que la instruccion consume
    if (mmu_leer(core, jid, tramos[0], cant[0], &e1) == -1 ||
        mmu_leer(core, jid, tramos[1], cant[1], &e2) == -1 ||
        (es_update && mmu_leer(core, jid, tramos[2], cant[2], &e3) == -1)) {
        res = RES_ERROR;
        goto liberar;
    }
    ctx->E1 = e1;
    ctx->E2 = e2;
    if (es_update) ctx->E3 = e3;

    // 3) Operar y 4) escribir solo lo modificado
    if (!strcmp(op, "FORWARD")) {
        *acumulador = *acumulador + ctx->E1 * ctx->E2;
        ctx->E3 = *acumulador;
        if (mmu_escribir(core, jid, tramos[2], cant[2], &ctx->E3) == -1) res = RES_ERROR;
    } else if (!strcmp(op, "BACKWARD")) {
        *acumulador = *acumulador - ctx->E1 * ctx->E2;
        ctx->E3 = *acumulador;
        if (mmu_escribir(core, jid, tramos[2], cant[2], &ctx->E3) == -1) res = RES_ERROR;
    } else {   // UPDATE
        ctx->E2 = (ctx->E2 + ctx->E1) / 2;
        ctx->E3 = ctx->E3 - ctx->E2;
        if (mmu_escribir(core, jid, tramos[1], cant[1], &ctx->E2) == -1 ||
            mmu_escribir(core, jid, tramos[2], cant[2], &ctx->E3) == -1) res = RES_ERROR;
    }

liberar:
    for (int i = 0; i < 3; i++) free(tramos[i]);
    return res;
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

    if (!strcmp(op, "FORWARD") || !strcmp(op, "BACKWARD") || !strcmp(op, "UPDATE")) {
        return ejecutar_entrenamiento(core, jid, ctx, tokens, n);
    }

    // Planificador que cree el Job, se espera su respuesta y se sigue ejecutando.
    if (!strcmp(op, "INIT_JOB")) {
        if (n < 2) {
            log_error(core->logger, "## JID: %u - Falta el archivo en INIT_JOB", jid);
            return RES_CONTINUAR;
        }
        enviar_init_job(core->fd_planificador, jid, tokens[1]);
        if (esperar_respuesta_syscall(core, jid, NULL) == -1) return RES_ERROR;
        return RES_CONTINUAR;
    }

    if (!strcmp(op, "ALLOC"))      return ejecutar_alloc(core, jid, ctx, tokens, n);
    if (!strcmp(op, "FREE"))       return ejecutar_free(core, jid, ctx, tokens, n);
    if (!strcmp(op, "LOAD_BATCH")) return ejecutar_syscall_memoria(core, jid, ctx, tokens, n, SYSCALL_LOAD_BATCH);
    if (!strcmp(op, "LABEL"))      return ejecutar_syscall_memoria(core, jid, ctx, tokens, n, SYSCALL_LABEL);
    if (!strcmp(op, "REPORT"))     return ejecutar_syscall_memoria(core, jid, ctx, tokens, n, SYSCALL_REPORT);

    if (!strcmp(op, "EXIT")) {
        return RES_EXIT;
    }

    if (!strcmp(op, "SAVE_CHECKPOINT"))   return ejecutar_syscall_memoria(core, jid, ctx, tokens, n, SYSCALL_SAVE_CHECKPOINT);
    if (!strcmp(op, "LOAD_CHECKPOINT"))   return ejecutar_syscall_memoria(core, jid, ctx, tokens, n, SYSCALL_LOAD_CHECKPOINT);
    if (!strcmp(op, "DELETE_CHECKPOINT")) return ejecutar_delete_checkpoint(core, jid, ctx, tokens, n);
    log_warning(core->logger, "## JID: %u - Instruccion %s no implementada todavia", jid, op);
    return RES_CONTINUAR;
}

// ----------------------------------------------------------------------
// Check Interrupt
// ----------------------------------------------------------------------

// Devuelve 1 si hay una interrupcion para este Job, 0 si no hay, -1 si se
// perdio la conexion con el Planificador. Nunca bloquea.
static int check_interrupt(t_core* core, uint32_t jid) {
    // Interrupción que llegó mientras se esperaba una syscall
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
    core->hay_locks = false;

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
            if (core->hay_locks && mmu_deslockear(core, jid) == -1) return -1;
            return devolver_job(core, jid, MOTIVO_SYSCALL, ctx);
        }

        if (res == RES_DEVUELTO) {
            return 0;   // page fault o syscall bloqueante: el Job ya volvio al Planificador
        }

        if (res == RES_ERROR) {
            log_error(core->logger, "## JID: %u - Se perdió una conexión (Planificador o Placa) durante la instrucción", jid);
            return -1;
        }

        // Fin de instruccion exitosa: se liberan las paginas que haya lockeado
        if (core->hay_locks && mmu_deslockear(core, jid) == -1) {
            log_error(core->logger, "## JID: %u - No se pudo deslockear las páginas en la Placa", jid);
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