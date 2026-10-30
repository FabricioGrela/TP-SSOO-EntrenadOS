#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <commons/log.h>
#include "include/servicios.h"
#include "include/cola_servicio.h"
#include "include/colas.h"
#include "include/largo_plazo.h"
#include "include/placa.h"

extern t_log* logger;

typedef bool (*t_operacion)(t_pedido_servicio* pedido);

typedef struct {
    char* nombre;
    t_operacion operacion;
    t_cola_servicio* cola;
} t_servicio;

typedef struct {
    t_servicio* servicio;
    t_pedido_servicio* pedido;
} t_trabajo;

static t_servicio servicio_loader;
static t_servicio servicio_labeler;
static t_servicio servicio_logger;
static int retardo_loader_ms;
static char* path_datos;
static char* path_reportes;

static bool tramos_suman(t_job* job, t_list* tramos, uint32_t tamanio_total) {
    uint32_t suma = 0;
    for (int i = 0; i < list_size(tramos); i++) {
        t_tramo* tramo = list_get(tramos, i);
        suma += tramo->tamanio;
    }
    if (suma != tamanio_total) {
        log_error(logger, "Los tramos del Job %u suman %u bytes y se pidieron %u", job->jid, suma, tamanio_total);
        return false;
    }
    return true;
}

static bool escribir_tramos(t_job* job, t_list* tramos, void* datos, uint32_t tamanio_total) {
    if (!tramos_suman(job, tramos, tamanio_total)) return false;

    uint32_t desplazamiento = 0;
    for (int i = 0; i < list_size(tramos); i++) {
        t_tramo* tramo = list_get(tramos, i);

        log_info(logger, "## (%u) - Escritura - Dirección Física: %u - Tamaño: %u",
                 job->jid, tramo->direccion_fisica, tramo->tamanio);

        if (!placa_escribir_memoria(job->jid, tramo->direccion_fisica, tramo->tamanio,
                                    (char*) datos + desplazamiento)) {
            return false;
        }
        desplazamiento += tramo->tamanio;
    }
    return true;
}

static bool leer_tramos(t_job* job, t_list* tramos, void* datos, uint32_t tamanio_total) {
    if (!tramos_suman(job, tramos, tamanio_total)) return false;

    uint32_t desplazamiento = 0;
    for (int i = 0; i < list_size(tramos); i++) {
        t_tramo* tramo = list_get(tramos, i);

        log_info(logger, "## (%u) - Lectura - Dirección Física: %u - Tamaño: %u",
                 job->jid, tramo->direccion_fisica, tramo->tamanio);

        if (!placa_leer_memoria(job->jid, tramo->direccion_fisica, tramo->tamanio,
                                (char*) datos + desplazamiento)) {
            return false;
        }
        desplazamiento += tramo->tamanio;
    }
    return true;
}

static bool ejecutar_loader(t_pedido_servicio* pedido) {
    size_t largo_ruta = strlen(path_datos) + strlen(pedido->archivo) + 2;
    char* ruta = malloc(largo_ruta);
    snprintf(ruta, largo_ruta, "%s/%s", path_datos, pedido->archivo);

    FILE* archivo = fopen(ruta, "rb");
    if (archivo == NULL) {
        log_error(logger, "Loader: no se pudo abrir %s", ruta);
        free(ruta);
        return false;
    }

    void* datos = malloc(pedido->tamanio);
    size_t leidos = fread(datos, 1, pedido->tamanio, archivo);
    fclose(archivo);

    if (leidos < pedido->tamanio) {
        log_error(logger, "Loader: %s tiene %zu bytes y se pidieron %u", ruta, leidos, pedido->tamanio);
        free(datos);
        free(ruta);
        return false;
    }
    free(ruta);

    usleep(retardo_loader_ms * 1000);

    bool ok = escribir_tramos(pedido->job, pedido->tramos, datos, pedido->tamanio);
    free(datos);
    return ok;
}

static bool leer_teclado(char* destino, uint32_t cantidad) {
    uint32_t leidos = 0;
    char* linea = NULL;
    size_t capacidad = 0;

    while (leidos < cantidad) {
        ssize_t largo = getline(&linea, &capacidad, stdin);
        if (largo == -1) {
            free(linea);
            return false;
        }

        for (ssize_t i = 0; i < largo && leidos < cantidad; i++) {
            if (linea[i] != '\n' && linea[i] != '\r') {
                destino[leidos] = linea[i];
                leidos++;
            }
        }
    }

    free(linea);
    return true;
}

static bool ejecutar_labeler(t_pedido_servicio* pedido) {
    log_info(logger, "## (%u) - Ingrese %u caracteres:", pedido->job->jid, pedido->tamanio);

    char* texto = malloc(pedido->tamanio);
    if (!leer_teclado(texto, pedido->tamanio)) {
        log_error(logger, "Labeler: la entrada terminó antes de recibir %u caracteres", pedido->tamanio);
        free(texto);
        return false;
    }

    bool ok = escribir_tramos(pedido->job, pedido->tramos, texto, pedido->tamanio);
    free(texto);
    return ok;
}

static bool ejecutar_logger(t_pedido_servicio* pedido) {
    unsigned char* datos = malloc(pedido->tamanio);
    if (!leer_tramos(pedido->job, pedido->tramos, datos, pedido->tamanio)) {
        free(datos);
        return false;
    }

    char* hexa = malloc(pedido->tamanio * 2 + 1);
    hexa[0] = '\0';
    for (uint32_t i = 0; i < pedido->tamanio; i++) {
        sprintf(hexa + i * 2, "%02X", datos[i]);
    }
    free(datos);

    FILE* reportes = fopen(path_reportes, "a");
    if (reportes == NULL) {
        log_error(logger, "Logger: no se pudo abrir %s", path_reportes);
        free(hexa);
        return false;
    }

    fprintf(reportes, "## (%u) - %s\n", pedido->job->jid, hexa);
    fclose(reportes);
    free(hexa);
    return true;
}

static void pedido_destroy(t_pedido_servicio* pedido) {
    free(pedido->archivo);
    list_destroy_and_destroy_elements(pedido->tramos, free);
    free(pedido);
}

static void atender_servicio(void* arg) {
    t_trabajo* trabajo = arg;
    t_servicio* servicio = trabajo->servicio;
    t_pedido_servicio* pedido = trabajo->pedido;
    t_job* job = pedido->job;

    log_info(logger, "## (%u) inicia %s", job->jid, servicio->nombre);

    bool ok = servicio->operacion(pedido);
    placa_deslockear_paginas(job->jid);

    if (ok) {
        log_info(logger, "## (%u) finalizó %s y pasa a READY", job->jid, servicio->nombre);
        job_cambiar_estado(job, READY);
    } else {
        largo_plazo_finalizar_job(job, "ERROR_SERVICIO");
    }

    pedido_destroy(pedido);
    free(trabajo);
}

static void servicio_crear(t_servicio* servicio, char* nombre, t_operacion operacion) {
    servicio->nombre = nombre;
    servicio->operacion = operacion;
    servicio->cola = cola_servicio_crear(atender_servicio);
}

void servicios_init(int retardo_loader, char* directorio_datos, char* archivo_reportes) {
    retardo_loader_ms = retardo_loader;
    path_datos = strdup(directorio_datos);
    path_reportes = strdup(archivo_reportes);
    servicio_crear(&servicio_loader,  "Loader",  ejecutar_loader);
    servicio_crear(&servicio_labeler, "Labeler", ejecutar_labeler);
    servicio_crear(&servicio_logger,  "Logger",  ejecutar_logger);
}

bool servicios_es_syscall_de_servicio(t_syscall_id syscall) {
    return syscall == SYSCALL_LOAD_BATCH || syscall == SYSCALL_LABEL || syscall == SYSCALL_REPORT;
}

static t_servicio* servicio_de(t_syscall_id syscall) {
    switch (syscall) {
        case SYSCALL_LOAD_BATCH: return &servicio_loader;
        case SYSCALL_LABEL:      return &servicio_labeler;
        default:                 return &servicio_logger;
    }
}

t_pedido_servicio* servicios_leer_pedido(t_job* job, t_syscall_id syscall, t_buffer* buffer) {
    t_pedido_servicio* pedido = malloc(sizeof(t_pedido_servicio));
    pedido->job = job;
    pedido->archivo = NULL;

    if (syscall == SYSCALL_LOAD_BATCH) {
        pedido->archivo = leer_parametros_load_batch(buffer, &pedido->tamanio, &pedido->tramos);
    } else {
        leer_parametros_memoria(buffer, &pedido->tamanio, &pedido->tramos);
    }
    return pedido;
}

void servicios_solicitar(t_syscall_id syscall, t_pedido_servicio* pedido) {
    job_cambiar_estado(pedido->job, BLOCKED);

    t_trabajo* trabajo = malloc(sizeof(t_trabajo));
    trabajo->servicio = servicio_de(syscall);
    trabajo->pedido = pedido;
    cola_servicio_encolar(trabajo->servicio->cola, trabajo);
}