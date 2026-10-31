// Prueba de la memoria de la Placa (Check 3). Se conecta como si fuera un Core.
//
// Requiere la Placa corriendo con placa_test.config:
//   TAM_MEMORIA=256, TAM_PAGINA=64 (4 marcos), TAM_OFFLOAD=1024 (16 slots)
//
// Uso: ./placa_memoria_prueba [--pausas]
//   --pausas: se detiene en un punto clave para que corras INFO y TLS en la
//             consola de la Placa.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <commons/log.h>
#include <utils/conexion.h>
#include <utils/paquete.h>
#include <utils/buffer.h>

#define IP "127.0.0.1"
#define PUERTO "8081"
#define TAM_PAGINA 64
#define ARCHIVO_JOB "job_prueba.txt"   // debe existir en placa/scripts/

static int fd;
static int pruebas = 0, fallos = 0;
static bool con_pausas = false;

#define CHECK(cond, desc) do { \
    pruebas++; \
    if (cond) printf("  [OK]    %s\n", desc); \
    else { printf("  [FALLO] %s\n", desc); fallos++; } \
} while (0)

// --- Helpers de protocolo ----------------------------------------------------

static t_paquete* enviar_y_recibir(t_paquete* p) {
    enviar_paquete(p, fd);
    paquete_destroy(p);
    return recibir_paquete(fd);
}

static t_paquete* pedir(op_code op, int cant, uint32_t v0, uint32_t v1) {
    t_paquete* p = paquete_create(op);
    if (cant > 0) {
        p->buffer = buffer_create(cant * sizeof(uint32_t));
        buffer_add_uint32(p->buffer, v0);
        if (cant > 1) buffer_add_uint32(p->buffer, v1);
    }
    return enviar_y_recibir(p);
}

static int codigo(t_paquete* r) {
    if (r == NULL) return -1;
    int c = r->codigo_operacion;
    paquete_destroy(r);
    return c;
}

// Pedidos que devuelven un uint32 en la respuesta OK (ALLOC, OBTENER_MARCO).
static int pedir_con_valor(op_code op, uint32_t a, uint32_t b, uint32_t* valor) {
    t_paquete* r = pedir(op, 2, a, b);
    if (r == NULL) return -1;
    int c = r->codigo_operacion;
    if (c == RESPUESTA_OK && r->buffer != NULL) *valor = buffer_read_uint32(r->buffer);
    paquete_destroy(r);
    return c;
}

static int crear_job(uint32_t jid, char* archivo) {
    t_paquete* p = paquete_create(CREAR_JOB);
    p->buffer = buffer_create(sizeof(uint32_t) + sizeof(uint32_t) + strlen(archivo) + 1);
    buffer_add_uint32(p->buffer, jid);
    buffer_add_string(p->buffer, archivo);
    return codigo(enviar_y_recibir(p));
}

static int alloc(uint32_t jid, uint32_t tam, uint32_t* dir) { return pedir_con_valor(ASIGNAR_ESPACIO, jid, tam, dir); }
static int obtener_marco(uint32_t jid, uint32_t pag, uint32_t* marco) { return pedir_con_valor(OBTENER_MARCO, jid, pag, marco); }
static int cargar_pagina(uint32_t jid, uint32_t pag) { return codigo(pedir(CARGAR_PAGINA, 2, jid, pag)); }
static int liberar(uint32_t jid, uint32_t dir) { return codigo(pedir(LIBERAR_ESPACIO, 2, jid, dir)); }
static int deslockear(uint32_t jid) { return codigo(pedir(DESLOCKEAR_PAGINAS, 1, jid, 0)); }
static int finalizar(uint32_t jid) { return codigo(pedir(FINALIZAR_JOB, 1, jid, 0)); }
static int fetch(uint32_t jid, uint32_t pc) { return codigo(pedir(FETCH_INSTRUCCION, 2, jid, pc)); }

static int escribir_u32(uint32_t jid, uint32_t dir_fisica, uint32_t valor) {
    t_paquete* p = paquete_create(ESCRIBIR_DATOS);
    p->buffer = buffer_create(3 * sizeof(uint32_t) + sizeof(uint32_t));
    buffer_add_uint32(p->buffer, jid);
    buffer_add_uint32(p->buffer, dir_fisica);
    buffer_add_uint32(p->buffer, sizeof(uint32_t));
    buffer_add(p->buffer, &valor, sizeof(uint32_t));
    return codigo(enviar_y_recibir(p));
}

static int leer_u32(uint32_t jid, uint32_t dir_fisica, uint32_t* valor) {
    t_paquete* p = paquete_create(LEER_DATOS);
    p->buffer = buffer_create(3 * sizeof(uint32_t));
    buffer_add_uint32(p->buffer, jid);
    buffer_add_uint32(p->buffer, dir_fisica);
    buffer_add_uint32(p->buffer, sizeof(uint32_t));
    t_paquete* r = enviar_y_recibir(p);
    if (r == NULL) return -1;
    int c = r->codigo_operacion;
    if (c == RESPUESTA_OK && r->buffer != NULL) {
        uint32_t tam = buffer_read_uint32(r->buffer);
        if (tam == sizeof(uint32_t)) buffer_read(r->buffer, valor, sizeof(uint32_t));
    }
    paquete_destroy(r);
    return c;
}

// Lo que hace la MMU: pide el marco; si hay Page Fault, la carga y reintenta.
// La página queda lockeada.
static uint32_t acceder_pagina(uint32_t jid, uint32_t pag) {
    uint32_t marco = 0;
    int c = obtener_marco(jid, pag, &marco);
    if (c == RESPUESTA_PAGE_FAULT) {
        cargar_pagina(jid, pag);
        c = obtener_marco(jid, pag, &marco);
    }
    if (c != RESPUESTA_OK) printf("  (acceder_pagina JID %u pág %u falló: %d)\n", jid, pag, c);
    return marco;
}

static void pausa(char* mensaje) {
    if (!con_pausas) return;
    printf("\n>>> %s\n>>> Presioná Enter para continuar...", mensaje);
    fflush(stdout);
    getchar();
}

#define PATRON(pag) (0xAAAA0000u + (pag))

// --- Pruebas ----------------------------------------------------------------

int main(int argc, char* argv[]) {
    con_pausas = (argc > 1 && strcmp(argv[1], "--pausas") == 0);
    t_log* logger = log_create("placa_memoria_prueba.log", "TEST", false, LOG_LEVEL_INFO);

    fd = crear_conexion(IP, PUERTO, logger);
    if (fd == -1) { printf("No se pudo conectar a la Placa en %s:%s\n", IP, PUERTO); return 1; }

    t_paquete* hs = paquete_create(HANDSHAKE_CORE);
    enviar_paquete(hs, fd);
    paquete_destroy(hs);
    t_paquete* ok = recibir_paquete(fd);
    printf("== Handshake ==\n");
    CHECK(ok != NULL && ok->codigo_operacion == HANDSHAKE_OK, "la Placa confirma el handshake");
    if (ok) paquete_destroy(ok);

    printf("\n== 1. Jobs e instrucciones ==\n");
    CHECK(crear_job(1, ARCHIVO_JOB) == RESPUESTA_OK, "CREAR_JOB 1");
    CHECK(crear_job(1, ARCHIVO_JOB) == RESPUESTA_ERROR, "CREAR_JOB 1 repetido da ERROR");
    CHECK(fetch(1, 0) == INSTRUCCION, "FETCH de la instrucción 0");

    printf("\n== 2. ALLOC / FREE ==\n");
    uint32_t dir0 = 99, dir1 = 99, dir2 = 99, dir_x = 0;
    CHECK(alloc(1, 5 * TAM_PAGINA, &dir0) == RESPUESTA_OK && dir0 == 0, "ALLOC 320 bytes -> dir lógica 0");
    CHECK(alloc(1, 10, &dir1) == RESPUESTA_OK && dir1 == 5 * TAM_PAGINA, "ALLOC 10 bytes -> empieza en página nueva (320)");
    CHECK(liberar(1, dir1) == RESPUESTA_OK, "FREE de esa asignación");
    CHECK(alloc(1, TAM_PAGINA, &dir2) == RESPUESTA_OK && dir2 == dir1, "ALLOC reutiliza el hueco liberado");
    CHECK(liberar(1, 7) == RESPUESTA_ERROR, "FREE de dirección que no es inicio de asignación -> ERROR");
    CHECK(alloc(1, 100 * TAM_PAGINA, &dir_x) == RESPUESTA_SIN_ESPACIO, "ALLOC que excede el Offload -> SIN_ESPACIO");

    printf("\n== 3. Page Fault, carga y acceso ==\n");
    uint32_t marco = 0, valor = 0;
    CHECK(obtener_marco(1, 0, &marco) == RESPUESTA_PAGE_FAULT, "OBTENER_MARCO de página no residente -> PAGE_FAULT");
    CHECK(obtener_marco(1, 50, &marco) == RESPUESTA_ERROR, "OBTENER_MARCO de página no asignada -> ERROR");
    CHECK(cargar_pagina(1, 0) == RESPUESTA_OK, "CARGAR_PAGINA 0");
    CHECK(obtener_marco(1, 0, &marco) == RESPUESTA_OK, "OBTENER_MARCO 0 ahora responde marco");
    CHECK(leer_u32(1, marco * TAM_PAGINA, &valor) == RESPUESTA_OK && valor == 0, "página nueva se lee en ceros");
    CHECK(escribir_u32(1, marco * TAM_PAGINA, PATRON(0)) == RESPUESTA_OK, "ESCRIBIR_DATOS");
    CHECK(leer_u32(1, marco * TAM_PAGINA, &valor) == RESPUESTA_OK && valor == PATRON(0), "LEER_DATOS devuelve lo escrito");
    CHECK(leer_u32(1, 256, &valor) == RESPUESTA_ERROR, "lectura fuera de la memoria -> ERROR");
    CHECK(deslockear(1) == RESPUESTA_OK, "DESLOCKEAR_PAGINAS");

    printf("\n== 4. Reemplazo de páginas (4 marcos, 5 páginas) ==\n");
    for (uint32_t p = 1; p <= 3; p++) {
        uint32_t m = acceder_pagina(1, p);
        escribir_u32(1, m * TAM_PAGINA, PATRON(p));
        deslockear(1);
    }
    // Memoria llena (páginas 0..3). Esta carga fuerza un reemplazo.
    uint32_t m4 = acceder_pagina(1, 4);
    CHECK(escribir_u32(1, m4 * TAM_PAGINA, PATRON(4)) == RESPUESTA_OK, "página 4 cargada y escrita (hubo reemplazo)");
    deslockear(1);

    int victima = -1, residentes = 0;
    for (uint32_t p = 0; p <= 3; p++) {
        uint32_t m;
        int c = obtener_marco(1, p, &m);
        if (c == RESPUESTA_PAGE_FAULT) victima = (int) p;
        else if (c == RESPUESTA_OK) residentes++;
    }
    deslockear(1);
    CHECK(victima != -1 && residentes == 3, "exactamente una de las páginas 0..3 fue desalojada");
    printf("         (víctima: página %d)\n", victima);

    // Con LRU la víctima tiene que ser la página 0 (la menos recientemente usada).
    // Con CLOCK-M depende del puntero, así que solo se verifica con LRU.
    printf("         (con ALGORITMO_REEMPLAZO=LRU la víctima esperada es la 0)\n");

    // Verifica que el contenido sobrevive al viaje memoria -> Offload -> memoria.
    printf("  Releyendo todas las páginas (fuerza más reemplazos)...\n");
    bool contenido_ok = true;
    for (uint32_t p = 0; p <= 4; p++) {
        uint32_t m = acceder_pagina(1, p);
        uint32_t v = 0;
        leer_u32(1, m * TAM_PAGINA, &v);
        if (v != PATRON(p)) { printf("  página %u: esperaba 0x%X y leí 0x%X\n", p, PATRON(p), v); contenido_ok = false; }
        deslockear(1);
    }
    CHECK(contenido_ok, "el contenido de las 5 páginas se conserva tras pasar por el Offload");

    printf("\n== 5. Todas las páginas lockeadas ==\n");
    CHECK(finalizar(1) == RESPUESTA_OK, "FINALIZAR_JOB 1 (libera marcos y Offload)");
    CHECK(crear_job(2, ARCHIVO_JOB) == RESPUESTA_OK, "CREAR_JOB 2");
    uint32_t dir_j2 = 0;
    CHECK(alloc(2, 5 * TAM_PAGINA, &dir_j2) == RESPUESTA_OK, "ALLOC 5 páginas para el Job 2");
    for (uint32_t p = 0; p <= 3; p++) acceder_pagina(2, p);   // sin deslockear
    pausa("Job 2 tiene 4 páginas lockeadas. En la Placa corré INFO (lockeados=4) y TLS.");
    CHECK(cargar_pagina(2, 4) == RESPUESTA_ERROR, "con todo lockeado, CARGAR_PAGINA no encuentra víctima -> ERROR");
    deslockear(2);
    CHECK(cargar_pagina(2, 4) == RESPUESTA_OK, "tras deslockear, CARGAR_PAGINA funciona");

    printf("\n== 6. Limpieza ==\n");
    CHECK(finalizar(2) == RESPUESTA_OK, "FINALIZAR_JOB 2");
    CHECK(finalizar(2) == RESPUESTA_ERROR, "FINALIZAR_JOB 2 repetido -> ERROR");
    pausa("En la Placa corré INFO: tiene que mostrar 0 Jobs, 0 marcos ocupados y 0% de Offload.");

    printf("\n== Resultado: %d/%d pruebas OK ==\n", pruebas - fallos, pruebas);
    log_destroy(logger);
    return fallos == 0 ? 0 : 1;
}
