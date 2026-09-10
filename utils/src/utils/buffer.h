#ifndef UTILS_BUFFER_H_
#define UTILS_BUFFER_H_

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/**
 * @brief Stream de bytes con offset, usado para serializar y deserializar
 * el payload de los paquetes que viajan entre los modulos de EntrenadOS.
 */
typedef struct {
    uint32_t size;
    uint32_t offset;
    void* stream;
} t_buffer;

/**
 * @brief Crea un buffer vacio de "size" bytes.
 */
t_buffer* buffer_create(uint32_t size);

/**
 * @brief Libera la memoria de un buffer (stream + estructura).
 */
void buffer_destroy(t_buffer* buffer);

/**
 * @brief Agrega "size" bytes desde "data" al final del buffer.
 */
void buffer_add(t_buffer* buffer, void* data, uint32_t size);

/**
 * @brief Lee "size" bytes del buffer (desde el offset actual) hacia "data".
 */
void buffer_read(t_buffer* buffer, void* data, uint32_t size);

void buffer_add_uint32(t_buffer* buffer, uint32_t data);
uint32_t buffer_read_uint32(t_buffer* buffer);

/**
 * @brief Agrega un string: primero su longitud (incluyendo '\0'), despues
 * el contenido. buffer_read_string hace el camino inverso.
 */
void buffer_add_string(t_buffer* buffer, char* string);
char* buffer_read_string(t_buffer* buffer);

#endif