#ifndef PLACA_INSTRUCCIONES_H_
#define PLACA_INSTRUCCIONES_H_

#include <stdint.h>
#include <stdbool.h>

void instrucciones_init(char* path_base);

bool instrucciones_crear_job(uint32_t jid, char* nombre_archivo);

char* instrucciones_obtener(uint32_t jid, uint32_t pc);

bool instrucciones_finalizar_job(uint32_t jid);

void instrucciones_destroy(void);

#endif
