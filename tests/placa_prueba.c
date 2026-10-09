#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <commons/log.h>
#include <utils/conexion.h>
#include <utils/paquete.h>
#include <utils/mensajes.h>

// Placa de prueba: se hace pasar por la Placa para probar el Planificador.
// Atiende solo al Planificador: crea y finaliza Jobs, y rechaza el archivo
// "inexistente" para poder probar el camino de error.
// No lee archivos ni atiende Cores.
// Uso: ./tests/placa_prueba [PUERTO]

#define ARCHIVO_RECHAZADO "inexistente"

int main(int argc, char* argv[]) {
    char* puerto = argc > 1 ? argv[1] : "8081";

    t_log* logger = log_create("placa_prueba.log", "PLACA_PRUEBA", true, LOG_LEVEL_INFO);

    int servidor = iniciar_servidor(NULL, puerto, logger);
    if (servidor == -1) {
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    int fd = esperar_cliente(servidor, logger);
    if (fd == -1) {
        close(servidor);
        log_destroy(logger);
        return EXIT_FAILURE;
    }

    // Handshake: recibir la presentación y confirmar
    t_paquete* handshake = recibir_paquete(fd);
    if (handshake == NULL) {
        log_error(logger, "El cliente se desconectó antes del handshake");
        close(fd);
        close(servidor);
        log_destroy(logger);
        return EXIT_FAILURE;
    }
    paquete_destroy(handshake);

    t_paquete* ok = paquete_create(HANDSHAKE_OK);
    enviar_paquete(ok, fd);
    paquete_destroy(ok);
    log_info(logger, "Handshake OK con el Planificador");

    // Loop de atención: todo pedido recibe respuesta, salga bien o mal
    while (1) {
        t_paquete* paquete = recibir_paquete(fd);
        if (paquete == NULL) {
            log_info(logger, "El Planificador se desconectó");
            break;
        }

        switch (paquete->codigo_operacion) {
            case CREAR_JOB: {
                uint32_t jid;
                char* nombre_archivo = leer_crear_job(paquete, &jid);

                if (strcmp(nombre_archivo, ARCHIVO_RECHAZADO) == 0) {
                    log_info(logger, "JID: %u - Creación rechazada (archivo: %s)", jid, nombre_archivo);
                    enviar_respuesta(fd, false);
                } else {
                    log_info(logger, "## JID: %u - Job Creado", jid);
                    enviar_respuesta(fd, true);
                }

                free(nombre_archivo);
                break;
            }

            case FINALIZAR_JOB: {
                uint32_t jid = leer_finalizar_job(paquete);
                log_info(logger, "JID: %u - Job Finalizado", jid);
                enviar_respuesta(fd, true);
                break;
            }

            default:
                log_warning(logger, "Mensaje inesperado - Opcode: %d", paquete->codigo_operacion);
        }

        paquete_destroy(paquete);
    }

    close(fd);
    close(servidor);
    log_destroy(logger);
    return EXIT_SUCCESS;
}