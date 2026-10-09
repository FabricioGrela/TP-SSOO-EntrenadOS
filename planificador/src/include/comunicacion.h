#ifndef COMUNICACION_H_
#define COMUNICACION_H_

#include <utils/conexion.h>

// Funcion que corre en su propio hilo por cada cliente que se conecta al
// servidor del Planificador (Cores, por ahora). Hace el handshake de
// identificación y deriva la atención según qué tipo de módulo se conectó.
void* router_de_clientes(void* arg);
void manejar_core(t_args_cliente* args);
#endif