#ifndef PLACA_MEMORIA_H_
#define PLACA_MEMORIA_H_

#include <stdint.h>
#include <stdbool.h>
#include <commons/log.h>

typedef enum {
    MEM_OK,
    MEM_PAGE_FAULT,   // la página existe pero no está residente
    MEM_SIN_ESPACIO,  // no hay lugar en el Offload para respaldar el ALLOC
    MEM_SIN_VICTIMA,  // no hay marco libre y todos los residentes están lockeados
    MEM_ERROR         // Job/página/dirección inválida
} t_resultado_mem;

// "algoritmo" es "LRU" o "CLOCK-M". Requiere offload_init() previo.
bool memoria_init(uint32_t tam_memoria, uint32_t tam_pagina, uint32_t retardo_ms,
                  char* algoritmo, t_log* logger);
void memoria_destroy(void);

// Crea la tabla de páginas vacía del Job. false si el JID ya existía.
bool memoria_crear_job(uint32_t jid);

// Libera marcos, lugar en el Offload y estructuras del Job. false si no existía.
bool memoria_finalizar_job(uint32_t jid);

// ALLOC: reserva "tamanio" bytes (redondeado a páginas) y devuelve la dirección
// lógica de inicio (siempre alineada a página).
t_resultado_mem memoria_asignar(uint32_t jid, uint32_t tamanio, uint32_t* dir_logica);

// FREE: "dir_logica" debe ser el inicio de una asignación previa.
t_resultado_mem memoria_liberar(uint32_t jid, uint32_t dir_logica);

// MMU del Core: si la página está residente devuelve el marco y la LOCKEA;
// si no, MEM_PAGE_FAULT.
t_resultado_mem memoria_obtener_marco(uint32_t jid, uint32_t pagina, uint32_t* marco);

// Atiende un Page Fault: trae la página a un marco (reemplazando si hace falta).
t_resultado_mem memoria_cargar_pagina(uint32_t jid, uint32_t pagina);

// Lectura / escritura por dirección física. "destino"/"origen" tienen "tamanio" bytes.
t_resultado_mem memoria_leer(uint32_t jid, uint32_t dir_fisica, uint32_t tamanio, void* destino);
t_resultado_mem memoria_escribir(uint32_t jid, uint32_t dir_fisica, uint32_t tamanio, void* origen);

// Quita el lock de todas las páginas del Job.
void memoria_deslockear(uint32_t jid);

// Comandos de consola.
void memoria_info(void);
void memoria_tls(void);

#endif
