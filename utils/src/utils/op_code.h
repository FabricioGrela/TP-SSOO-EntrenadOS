#ifndef UTILS_OP_CODE_H_
#define UTILS_OP_CODE_H_
 
// Códigos de operación usados en los paquetes que viajan por los sockets.
// Se van a ir agregando valores a medida que se implementen más operaciones
// (ALLOC, OBTENER_INSTRUCCION, PAGE_FAULT, etc.), pero el grupo entero debe
// usar EXACTAMENTE este mismo archivo, para que los codigos coincidan de un
// lado y del otro del socket.
typedef enum {
    // Handshake: lo primero que manda un módulo al conectarse, para
    // identificarse ante el que lo recibe.
    HANDSHAKE_PLANIFICADOR = 0,
    HANDSHAKE_CORE,
    HANDSHAKE_PLACA,
    HANDSHAKE_STORAGE,
 
    // Uso general / pruebas de conexión (Check 1)
    MENSAJE,
 
    // Valores de control interno, nunca viajan por la red con este valor;
    // los devuelven las funciones de recepción para indicar una situación
    // especial.
    PAQUETE_DESCONEXION = -1,
    PAQUETE_ERROR = -2
} op_code;
 
#endif
