#ifndef COMUNICACION_H_
#define COMUNICACION_H_

#include <utils/conexion.h>

void* router_de_clientes(void* arg);
void manejar_core(t_args_cliente* args);
#endif
