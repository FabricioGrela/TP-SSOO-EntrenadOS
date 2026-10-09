#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <unistd.h>
#include <sys/socket.h>
#include <commons/log.h>
#include <utils/conexion.h>
#include <utils/paquete.h>
#include <utils/mensajes.h>

// Core de prueba: se hace pasar por un Core para probar el Planificador.
// Ejecuta instrucciones simuladas, respeta interrupciones, y cada Job termina
// con EXIT. El Job 0 pide dos INIT_JOB: "job_hijo" (que la Placa acepta) e
// "inexistente" (que la Placa de prueba rechaza).
// Uso: ./tests/core_prueba [IP] [PUERTO]

#define DURACION_INSTRUCCION_MS  100
#define INSTRUCCIONES_HASTA_EXIT 20

// true si hay algo para leer en el socket, sin bloquearse
static bool hay_mensaje(int fd) {
    char byte;
    return recv(fd, &byte, 1, MSG_PEEK | MSG_DONTWAIT) > 0;
}

// Check Interrupt: true si llegó una interrupción para el Job que se ejecuta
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

// Espera RESPUESTA_SYSCALL. Si mientras tanto llega una interrupción para este
// Job, la guarda y sigue esperando. Devuelve true si quedó una pendiente.
static bool esperar_respuesta_syscall(int fd, uint32_t jid, t_log* logger) {
    bool interrupcion_pendiente = false;

    while (1) {
        t_paquete* paquete = recibir_paquete(fd);
        if (paquete == NULL) return interrupcion_pendiente;

        if (paquete->codigo_operacion == RESPUESTA_SYSCALL) {
            paquete_destroy(paquete);
            return interrupcion_pendiente;
        }

        if (paquete->codigo_operacion == INTERRUPCION) {
            if (leer_interrupcion(paquete) == jid) {
                log_info(logger, "## Interrupción recibida");
                log_info(logger, "Llegó mientras esperaba la syscall: queda pendiente");
                interrupcion_pendiente = true;
            }
        } else {
            log_warning(logger, "Mensaje inesperado - Opcode: %d", paquete->codigo_operacion);
        }
        paquete_destroy(paquete);
    }
}

// Qué archivo pide crear el Job en este PC, o NULL si no pide ninguno.
// Solo el Job 0 crea Jobs; como el PC viaja en el contexto, cada pedido pasa una sola vez.
static char* init_job_para(uint32_t jid, uint32_t pc) {
    if (jid != 0) return NULL;
    if (pc == 2) return "job_hijo";
    if (pc == 5) return "inexistente";
    return NULL;
}

static void ejecutar_job(int fd, uint32_t jid, t_contexto* ctx, t_log* logger) {
    log_info(logger, "Recibí Job %u con PC = %u", jid, ctx->PC);

    while (1) {
        usleep(DURACION_INSTRUCCION_MS * 1000);   // "ejecuta" una instrucción
        ctx->PC++;

        if (ctx->PC >= INSTRUCCIONES_HASTA_EXIT) {
            t_paquete* fin = crear_devolucion_syscall(jid, ctx, SYSCALL_EXIT, 0);
            enviar_paquete(fin, fd);
            paquete_destroy(fin);
            log_info(logger, "Job %u terminó con EXIT", jid);
            return;
        }

        bool interrumpido = false;

        char* nombre_archivo = init_job_para(jid, ctx->PC);
        if (nombre_archivo != NULL) {
            log_info(logger, "Job %u pide INIT_JOB %s", jid, nombre_archivo);
            enviar_init_job(fd, jid, nombre_archivo);
            interrumpido = esperar_respuesta_syscall(fd, jid, logger);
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

    t_log* logger = log_create("core_prueba.log", "CORE_PRUEBA", true, LOG_LEVEL_INFO);

    int fd = crear_conexion(ip, puerto, logger);
    if (fd == -1) {
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    // Handshake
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
            // Llegó una interrupción sin estar ejecutando: se descarta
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