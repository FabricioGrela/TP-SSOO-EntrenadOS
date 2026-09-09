#ifndef UTILS_CONEXION_H_
#define UTILS_CONEXION_H_

#include <commons/log.h>

/**
 * @brief Se conecta como cliente TCP a la IP/puerto indicados.
 * @return El file descriptor de la conexion, o -1 si falla.
 */
int crear_conexion(char* ip, char* puerto, t_log* logger);

#endif