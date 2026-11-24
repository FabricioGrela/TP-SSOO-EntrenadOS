#include "journaling.h"
#include "config_storage.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <ctype.h>

/* ---- Estado del journal --------------------------------------------------- */
/* Todas las funciones de este módulo se llaman con el mutex del filesystem tomado. */

static struct {
    FILE*    archivo;
    char     path[4096];
    uint32_t tam_bloque;
    int      retardo_commit_ms;
    int      sync_marca_applied;     /* si es 0, la marca APPLIED no se fuerza a disco */
    uint32_t proximo_id;
    t_log*   logger;
} journal = { .archivo = NULL, .proximo_id = 1 };

/* ---- Utilidades ----------------------------------------------------------- */

static void esperar_acceso(void) {
    if (journal.retardo_commit_ms <= 0) return;
    struct timespec ts;
    ts.tv_sec  = journal.retardo_commit_ms / 1000;
    ts.tv_nsec = (long)(journal.retardo_commit_ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

static int sincronizar(void) {
    if (journal.archivo == NULL) return -1;
    if (fflush(journal.archivo) != 0) return -1;
    if (fsync(fileno(journal.archivo)) != 0) return -1;
    return 0;
}

static int valor_hex(char c) {
    if (!isxdigit(c)) return -1;

    char digito[2] = { c, '\0' };                   
    return strtol(digito, NULL, 16); 
}

/* ---- Formato de las líneas de un asiento ----------------------------------- */
/*
 *   RECORD_STARTED: <id>
 *   OP_DIR: Directorio <n> - Checkpoint "<nombre>" - Tamaño <bytes> - Bloque Inicial 0x<hex>
 *   OP_DIR: Directorio <n> - Checkpoint "<nombre>" - Liberada
 *   OP_FAT: Entrada 0x<hex> -> Valor 0x<hex>
 *   OP_WRITE: Bloque 0x<hex> - Contenido: <hexa>
 *   RECORD_COMMITED <id>
 *   RECORD_APPLIED <id>
 */

/* Devuelve la línea (sin '\n') de una modificación. La libera quien llama. */
static char* formatear_modificacion(const t_modificacion* m) {
    size_t capacidad = 256 + 2 * (size_t)journal.tam_bloque;
    char* linea = malloc(capacidad);
    if (linea == NULL) return NULL;

    switch (m->tipo) {
        case MOD_DIR_OCUPAR:
            snprintf(linea, capacidad,
                     "OP_DIR: Directorio %u - Checkpoint \"%s\" - Tamaño %u - Bloque Inicial 0x%08X",
                     m->indice, m->nombre, m->tamanio, m->valor);
            break;
        case MOD_DIR_LIBERAR:
            snprintf(linea, capacidad,
                     "OP_DIR: Directorio %u - Checkpoint \"%s\" - Liberada", m->indice, m->nombre);
            break;
        case MOD_FAT:
            snprintf(linea, capacidad, "OP_FAT: Entrada 0x%08X -> Valor 0x%08X", m->indice, m->valor);
            break;
        case MOD_WRITE: {
            int n = snprintf(linea, capacidad, "OP_WRITE: Bloque 0x%08X - Contenido: ", m->indice);
            for (uint32_t i = 0; i < journal.tam_bloque; i++) {
                n += snprintf(linea + n, capacidad - (size_t)n, "%02X", m->contenido[i]);
            }
            break;
        }
    }
    return linea;
}

/* Interpreta una línea OP_*. Devuelve 0 si pudo, -1 si está corrupta. Todo el texto tiene que coincidir. */
static int parsear_modificacion(const char* linea, t_modificacion* m) {
    unsigned int indice, tamanio, valor;
    char nombre[FS_NOMBRE_MAX];
    int n = 0;

    memset(m, 0, sizeof(*m));

    if (sscanf(linea, "OP_DIR: Directorio %u - Checkpoint \"%22[^\"]\" - Tamaño %u - Bloque Inicial 0x%x%n",
               &indice, nombre, &tamanio, &valor, &n) == 4 && n > 0 && linea[n] == '\0') {
        m->tipo = MOD_DIR_OCUPAR;
        m->indice = indice;
        m->tamanio = tamanio;
        m->valor = valor;
        strncpy(m->nombre, nombre, FS_NOMBRE_MAX - 1);
        return 0;
    }

    n = 0;
    if (sscanf(linea, "OP_DIR: Directorio %u - Checkpoint \"%22[^\"]\" - Liberada%n", &indice, nombre, &n) == 2
        && n > 0 && linea[n] == '\0') {
        m->tipo = MOD_DIR_LIBERAR;
        m->indice = indice;
        strncpy(m->nombre, nombre, FS_NOMBRE_MAX - 1);
        return 0;
    }

    n = 0;
    if (sscanf(linea, "OP_FAT: Entrada 0x%x -> Valor 0x%x%n", &indice, &valor, &n) == 2
        && n > 0 && linea[n] == '\0') {
        m->tipo = MOD_FAT;
        m->indice = indice;
        m->valor = valor;
        return 0;
    }

    n = 0;
    if (sscanf(linea, "OP_WRITE: Bloque 0x%x - Contenido: %n", &indice, &n) == 1 && n > 0) {
        const char* hexa = linea + n;
        if (strlen(hexa) != 2 * (size_t)journal.tam_bloque) return -1;

        uint8_t* contenido = malloc(journal.tam_bloque);
        if (contenido == NULL) return -1;
        for (uint32_t i = 0; i < journal.tam_bloque; i++) {
            int alto = valor_hex(hexa[2 * i]), bajo = valor_hex(hexa[2 * i + 1]);
            if (alto < 0 || bajo < 0) {
                free(contenido);
                return -1;
            }
            contenido[i] = (uint8_t)(alto * 16 + bajo);
        }
        m->tipo = MOD_WRITE;
        m->indice = indice;
        m->contenido = contenido;
        return 0;
    }

    return -1;
}


static void recortar_linea_incompleta(const char* path) {
    FILE* f = fopen(path, "r+b");
    if (f == NULL) return;

    if (fseeko(f, 0, SEEK_END) != 0) {
        fclose(f);
        return;
    }
    off_t tamanio = ftello(f);
    off_t pos = tamanio;

    while (pos > 0) {
        if (fseeko(f, pos - 1, SEEK_SET) != 0) break;
        if (fgetc(f) == '\n') break;
        pos--;
    }

    if (pos < tamanio) {
        fflush(f);
        if (ftruncate(fileno(f), pos) != 0) { /* si no se pudo, el parser igual ignora la línea sin '\n' */ }
    }
    fclose(f);
}

int journal_abrir(t_config_storage config, t_log* logger, bool vaciar) {
    size_t len = strlen(config.path_storage);
    snprintf(journal.path, sizeof(journal.path), "%s%s%s",
             config.path_storage, (len > 0 && config.path_storage[len - 1] == '/') ? "" : "/", JOURNAL_ARCHIVO);

    journal.tam_bloque = (uint32_t)config.tam_bloque;
    journal.retardo_commit_ms = config.retardo_commit;
    journal.sync_marca_applied = config.sync_aplicacion;
    journal.logger = logger;
    journal.proximo_id = 1;

    if (vaciar) {
        /* Volumen nuevo: un journal viejo describiría otro volumen, no hay que aplicarlo */
        FILE* f = fopen(journal.path, "wb");
        if (f == NULL) {
            log_error(logger, "No se pudo crear el journal %s: %s", journal.path, strerror(errno));
            return -1;
        }
        fclose(f);
    } else {
        recortar_linea_incompleta(journal.path);
    }

    journal.archivo = fopen(journal.path, "ab");
    if (journal.archivo == NULL) {
        log_error(logger, "No se pudo abrir el journal %s: %s", journal.path, strerror(errno));
        return -1;
    }
    return 0;
}

void journal_cerrar(void) {
    if (journal.archivo != NULL) {
        fflush(journal.archivo);
        fclose(journal.archivo);
        journal.archivo = NULL;
    }
}

/* ---- Armado de un asiento ------------------------------------------------------ */

t_asiento* journal_asiento_nuevo(const char* checkpoint) {
    t_asiento* a = calloc(1, sizeof(t_asiento));
    if (a == NULL) return NULL;
    a->id = journal.proximo_id++;
    a->valido = true;
    strncpy(a->nombre, checkpoint, FS_NOMBRE_MAX - 1);
    return a;
}

static t_modificacion* agregar_modificacion(t_asiento* a) {
    if (a->cant == a->capacidad) {
        uint32_t nueva = a->capacidad ? a->capacidad * 2 : 8;
        t_modificacion* mods = realloc(a->mods, (size_t)nueva * sizeof(t_modificacion));
        if (mods == NULL) return NULL;
        a->mods = mods;
        a->capacidad = nueva;
    }
    t_modificacion* m = &a->mods[a->cant++];
    memset(m, 0, sizeof(*m));
    return m;
}

void journal_agregar_dir_ocupar(t_asiento* a, uint32_t entrada, const char* nombre,
                                uint32_t tamanio, uint32_t primer_bloque) {
    t_modificacion* m = agregar_modificacion(a);
    if (m == NULL) { a->valido = false; return; }
    m->tipo = MOD_DIR_OCUPAR;
    m->indice = entrada;
    m->tamanio = tamanio;
    m->valor = primer_bloque;
    strncpy(m->nombre, nombre, FS_NOMBRE_MAX - 1);
}

void journal_agregar_dir_liberar(t_asiento* a, uint32_t entrada, const char* nombre) {
    t_modificacion* m = agregar_modificacion(a);
    if (m == NULL) { a->valido = false; return; }
    m->tipo = MOD_DIR_LIBERAR;
    m->indice = entrada;
    strncpy(m->nombre, nombre, FS_NOMBRE_MAX - 1);
}

void journal_agregar_fat(t_asiento* a, uint32_t entrada, uint32_t valor) {
    t_modificacion* m = agregar_modificacion(a);
    if (m == NULL) { a->valido = false; return; }
    m->tipo = MOD_FAT;
    m->indice = entrada;
    m->valor = valor;
}

uint8_t* journal_agregar_write(t_asiento* a, uint32_t bloque) {
    t_modificacion* m = agregar_modificacion(a);
    if (m == NULL) { a->valido = false; return NULL; }
    m->tipo = MOD_WRITE;
    m->indice = bloque;
    m->contenido = calloc(1, journal.tam_bloque);
    if (m->contenido == NULL) a->valido = false;
    return m->contenido;
}

void journal_asiento_destruir(t_asiento* a) {
    if (a == NULL) return;
    for (uint32_t i = 0; i < a->cant; i++) free(a->mods[i].contenido);
    free(a->mods);
    free(a);
}

/* ---- Procedimiento de uso -------------------------------------------------------- */

int journal_registrar(t_asiento* a) {
    if (!a->valido) return -1;

    log_info(journal.logger, "## Asiento iniciado: %u", a->id);
    if (fprintf(journal.archivo, "RECORD_STARTED: %u\n", a->id) < 0) return -1;

    for (uint32_t i = 0; i < a->cant; i++) {
        char* linea = formatear_modificacion(&a->mods[i]);
        if (linea == NULL) return -1;
        int escrito = fprintf(journal.archivo, "%s\n", linea);
        log_info(journal.logger, "## Asiento: %u - Modificacion: %s", a->id, linea);
        free(linea);
        if (escrito < 0) return -1;
    }

    /* El asiento completo tiene que estar en disco ANTES de marcarlo como commiteado */
    if (sincronizar() != 0) return -1;

    esperar_acceso();

    if (fprintf(journal.archivo, "RECORD_COMMITED %u\n", a->id) < 0) return -1;
    if (sincronizar() != 0) return -1;

    a->commit = true;
    log_info(journal.logger, "## Nueva marca en asiento: %u: - COMMIT", a->id);
    return 0;
}

int journal_marcar_applied(t_asiento* a) {
    if (fprintf(journal.archivo, "RECORD_APPLIED %u\n", a->id) < 0) return -1;

    /* Es opcional forzarla a disco: si la marca se pierde, al reiniciar el asiento se re-aplica
     * y, como las operaciones son idempotentes, el resultado es el mismo. */
    if (journal.sync_marca_applied && sincronizar() != 0) return -1;

    a->applied = true;
    log_info(journal.logger, "## Nueva marca en asiento: %u: - APPLIED", a->id);
    return 0;
}

/* ---- Recuperación ----------------------------------------------------------------- */

static t_asiento* buscar_asiento(t_asiento** asientos, uint32_t cantidad, uint32_t id) {
    for (uint32_t i = cantidad; i > 0; i--) {
        if (asientos[i - 1]->id == id) return asientos[i - 1];
    }
    return NULL;
}

t_asiento** journal_leer_asientos(uint32_t* cantidad) {
    *cantidad = 0;

    FILE* f = fopen(journal.path, "rb");
    if (f == NULL) return NULL;

    t_asiento** asientos = NULL;
    uint32_t cant = 0, capacidad = 0, maximo_id = 0;
    t_asiento* actual = NULL;

    char* linea = NULL;
    size_t tam_linea = 0;
    ssize_t leido;

    while ((leido = getline(&linea, &tam_linea, f)) != -1) {
        if (leido == 0 || linea[leido - 1] != '\n') break;      /* línea cortada por una caída: se ignora */
        linea[leido - 1] = '\0';

        unsigned int id;

        if (strncmp(linea, "RECORD_STARTED:", 15) == 0) {
            if (sscanf(linea, "RECORD_STARTED: %u", &id) != 1) { actual = NULL; continue; }

            if (cant == capacidad) {
                capacidad = capacidad ? capacidad * 2 : 16;
                asientos = realloc(asientos, (size_t)capacidad * sizeof(t_asiento*));
            }
            actual = calloc(1, sizeof(t_asiento));
            actual->id = id;
            actual->valido = true;
            asientos[cant++] = actual;
            if (id > maximo_id) maximo_id = id;

        } else if (strncmp(linea, "RECORD_COMMITED ", 16) == 0) {
            if (sscanf(linea, "RECORD_COMMITED %u", &id) == 1) {
                t_asiento* a = buscar_asiento(asientos, cant, id);
                if (a) a->commit = true;
            }

        } else if (strncmp(linea, "RECORD_APPLIED ", 15) == 0) {
            if (sscanf(linea, "RECORD_APPLIED %u", &id) == 1) {
                t_asiento* a = buscar_asiento(asientos, cant, id);
                if (a) a->applied = true;
            }

        } else if (strncmp(linea, "OP_", 3) == 0 && actual != NULL && !actual->commit) {
            t_modificacion m;
            if (parsear_modificacion(linea, &m) != 0) {
                actual->valido = false;
                continue;
            }
            if (actual->cant == actual->capacidad) {
                actual->capacidad = actual->capacidad ? actual->capacidad * 2 : 8;
                actual->mods = realloc(actual->mods, (size_t)actual->capacidad * sizeof(t_modificacion));
            }
            actual->mods[actual->cant++] = m;
            if (m.tipo == MOD_DIR_OCUPAR) strncpy(actual->nombre, m.nombre, FS_NOMBRE_MAX - 1);
        }
    }

    free(linea);
    fclose(f);

    if (maximo_id >= journal.proximo_id) journal.proximo_id = maximo_id + 1;

    *cantidad = cant;
    return asientos;
}

void journal_liberar_asientos(t_asiento** asientos, uint32_t cantidad) {
    for (uint32_t i = 0; i < cantidad; i++) journal_asiento_destruir(asientos[i]);
    free(asientos);
}