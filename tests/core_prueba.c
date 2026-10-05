#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <commons/log.h>
#include <utils/conexion.h>
#include <utils/paquete.h>
#include <utils/mensajes.h>

// Core de prueba: se hace pasar por un Core para probar el Planificador.
// Recibe DISPATCH, suma 1 al PC y devuelve el Job con motivo INTERRUPCION.
// Uso: ./tests/core_prueba [IP] [PUERTO]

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

    // Loop: recibir Job, "ejecutar", devolver
    while (1) {
        t_paquete* paquete = recibir_paquete(fd);
        if (paquete == NULL) {
            log_warning(logger, "El Planificador cerró la conexión");
            break;
        }

             if (paquete->codigo_operacion == DISPATCH) {
            uint32_t jid;
            t_contexto ctx;
            leer_dispatch(paquete, &jid, &ctx);

            log_info(logger, "Recibí Job %u con PC = %u", jid, ctx.PC);

            usleep(500 * 1000);
            ctx.PC++;

            if (ctx.PC >= 5) {
                // Después de 5 vueltas, el Job termina
                t_paquete* fin = crear_devolucion_syscall(jid, &ctx, SYSCALL_EXIT, 0);
                enviar_paquete(fin, fd);
                paquete_destroy(fin);
                log_info(logger, "Job %u terminó con EXIT", jid);
            } else {
                enviar_devolucion_interrupcion(fd, jid, &ctx);
            }
        }else {
            log_warning(logger, "Mensaje inesperado - Opcode: %d", paquete->codigo_operacion);
        }

        paquete_destroy(paquete);
    }

    close(fd);
    log_destroy(logger);
    return EXIT_SUCCESS;
}