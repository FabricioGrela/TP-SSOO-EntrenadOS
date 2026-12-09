#ifndef PAGE_FAULT_H
#define PAGE_FAULT_H

#include <stdint.h>
#include "job.h"

void page_fault_init(void);
void page_fault_registrar(t_job* job, uint32_t nro_pagina);

#endif
