#include "offload.h"

#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <pthread.h>

static int fd = -1;
static bool* ocupado = NULL;
static uint32_t cant_slots = 0;
static uint32_t slots_usados = 0;
static uint32_t tam_pagina = 0;
static uint32_t retardo_ms = 0;

// Este mutex cumple dos roles: protege el bitmap de slots y serializa el
// acceso al "disco" (el enunciado pide que no haya dos E/S en paralelo).
static pthread_mutex_t mutex_offload = PTHREAD_MUTEX_INITIALIZER;

bool offload_init(char* path, uint32_t tam_offload, uint32_t tam_pag, uint32_t retardo) {
    if (tam_pag == 0 || tam_offload < tam_pag) return false;

    fd = open(path, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return false;

    cant_slots = tam_offload / tam_pag;
    if (ftruncate(fd, (off_t) cant_slots * tam_pag) != 0) {
        close(fd);
        fd = -1;
        return false;
    }

    ocupado = calloc(cant_slots, sizeof(bool));
    tam_pagina = tam_pag;
    retardo_ms = retardo;
    slots_usados = 0;
    return true;
}

bool offload_reservar(uint32_t* slot) {
    bool ok = false;
    pthread_mutex_lock(&mutex_offload);
    for (uint32_t i = 0; i < cant_slots; i++) {
        if (!ocupado[i]) {
            ocupado[i] = true;
            slots_usados++;
            *slot = i;
            ok = true;
            break;
        }
    }
    pthread_mutex_unlock(&mutex_offload);
    return ok;
}

void offload_liberar(uint32_t slot) {
    pthread_mutex_lock(&mutex_offload);
    if (slot < cant_slots && ocupado[slot]) {
        ocupado[slot] = false;
        slots_usados--;
    }
    pthread_mutex_unlock(&mutex_offload);
}

bool offload_leer(uint32_t slot, void* destino) {
    if (slot >= cant_slots) return false;

    pthread_mutex_lock(&mutex_offload);
    usleep(retardo_ms * 1000);
    ssize_t r = pread(fd, destino, tam_pagina, (off_t) slot * tam_pagina);
    pthread_mutex_unlock(&mutex_offload);

    return r == (ssize_t) tam_pagina;
}

bool offload_escribir(uint32_t slot, void* origen) {
    if (slot >= cant_slots) return false;

    pthread_mutex_lock(&mutex_offload);
    usleep(retardo_ms * 1000);
    ssize_t r = pwrite(fd, origen, tam_pagina, (off_t) slot * tam_pagina);
    pthread_mutex_unlock(&mutex_offload);

    return r == (ssize_t) tam_pagina;
}

uint32_t offload_slots_ocupados(void) {
    pthread_mutex_lock(&mutex_offload);
    uint32_t n = slots_usados;
    pthread_mutex_unlock(&mutex_offload);
    return n;
}

uint32_t offload_slots_totales(void) {
    return cant_slots;
}

void offload_destroy(void) {
    if (fd >= 0) close(fd);
    free(ocupado);
    ocupado = NULL;
    fd = -1;
}
