#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <utils/conexion.h>
#include <utils/paquete.h>
#include <utils/buffer.h>

// Uso: ./test_check2 [ip] [puerto] [jid] [archivo]
// Ejemplo: ./test_check2 127.0.0.1 8081 1 job_prueba.txt
int main(int argc, char* argv[]) {
    if (argc < 5) {
        printf("Uso: %s [ip] [puerto] [jid] [archivo]\n", argv[0]);
        return 1;
    }

    char* ip = argv[1];
    char* puerto = argv[2];
    uint32_t jid = (uint32_t) atoi(argv[3]);
    char* archivo = argv[4];

    int fd = crear_conexion(ip, puerto, NULL);
    if (fd == -1) {
        printf("No se pudo conectar a %s:%s\n", ip, puerto);
        return 1;
    }

    // Handshake (nos hacemos pasar por un Core)
    t_paquete* handshake = paquete_create(HANDSHAKE_CORE);
    enviar_paquete(handshake, fd);
    paquete_destroy(handshake);

    // 1) CREAR_JOB: JID + nombre de archivo
    t_paquete* crear = paquete_create(CREAR_JOB);
    crear->buffer = buffer_create(sizeof(uint32_t) + sizeof(uint32_t) + strlen(archivo) + 1);
    buffer_add_uint32(crear->buffer, jid);
    buffer_add_string(crear->buffer, archivo);
    enviar_paquete(crear, fd);
    paquete_destroy(crear);

    t_paquete* resp = recibir_paquete(fd);
    if (resp == NULL || resp->codigo_operacion != CREAR_JOB) {
        printf("La Placa no pudo crear el Job %u\n", jid);
        return 1;
    }
    paquete_destroy(resp);
    printf("Job %u creado\n", jid);

    // 2) OBTENER_INSTRUCCION: pedimos PC = 0, 1, 2... hasta que la Placa diga que no hay más
    for (uint32_t pc = 0; ; pc++) {
        t_paquete* pedido = paquete_create(OBTENER_INSTRUCCION);
        pedido->buffer = buffer_create(sizeof(uint32_t) * 2);
        buffer_add_uint32(pedido->buffer, jid);
        buffer_add_uint32(pedido->buffer, pc);
        enviar_paquete(pedido, fd);
        paquete_destroy(pedido);

        t_paquete* r = recibir_paquete(fd);
        if (r == NULL) {
            printf("Se cayó la conexión\n");
            return 1;
        }
        if (r->codigo_operacion == RESPUESTA_ERROR) {
            printf("PC %u: no hay más instrucciones (fin del Job)\n", pc);
            paquete_destroy(r);
            break;
        }

        char* instruccion = buffer_read_string(r->buffer);
        printf("PC %u: %s\n", pc, instruccion);
        free(instruccion);
        paquete_destroy(r);
    }

    close(fd);
    return 0;
}
