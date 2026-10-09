#ifndef PLACA_INSTRUCCIONES_H_
#define PLACA_INSTRUCCIONES_H_

#include <stdint.h>
#include <stdbool.h>

// Inicializa la memoria de instrucciones. "path_base" es el directorio
// (PATH_INSTRUCCIONES del config) donde viven los archivos de pseudocódigo.
void instrucciones_init(char* path_base);

// Lee el archivo "nombre_archivo" (relativo al path base) y deja sus
// instrucciones asociadas al Job. Devuelve false si el archivo no existe o
// si el JID ya estaba registrado.
bool instrucciones_crear_job(uint32_t jid, char* nombre_archivo);

// Devuelve una COPIA (strdup) de la instrucción número "pc" del Job, o NULL
// si el Job no existe o el pc está fuera de rango. Quien llama debe hacer free().
char* instrucciones_obtener(uint32_t jid, uint32_t pc);

// Libera las instrucciones del Job. Devuelve false si el Job no existía.
bool instrucciones_finalizar_job(uint32_t jid);

// Libera toda la memoria de instrucciones.
void instrucciones_destroy(void);

#endif