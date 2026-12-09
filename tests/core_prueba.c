#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <unistd.h>
#include <sys/socket.h>
#include <commons/log.h>
#include <utils/conexion.h>
#include <utils/paquete.h>
#include <utils/mensajes.h>

#define DURACION_INSTRUCCION_MS  100
#define INSTRUCCIONES_HASTA_EXIT 20
#define PC_DEL_PAGE_FAULT        3
#define PAGINA_DEL_PAGE_FAULT    7
#define MAX_JOBS                 64

static uint32_t page_faults_hechos[MAX_JOBS];
static char* escenario = "";

static bool hay_mensaje(int fd) {
    char byte;
    return recv(fd, &byte, 1, MSG_PEEK | MSG_DONTWAIT) > 0;
}

static bool check_interrupt(int fd, uint32_t jid, t_log* logger) {
    while (hay_mensaje(fd)) {
        t_paquete* paquete = recibir_paquete(fd);
        if (paquete == NULL) return false;

        if (paquete->codigo_operacion == INTERRUPCION) {
            uint32_t jid_interrupcion = leer_interrupcion(paquete);
            paquete_destroy(paquete);

            if (jid_interrupcion == jid) {
                log_info(logger, "## Interrupción recibida");
                return true;
            }
            log_info(logger, "Interrupción descartada (era para JID %u, ejecuta JID %u)",
                     jid_interrupcion, jid);
        } else {
            log_warning(logger, "Mensaje inesperado - Opcode: %d", paquete->codigo_operacion);
            paquete_destroy(paquete);
        }
    }
    return false;
}

static t_paquete* esperar_respuesta(int fd, uint32_t jid, t_log* logger, bool* interrupcion_pendiente) {
    while (1) {
        t_paquete* paquete = recibir_paquete(fd);
        if (paquete == NULL) return NULL;

        if (paquete->codigo_operacion != INTERRUPCION) {
            return paquete;
        }

        if (leer_interrupcion(paquete) == jid) {
            log_info(logger, "## Interrupción recibida");
            log_info(logger, "Llegó mientras esperaba la syscall: queda pendiente");
            *interrupcion_pendiente = true;
        }
        paquete_destroy(paquete);
    }
}

static char* init_job_para(uint32_t jid, uint32_t pc) {
    if (jid != 0) return NULL;
    if (strcmp(escenario, "hrrn") == 0) {
        return (pc == 1 || pc == 2) ? "job_hijo" : NULL;
    }
    if (pc == 2) return "job_hijo";
    if (pc == 5) return "inexistente";
    return NULL;
}

static bool toca_page_fault(uint32_t jid, uint32_t pc) {
    if (strcmp(escenario, "hrrn") == 0) {
        return jid == 0 ? pc == 18 : (pc > 0 && pc % 3 == 0);
    }
    return pc == PC_DEL_PAGE_FAULT && page_faults_hechos[jid] == 0;
}

static bool debe_hacer_page_fault(uint32_t jid, uint32_t pc) {
    if (jid >= MAX_JOBS || pc >= 32 || (page_faults_hechos[jid] & (1u << pc))) return false;
    if (!toca_page_fault(jid, pc)) return false;
    page_faults_hechos[jid] |= 1u << pc;
    return true;
}

static bool pedir_alloc(int fd, uint32_t jid, uint32_t tamanio, uint32_t* destino,
                        t_log* logger, bool* interrupcion_pendiente) {
    log_info(logger, "Job %u pide ALLOC de %u bytes", jid, tamanio);
    enviar_alloc(fd, jid, tamanio);

    t_paquete* respuesta = esperar_respuesta(fd, jid, logger, interrupcion_pendiente);
    if (respuesta == NULL) return false;

    bool ok = respuesta->codigo_operacion == RESPUESTA_SYSCALL;
    if (ok) {
        *destino = leer_respuesta_valor(respuesta);
        log_info(logger, "Job %u recibió la dirección %u", jid, *destino);
    } else {
        log_info(logger, "Job %u: ALLOC rechazado", jid);
    }
    paquete_destroy(respuesta);
    return ok;
}

static void pedir_free(int fd, uint32_t jid, uint32_t direccion, t_log* logger, bool* interrupcion_pendiente) {
    log_info(logger, "Job %u pide FREE de la dirección %u", jid, direccion);
    enviar_free(fd, jid, direccion);

    t_paquete* respuesta = esperar_respuesta(fd, jid, logger, interrupcion_pendiente);
    if (respuesta != NULL) paquete_destroy(respuesta);
}

static bool ejecutar_memoria(int fd, uint32_t jid, t_contexto* ctx, t_log* logger, bool* interrupcion_pendiente) {
    if (strcmp(escenario, "memoria") != 0) return true;

    if (jid == 0 && ctx->PC == 7)  return pedir_alloc(fd, jid, 1000, &ctx->AX, logger, interrupcion_pendiente);
    if (jid == 0 && ctx->PC == 9)  return pedir_alloc(fd, jid, 500,  &ctx->BX, logger, interrupcion_pendiente);
    if (jid == 0 && ctx->PC == 11) pedir_free(fd, jid, ctx->AX, logger, interrupcion_pendiente);
    if (jid == 1 && ctx->PC == 6)  return pedir_alloc(fd, jid, 999999, &ctx->AX, logger, interrupcion_pendiente);
    return true;
}

static void devolver_exit(int fd, uint32_t jid, t_contexto* ctx) {
    t_paquete* fin = crear_devolucion_syscall(jid, ctx, SYSCALL_EXIT, 0);
    enviar_paquete(fin, fd);
    paquete_destroy(fin);
}

static void devolver_load_batch(int fd, uint32_t jid, t_contexto* ctx, uint32_t base, t_log* logger) {
    t_tramo tramos[2] = { { base, 32 }, { base + 100, 32 } };
    enviar_devolucion_load_batch(fd, jid, ctx, "datos.bin", 64, tramos, 2);
    log_info(logger, "Job %u devuelto por LOAD_BATCH con PC = %u", jid, ctx->PC);
}

static void devolver_report(int fd, uint32_t jid, t_contexto* ctx, uint32_t base, t_log* logger) {
    t_tramo tramos[1] = { { base, 16 } };
    enviar_devolucion_memoria(fd, jid, ctx, SYSCALL_REPORT, 16, tramos, 1);
    log_info(logger, "Job %u devuelto por REPORT con PC = %u", jid, ctx->PC);
}

static void devolver_label(int fd, uint32_t jid, t_contexto* ctx, uint32_t base, t_log* logger) {
    t_tramo tramos[2] = { { base, 4 }, { base + 100, 4 } };
    enviar_devolucion_memoria(fd, jid, ctx, SYSCALL_LABEL, 8, tramos, 2);
    log_info(logger, "Job %u devuelto por LABEL con PC = %u", jid, ctx->PC);
}

static void devolver_checkpoint(int fd, uint32_t jid, t_contexto* ctx, t_syscall_id syscall,
                                char* nombre, uint32_t base, uint32_t tamanio, t_log* logger) {
    t_tramo tramos[1] = { { base, tamanio } };
    enviar_devolucion_checkpoint(fd, jid, ctx, syscall, nombre, tamanio, tramos, 1);
    log_info(logger, "Job %u devuelto por checkpoint %s con PC = %u", jid, nombre, ctx->PC);
}

static void devolver_delete(int fd, uint32_t jid, t_contexto* ctx, char* nombre, t_log* logger) {
    enviar_devolucion_delete_checkpoint(fd, jid, ctx, nombre);
    log_info(logger, "Job %u devuelto por DELETE_CHECKPOINT %s con PC = %u", jid, nombre, ctx->PC);
}

static bool pedir_servicio(int fd, uint32_t jid, t_contexto* ctx, t_log* logger) {
    if (strcmp(escenario, "servicios") == 0) {
        if (jid == 0 && ctx->PC == 7) { devolver_load_batch(fd, jid, ctx, 100, logger); return true; }
        if (jid == 0 && ctx->PC == 9) { devolver_report(fd, jid, ctx, 300, logger);     return true; }
        if (jid == 1 && ctx->PC == 6) { devolver_load_batch(fd, jid, ctx, 400, logger); return true; }
        if (jid == 1 && ctx->PC == 8) { devolver_report(fd, jid, ctx, 600, logger);     return true; }
    }

    if (strcmp(escenario, "labeler") == 0) {
        if (jid == 0 && ctx->PC == 7) { devolver_label(fd, jid, ctx, 700, logger); return true; }
        if (jid == 1 && ctx->PC == 6) { devolver_label(fd, jid, ctx, 900, logger); return true; }
    }

    if (strcmp(escenario, "checkpoints") == 0) {
        if (jid == 0 && ctx->PC == 7) {
            devolver_checkpoint(fd, jid, ctx, SYSCALL_SAVE_CHECKPOINT, "modelo7", 300, 16, logger);
            return true;
        }
        if (jid == 0 && ctx->PC == 9) {
            devolver_checkpoint(fd, jid, ctx, SYSCALL_LOAD_CHECKPOINT, "modelo7", 800, 16, logger);
            return true;
        }
        if (jid == 0 && ctx->PC == 11) {
            devolver_delete(fd, jid, ctx, "modelo7", logger);
            return true;
        }
        if (jid == 0 && ctx->PC == 13) {
            devolver_delete(fd, jid, ctx, "ckpt_inexistente", logger);
            return true;
        }
        if (jid == 1 && ctx->PC == 6) {
            devolver_checkpoint(fd, jid, ctx, SYSCALL_LOAD_CHECKPOINT, "ckpt_inexistente", 900, 8, logger);
            return true;
        }
    }

    return false;
}

static void ejecutar_job(int fd, uint32_t jid, t_contexto* ctx, t_log* logger) {
    log_info(logger, "Recibí Job %u con PC = %u", jid, ctx->PC);

    while (1) {
        if (debe_hacer_page_fault(jid, ctx->PC)) {
            enviar_devolucion_page_fault(fd, jid, ctx, PAGINA_DEL_PAGE_FAULT);
            log_info(logger, "Job %u devuelto por Page Fault (página %u) con PC = %u",
                     jid, PAGINA_DEL_PAGE_FAULT, ctx->PC);
            return;
        }

        usleep(DURACION_INSTRUCCION_MS * 1000);
        ctx->PC++;

        if (ctx->PC >= INSTRUCCIONES_HASTA_EXIT) {
            devolver_exit(fd, jid, ctx);
            log_info(logger, "Job %u terminó con EXIT", jid);
            return;
        }

        bool interrumpido = false;

        char* nombre_archivo = init_job_para(jid, ctx->PC);
        if (nombre_archivo != NULL) {
            log_info(logger, "Job %u pide INIT_JOB %s", jid, nombre_archivo);
            enviar_init_job(fd, jid, nombre_archivo);
            t_paquete* respuesta = esperar_respuesta(fd, jid, logger, &interrumpido);
            if (respuesta != NULL) paquete_destroy(respuesta);
        }

        if (!ejecutar_memoria(fd, jid, ctx, logger, &interrumpido)) {
            devolver_exit(fd, jid, ctx);
            log_info(logger, "Job %u devuelto por error de memoria", jid);
            return;
        }

        if (pedir_servicio(fd, jid, ctx, logger)) {
            return;
        }

        if (interrumpido || check_interrupt(fd, jid, logger)) {
            enviar_devolucion_interrupcion(fd, jid, ctx);
            log_info(logger, "Job %u devuelto con PC = %u", jid, ctx->PC);
            return;
        }
    }
}

int main(int argc, char* argv[]) {
    char* ip     = argc > 1 ? argv[1] : "127.0.0.1";
    char* puerto = argc > 2 ? argv[2] : "8080";
    if (argc > 3) escenario = argv[3];

    t_log* logger = log_create("core_prueba.log", "CORE_PRUEBA", true, LOG_LEVEL_INFO);

    int fd = crear_conexion(ip, puerto, logger);
    if (fd == -1) {
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    t_paquete* handshake = paquete_create(HANDSHAKE_CORE);
    enviar_paquete(handshake, fd);
    paquete_destroy(handshake);

    t_paquete* ok = recibir_paquete(fd);
    if (ok == NULL || ok->codigo_operacion != HANDSHAKE_OK) {
        log_error(logger, "Handshake rechazado");
        if (ok) paquete_destroy(ok);
        close(fd);
        log_destroy(logger);
        return EXIT_FAILURE;
    }
    paquete_destroy(ok);
    log_info(logger, "Handshake OK, esperando Jobs...");

    while (1) {
        t_paquete* paquete = recibir_paquete(fd);
        if (paquete == NULL) {
            log_warning(logger, "El Planificador cerró la conexión");
            break;
        }

        if (paquete->codigo_operacion == EJECUTAR_JOB) {
            uint32_t jid;
            t_contexto ctx;
            leer_dispatch(paquete, &jid, &ctx);
            paquete_destroy(paquete);
            ejecutar_job(fd, jid, &ctx, logger);
        } else if (paquete->codigo_operacion == INTERRUPCION) {
            log_info(logger, "Interrupción descartada (no hay Job ejecutando)");
            paquete_destroy(paquete);
        } else {
            log_warning(logger, "Mensaje inesperado - Opcode: %d", paquete->codigo_operacion);
            paquete_destroy(paquete);
        }
    }

    close(fd);
    log_destroy(logger);
    return EXIT_SUCCESS;
}
