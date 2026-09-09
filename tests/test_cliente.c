#include <stdio.h>
#include <stdlib.h>
#include <utils/conexion.h>
#include <utils/paquete.h>
#include <utils/op_code.h>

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

    // Nos identificamos como si fuéramos un Core
    t_paquete* handshake = crear_paquete(HANDSHAKE_CORE);
    enviar_paquete(handshake, socket_cliente);
    eliminar_paquete(handshake);

    printf("Enviando mensaje de prueba...\n");
    enviar_mensaje("Hola Placa, soy un Core de prueba", socket_cliente, MENSAJE);

    op_code cod_respuesta = recibir_operacion(socket_cliente);
    if (cod_respuesta == MENSAJE) {
        char* respuesta = recibir_mensaje(socket_cliente);
        printf("Respuesta de la Placa: %s\n", respuesta);
        free(respuesta);
    } else {
        printf("No se recibió la respuesta esperada (código: %d)\n", cod_respuesta);
    }

    close(socket_cliente);
    return 0;
}