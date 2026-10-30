#include <string.h>
#include <stdlib.h>
#include <utils/mensajes.h>

// ---------------- Planificador -> Core ----------------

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
    t_paquete* paquete = paquete_create(INTERRUPCION);
    paquete->buffer = buffer_create(sizeof(uint32_t));
    buffer_add_uint32(paquete->buffer, jid);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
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
    t_paquete* paquete = paquete_create(RESPUESTA_SYSCALL);
    paquete->buffer = buffer_create(sizeof(uint32_t));
    buffer_add_uint32(paquete->buffer, valor);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}

// ---------------- Core -> Planificador ----------------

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
    paquete->buffer = buffer_create(sizeof(uint32_t)
                                    + sizeof(uint32_t) + largo_nombre);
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
    t_paquete* paquete = paquete_create(SOLICITAR_ALLOC);
    paquete->buffer = buffer_create(2 * sizeof(uint32_t));
    buffer_add_uint32(paquete->buffer, jid);
    buffer_add_uint32(paquete->buffer, tamanio);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}

void leer_alloc(t_paquete* paquete, uint32_t* jid, uint32_t* tamanio) {
    *jid = buffer_read_uint32(paquete->buffer);
    *tamanio = buffer_read_uint32(paquete->buffer);
}

void enviar_free(int fd, uint32_t jid, uint32_t dir_logica) {
    t_paquete* paquete = paquete_create(SOLICITAR_FREE);
    paquete->buffer = buffer_create(2 * sizeof(uint32_t));
    buffer_add_uint32(paquete->buffer, jid);
    buffer_add_uint32(paquete->buffer, dir_logica);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}

void leer_free(t_paquete* paquete, uint32_t* jid, uint32_t* dir_logica) {
    *jid = buffer_read_uint32(paquete->buffer);
    *dir_logica = buffer_read_uint32(paquete->buffer);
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

// ---------------- Planificador -> Placa ----------------

void enviar_crear_job(int fd, uint32_t jid, char* nombre_archivo) {
    uint32_t largo_nombre = strlen(nombre_archivo) + 1;

    t_paquete* paquete = paquete_create(CREAR_JOB);
    paquete->buffer = buffer_create(sizeof(uint32_t)
                                    + sizeof(uint32_t) + largo_nombre);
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
    t_paquete* paquete = paquete_create(FINALIZAR_JOB);
    paquete->buffer = buffer_create(sizeof(uint32_t));
    buffer_add_uint32(paquete->buffer, jid);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}

uint32_t leer_finalizar_job(t_paquete* paquete) {
    return buffer_read_uint32(paquete->buffer);
}

// ---------------- Core -> Placa ----------------

void enviar_pedir_instruccion(int fd, uint32_t jid, uint32_t pc) {
    t_paquete* paquete = paquete_create(FETCH_INSTRUCCION);
    paquete->buffer = buffer_create(sizeof(uint32_t) + sizeof(uint32_t));
    buffer_add_uint32(paquete->buffer, jid);
    buffer_add_uint32(paquete->buffer, pc);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}

void leer_pedir_instruccion(t_paquete* paquete, uint32_t* jid, uint32_t* pc) {
    *jid = buffer_read_uint32(paquete->buffer);
    *pc  = buffer_read_uint32(paquete->buffer);
}

// ---------------- Placa -> Core ----------------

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

// ---------------- Respuestas genéricas ----------------

void enviar_respuesta(int fd, bool ok) {
    t_paquete* paquete = paquete_create(ok ? RESPUESTA_OK : RESPUESTA_ERROR);
    enviar_paquete(paquete, fd);
    paquete_destroy(paquete);
}