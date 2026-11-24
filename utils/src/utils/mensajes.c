#include <stdlib.h>
#include <string.h>
#include <utils/mensajes.h>

static void enviar_dos_uint32(int fd, op_code codigo, uint32_t a, uint32_t b) {
    t_paquete* paquete = paquete_create(codigo);
    paquete->buffer = buffer_create(2 * sizeof(uint32_t));
    buffer_add_uint32(paquete->buffer, a);
    buffer_add_uint32(paquete->buffer, b);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}

static void enviar_un_uint32(int fd, op_code codigo, uint32_t valor) {
    t_paquete* paquete = paquete_create(codigo);
    paquete->buffer = buffer_create(sizeof(uint32_t));
    buffer_add_uint32(paquete->buffer, valor);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}

static void leer_dos_uint32(t_paquete* paquete, uint32_t* a, uint32_t* b) {
    *a = buffer_read_uint32(paquete->buffer);
    *b = buffer_read_uint32(paquete->buffer);
}

void enviar_dispatch(int fd, uint32_t jid, t_contexto* ctx) {
    t_paquete* paquete = paquete_create(EJECUTAR_JOB);
    paquete->buffer = buffer_create(sizeof(uint32_t) + CONTEXTO_SIZE);
    buffer_add_uint32(paquete->buffer, jid);
    contexto_serializar(paquete->buffer, ctx);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}

void leer_dispatch(t_paquete* paquete, uint32_t* jid, t_contexto* ctx) {
    *jid = buffer_read_uint32(paquete->buffer);
    *ctx = contexto_deserializar(paquete->buffer);
}

void enviar_interrupcion(int fd, uint32_t jid) {
    enviar_un_uint32(fd, INTERRUPCION, jid);
}

uint32_t leer_interrupcion(t_paquete* paquete) {
    return buffer_read_uint32(paquete->buffer);
}

void enviar_respuesta_syscall(int fd) {
    t_paquete* paquete = paquete_create(RESPUESTA_SYSCALL);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}

void enviar_respuesta_syscall_valor(int fd, uint32_t valor) {
    enviar_un_uint32(fd, RESPUESTA_SYSCALL, valor);
}

void enviar_devolucion_interrupcion(int fd, uint32_t jid, t_contexto* ctx) {
    t_paquete* paquete = paquete_create(DEVOLVER_JOB);
    paquete->buffer = buffer_create(sizeof(uint32_t) + CONTEXTO_SIZE + sizeof(uint32_t));
    buffer_add_uint32(paquete->buffer, jid);
    contexto_serializar(paquete->buffer, ctx);
    buffer_add_uint32(paquete->buffer, (uint32_t) MOTIVO_INTERRUPCION);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}

void enviar_devolucion_page_fault(int fd, uint32_t jid, t_contexto* ctx, uint32_t pagina) {
    t_paquete* paquete = paquete_create(DEVOLVER_JOB);
    paquete->buffer = buffer_create(sizeof(uint32_t) + CONTEXTO_SIZE + 2 * sizeof(uint32_t));
    buffer_add_uint32(paquete->buffer, jid);
    contexto_serializar(paquete->buffer, ctx);
    buffer_add_uint32(paquete->buffer, (uint32_t) MOTIVO_PAGE_FAULT);
    buffer_add_uint32(paquete->buffer, pagina);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}

t_paquete* crear_devolucion_syscall(uint32_t jid, t_contexto* ctx, t_syscall_id syscall, uint32_t tam_parametros) {
    t_paquete* paquete = paquete_create(DEVOLVER_JOB);
    paquete->buffer = buffer_create(sizeof(uint32_t) + CONTEXTO_SIZE
                                    + sizeof(uint32_t) + sizeof(uint32_t)
                                    + tam_parametros);
    buffer_add_uint32(paquete->buffer, jid);
    contexto_serializar(paquete->buffer, ctx);
    buffer_add_uint32(paquete->buffer, (uint32_t) MOTIVO_SYSCALL);
    buffer_add_uint32(paquete->buffer, (uint32_t) syscall);
    return paquete;
}

t_devolucion leer_devolucion(t_paquete* paquete) {
    t_devolucion dev;
    memset(&dev, 0, sizeof(dev));
    dev.jid      = buffer_read_uint32(paquete->buffer);
    dev.contexto = contexto_deserializar(paquete->buffer);
    dev.motivo   = (t_motivo) buffer_read_uint32(paquete->buffer);
    if (dev.motivo == MOTIVO_SYSCALL) {
        dev.syscall = (t_syscall_id) buffer_read_uint32(paquete->buffer);
    } else if (dev.motivo == MOTIVO_PAGE_FAULT) {
        dev.pagina = buffer_read_uint32(paquete->buffer);
    }
    return dev;
}

void enviar_init_job(int fd, uint32_t jid, char* nombre_archivo) {
    uint32_t largo_nombre = strlen(nombre_archivo) + 1;

    t_paquete* paquete = paquete_create(INIT_JOB);
    paquete->buffer = buffer_create(sizeof(uint32_t) + sizeof(uint32_t) + largo_nombre);
    buffer_add_uint32(paquete->buffer, jid);
    buffer_add_string(paquete->buffer, nombre_archivo);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}

char* leer_init_job(t_paquete* paquete, uint32_t* jid) {
    *jid = buffer_read_uint32(paquete->buffer);
    return buffer_read_string(paquete->buffer);
}

void enviar_alloc(int fd, uint32_t jid, uint32_t tamanio) {
    enviar_dos_uint32(fd, SOLICITAR_ALLOC, jid, tamanio);
}

void leer_alloc(t_paquete* paquete, uint32_t* jid, uint32_t* tamanio) {
    leer_dos_uint32(paquete, jid, tamanio);
}

void enviar_free(int fd, uint32_t jid, uint32_t dir_logica) {
    enviar_dos_uint32(fd, SOLICITAR_FREE, jid, dir_logica);
}

void leer_free(t_paquete* paquete, uint32_t* jid, uint32_t* dir_logica) {
    leer_dos_uint32(paquete, jid, dir_logica);
}

uint32_t tam_parametros_tramos(uint32_t cant) {
    return 2 * sizeof(uint32_t) + cant * sizeof(t_tramo);
}

void buffer_add_tramos(t_buffer* buffer, uint32_t tamanio_total, t_tramo* tramos, uint32_t cant) {
    buffer_add_uint32(buffer, tamanio_total);
    buffer_add_uint32(buffer, cant);
    for (uint32_t i = 0; i < cant; i++) {
        buffer_add_uint32(buffer, tramos[i].dir_fisica);
        buffer_add_uint32(buffer, tramos[i].tamanio);
    }
}

t_tramo* buffer_read_tramos(t_buffer* buffer, uint32_t* tamanio_total, uint32_t* cant) {
    *tamanio_total = buffer_read_uint32(buffer);
    *cant = buffer_read_uint32(buffer);
    t_tramo* tramos = malloc((*cant > 0 ? *cant : 1) * sizeof(t_tramo));
    for (uint32_t i = 0; i < *cant; i++) {
        tramos[i].dir_fisica = buffer_read_uint32(buffer);
        tramos[i].tamanio = buffer_read_uint32(buffer);
    }
    return tramos;
}

void enviar_devolucion_load_batch(int fd, uint32_t jid, t_contexto* ctx, char* archivo,
                                  uint32_t tamanio, t_tramo* tramos, uint32_t cant) {
    uint32_t largo_archivo = strlen(archivo) + 1;
    t_paquete* paquete = crear_devolucion_syscall(jid, ctx, SYSCALL_LOAD_BATCH,
                            sizeof(uint32_t) + largo_archivo + tam_parametros_tramos(cant));
    buffer_add_string(paquete->buffer, archivo);
    buffer_add_tramos(paquete->buffer, tamanio, tramos, cant);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}

void enviar_devolucion_memoria(int fd, uint32_t jid, t_contexto* ctx, t_syscall_id syscall,
                               uint32_t tamanio, t_tramo* tramos, uint32_t cant) {
    t_paquete* paquete = crear_devolucion_syscall(jid, ctx, syscall, tam_parametros_tramos(cant));
    buffer_add_tramos(paquete->buffer, tamanio, tramos, cant);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}

char* leer_parametros_load_batch(t_buffer* buffer, uint32_t* tamanio, t_tramo** tramos, uint32_t* cant) {
    char* archivo = buffer_read_string(buffer);
    *tramos = buffer_read_tramos(buffer, tamanio, cant);
    return archivo;
}

void leer_parametros_memoria(t_buffer* buffer, uint32_t* tamanio, t_tramo** tramos, uint32_t* cant) {
    *tramos = buffer_read_tramos(buffer, tamanio, cant);
}

void enviar_crear_job(int fd, uint32_t jid, char* nombre_archivo) {
    uint32_t largo_nombre = strlen(nombre_archivo) + 1;

    t_paquete* paquete = paquete_create(CREAR_JOB);
    paquete->buffer = buffer_create(sizeof(uint32_t) + sizeof(uint32_t) + largo_nombre);
    buffer_add_uint32(paquete->buffer, jid);
    buffer_add_string(paquete->buffer, nombre_archivo);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}

char* leer_crear_job(t_paquete* paquete, uint32_t* jid) {
    *jid = buffer_read_uint32(paquete->buffer);
    return buffer_read_string(paquete->buffer);
}

void enviar_finalizar_job(int fd, uint32_t jid) {
    enviar_un_uint32(fd, FINALIZAR_JOB, jid);
}

uint32_t leer_finalizar_job(t_paquete* paquete) {
    return buffer_read_uint32(paquete->buffer);
}

void enviar_cargar_pagina(int fd, uint32_t jid, uint32_t pagina) {
    enviar_dos_uint32(fd, CARGAR_PAGINA, jid, pagina);
}

void leer_cargar_pagina(t_paquete* paquete, uint32_t* jid, uint32_t* pagina) {
    leer_dos_uint32(paquete, jid, pagina);
}

void enviar_asignar_espacio(int fd, uint32_t jid, uint32_t tamanio) {
    enviar_dos_uint32(fd, ASIGNAR_ESPACIO, jid, tamanio);
}

void leer_asignar_espacio(t_paquete* paquete, uint32_t* jid, uint32_t* tamanio) {
    leer_dos_uint32(paquete, jid, tamanio);
}

void enviar_liberar_espacio(int fd, uint32_t jid, uint32_t dir_logica) {
    enviar_dos_uint32(fd, LIBERAR_ESPACIO, jid, dir_logica);
}

void leer_liberar_espacio(t_paquete* paquete, uint32_t* jid, uint32_t* dir_logica) {
    leer_dos_uint32(paquete, jid, dir_logica);
}

void enviar_leer_datos(int fd, uint32_t jid, uint32_t dir_fisica, uint32_t tamanio) {
    t_paquete* paquete = paquete_create(LEER_DATOS);
    paquete->buffer = buffer_create(3 * sizeof(uint32_t));
    buffer_add_uint32(paquete->buffer, jid);
    buffer_add_uint32(paquete->buffer, dir_fisica);
    buffer_add_uint32(paquete->buffer, tamanio);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}

void leer_pedido_leer_datos(t_paquete* paquete, uint32_t* jid, uint32_t* dir_fisica, uint32_t* tamanio) {
    *jid        = buffer_read_uint32(paquete->buffer);
    *dir_fisica = buffer_read_uint32(paquete->buffer);
    *tamanio    = buffer_read_uint32(paquete->buffer);
}

void enviar_escribir_datos(int fd, uint32_t jid, uint32_t dir_fisica, uint32_t tamanio, void* datos) {
    t_paquete* paquete = paquete_create(ESCRIBIR_DATOS);
    paquete->buffer = buffer_create(3 * sizeof(uint32_t) + tamanio);
    buffer_add_uint32(paquete->buffer, jid);
    buffer_add_uint32(paquete->buffer, dir_fisica);
    buffer_add_uint32(paquete->buffer, tamanio);
    buffer_add(paquete->buffer, datos, tamanio);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}

void* leer_escribir_datos(t_paquete* paquete, uint32_t* jid, uint32_t* dir_fisica, uint32_t* tamanio) {
    *jid        = buffer_read_uint32(paquete->buffer);
    *dir_fisica = buffer_read_uint32(paquete->buffer);
    *tamanio    = buffer_read_uint32(paquete->buffer);

    void* datos = malloc(*tamanio > 0 ? *tamanio : 1);
    buffer_read(paquete->buffer, datos, *tamanio);
    return datos;
}

void enviar_deslockear_paginas(int fd, uint32_t jid) {
    enviar_un_uint32(fd, DESLOCKEAR_PAGINAS, jid);
}

uint32_t leer_deslockear_paginas(t_paquete* paquete) {
    return buffer_read_uint32(paquete->buffer);
}

void enviar_pedir_instruccion(int fd, uint32_t jid, uint32_t pc) {
    enviar_dos_uint32(fd, FETCH_INSTRUCCION, jid, pc);
}

void leer_pedir_instruccion(t_paquete* paquete, uint32_t* jid, uint32_t* pc) {
    leer_dos_uint32(paquete, jid, pc);
}

void enviar_instruccion(int fd, char* instruccion) {
    uint32_t largo = strlen(instruccion) + 1;

    t_paquete* paquete = paquete_create(INSTRUCCION);
    paquete->buffer = buffer_create(sizeof(uint32_t) + largo);
    buffer_add_string(paquete->buffer, instruccion);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}

char* leer_instruccion(t_paquete* paquete) {
    return buffer_read_string(paquete->buffer);
}

void enviar_respuesta(int fd, bool ok) {
    t_paquete* paquete = paquete_create(ok ? RESPUESTA_OK : RESPUESTA_ERROR);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}

void enviar_respuesta_ok_valor(int fd, uint32_t valor) {
    enviar_un_uint32(fd, RESPUESTA_OK, valor);
}

uint32_t leer_respuesta_valor(t_paquete* paquete) {
    return buffer_read_uint32(paquete->buffer);
}

void enviar_respuesta_ok_datos(int fd, void* datos, uint32_t tamanio) {
    t_paquete* paquete = paquete_create(RESPUESTA_OK);
    paquete->buffer = buffer_create(sizeof(uint32_t) + tamanio);
    buffer_add_uint32(paquete->buffer, tamanio);
    buffer_add(paquete->buffer, datos, tamanio);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}

void* leer_respuesta_datos(t_paquete* paquete, uint32_t* tamanio) {
    *tamanio = buffer_read_uint32(paquete->buffer);
    void* datos = malloc(*tamanio > 0 ? *tamanio : 1);
    buffer_read(paquete->buffer, datos, *tamanio);
    return datos;
}
void enviar_devolucion_checkpoint(int fd, uint32_t jid, t_contexto* ctx, t_syscall_id syscall,
                                  char* nombre, uint32_t tamanio, t_tramo* tramos, uint32_t cant) {
    uint32_t largo_nombre = strlen(nombre) + 1;
    t_paquete* paquete = crear_devolucion_syscall(jid, ctx, syscall,
                            sizeof(uint32_t) + largo_nombre + tam_parametros_tramos(cant));
    buffer_add_string(paquete->buffer, nombre);
    buffer_add_tramos(paquete->buffer, tamanio, tramos, cant);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}

void enviar_devolucion_delete_checkpoint(int fd, uint32_t jid, t_contexto* ctx, char* nombre) {
    uint32_t largo_nombre = strlen(nombre) + 1;
    t_paquete* paquete = crear_devolucion_syscall(jid, ctx, SYSCALL_DELETE_CHECKPOINT,
                            sizeof(uint32_t) + largo_nombre);
    buffer_add_string(paquete->buffer, nombre);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}

char* leer_parametros_checkpoint(t_buffer* buffer, uint32_t* tamanio, t_tramo** tramos, uint32_t* cant) {
    char* nombre = buffer_read_string(buffer);
    *tramos = buffer_read_tramos(buffer, tamanio, cant);
    return nombre;
}

char* leer_parametros_delete_checkpoint(t_buffer* buffer) {
    return buffer_read_string(buffer);
}

void enviar_guardar_checkpoint(int fd, char* nombre, uint32_t tamanio, void* datos) {
    uint32_t largo_nombre = strlen(nombre) + 1;
    t_paquete* paquete = paquete_create(GUARDAR_CHECKPOINT);
    paquete->buffer = buffer_create(sizeof(uint32_t) + largo_nombre + sizeof(uint32_t) + tamanio);
    buffer_add_string(paquete->buffer, nombre);
    buffer_add_uint32(paquete->buffer, tamanio);
    buffer_add(paquete->buffer, datos, tamanio);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}

void* leer_guardar_checkpoint(t_paquete* paquete, char** nombre, uint32_t* tamanio) {
    *nombre  = buffer_read_string(paquete->buffer);
    *tamanio = buffer_read_uint32(paquete->buffer);
    void* datos = malloc(*tamanio > 0 ? *tamanio : 1);
    buffer_read(paquete->buffer, datos, *tamanio);
    return datos;
}

void enviar_cargar_checkpoint(int fd, char* nombre, uint32_t tamanio) {
    uint32_t largo_nombre = strlen(nombre) + 1;
    t_paquete* paquete = paquete_create(CARGAR_CHECKPOINT);
    paquete->buffer = buffer_create(sizeof(uint32_t) + largo_nombre + sizeof(uint32_t));
    buffer_add_string(paquete->buffer, nombre);
    buffer_add_uint32(paquete->buffer, tamanio);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}

char* leer_cargar_checkpoint(t_paquete* paquete, uint32_t* tamanio) {
    char* nombre = buffer_read_string(paquete->buffer);
    *tamanio = buffer_read_uint32(paquete->buffer);
    return nombre;
}

void enviar_eliminar_checkpoint(int fd, char* nombre) {
    uint32_t largo_nombre = strlen(nombre) + 1;
    t_paquete* paquete = paquete_create(ELIMINAR_CHECKPOINT);
    paquete->buffer = buffer_create(sizeof(uint32_t) + largo_nombre);
    buffer_add_string(paquete->buffer, nombre);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}

char* leer_eliminar_checkpoint(t_paquete* paquete) {
    return buffer_read_string(paquete->buffer);
}

void enviar_handshake_ok_valor(int fd, uint32_t valor) {
    enviar_un_uint32(fd, HANDSHAKE_OK, valor);
}
