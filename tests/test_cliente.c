#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <utils/paquete.h>
#include <utils/buffer.h>
#include <utils/conexion.h>

int main(int argc, char* argv[]) {
    if (argc < 3) {
        printf("Uso: %s [ip] [puerto]\n", argv[0]);
        return 1;
    }

    char* ip = argv[1];
    char* puerto = argv[2];

    int socket_cliente = crear_conexion(ip, puerto, NULL);
    if (socket_cliente == -1) {
        printf("No se pudo conectar a %s:%s\n", ip, puerto);
        return 1;
    }

    printf("Conectado a la Placa. Enviando handshake...\n");

    t_paquete* handshake = paquete_create(HANDSHAKE_CORE);
    enviar_paquete(handshake, socket_cliente);
    paquete_destroy(handshake);

    printf("Enviando mensaje de prueba...\n");
    char* texto = "Hola Placa, soy un Core de prueba";
    uint32_t tam_buffer = sizeof(uint32_t) + strlen(texto) + 1;

    t_buffer* buffer = buffer_create(tam_buffer);
    buffer_add_string(buffer, texto);

    t_paquete* paquete = paquete_create(PAQUETE_PRUEBA);
    paquete->buffer = buffer;
    enviar_paquete(paquete, socket_cliente);
    paquete_destroy(paquete);

    t_paquete* respuesta = recibir_paquete(socket_cliente);
    if (respuesta != NULL && respuesta->codigo_operacion == PAQUETE_PRUEBA) {
        char* mensaje = buffer_read_string(respuesta->buffer);
        printf("Respuesta de la Placa: %s\n", mensaje);
        free(mensaje);
        paquete_destroy(respuesta);
    } else {
        printf("No se recibió la respuesta esperada\n");
    }

    close(socket_cliente);
    return 0;
}
