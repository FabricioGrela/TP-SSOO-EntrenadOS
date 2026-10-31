#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <commons/log.h>
#include <utils/conexion.h>
#include <utils/paquete.h>
#include <utils/mensajes.h>

#define ARCHIVO_RECHAZADO      "inexistente"
#define DEMORA_CARGA_PAGINA_MS 200
#define ALLOC_MAXIMO           100000

int main(int argc, char* argv[]) {
    char* puerto = argc > 1 ? argv[1] : "8081";
    uint32_t proxima_direccion = 0;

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

            case CARGAR_PAGINA: {
                uint32_t jid, nro_pagina;
                leer_cargar_pagina(paquete, &jid, &nro_pagina);
                usleep(DEMORA_CARGA_PAGINA_MS * 1000);
                log_info(logger, "JID: %u - Página %u cargada", jid, nro_pagina);
                enviar_respuesta(fd, true);
                break;
            }

            case ASIGNAR_ESPACIO: {
                uint32_t jid, tamanio;
                leer_alloc(paquete, &jid, &tamanio);

                if (tamanio > ALLOC_MAXIMO) {
                    log_info(logger, "JID: %u - ALLOC rechazado (%u bytes)", jid, tamanio);
                    enviar_respuesta(fd, false);
                } else {
                    log_info(logger, "JID: %u - ALLOC de %u bytes en la dirección %u", jid, tamanio, proxima_direccion);
                    enviar_respuesta_alloc(fd, proxima_direccion);
                    proxima_direccion += tamanio;
                }
                break;
            }

            case LIBERAR_ESPACIO: {
                uint32_t jid, direccion_logica;
                leer_free(paquete, &jid, &direccion_logica);
                log_info(logger, "JID: %u - FREE de la dirección %u", jid, direccion_logica);
                enviar_respuesta(fd, true);
                break;
            }
            case DESLOCKEAR_PAGINAS: {
                uint32_t jid = leer_deslockear_paginas(paquete);
                log_info(logger, "JID: %u - Páginas deslockeadas", jid);
                enviar_respuesta(fd, true);
                break;
            }
                        case ESCRIBIR_DATOS: {
                uint32_t jid, direccion_fisica, tamanio;
                unsigned char* datos = leer_escribir_memoria(paquete, &jid, &direccion_fisica, &tamanio);

                char* hexa = malloc(tamanio * 2 + 1);
                for (uint32_t i = 0; i < tamanio; i++) {
                    sprintf(hexa + i * 2, "%02x", datos[i]);
                }
                log_info(logger, "JID: %u - Escritura en %u de %u bytes: %s", jid, direccion_fisica, tamanio, hexa);

                free(hexa);
                free(datos);
                enviar_respuesta(fd, true);
                break;
            }
                        case LEER_DATOS: {
                uint32_t jid, direccion_fisica, tamanio;
                leer_pedido_lectura(paquete, &jid, &direccion_fisica, &tamanio);

                unsigned char* datos = malloc(tamanio);
                for (uint32_t i = 0; i < tamanio; i++) {
                    datos[i] = (direccion_fisica + i) & 0xFF;
                }
                log_info(logger, "JID: %u - Lectura en %u de %u bytes", jid, direccion_fisica, tamanio);

                enviar_datos(fd, datos, tamanio);
                free(datos);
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