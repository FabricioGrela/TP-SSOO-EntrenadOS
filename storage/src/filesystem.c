#include "filesystem.h"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

/* ---- Estado global del filesystem ---------------------------------------- */

typedef struct {
    FILE*          archivo;
    size_t         tam_volumen;

    uint32_t       tam_bloque;
    uint32_t       cant_bloques;
    uint32_t       bloques_directorio;
    uint32_t       bloques_fat;

    uint32_t       inicio_fat;          /* primer bloque de la FAT */
    uint32_t       inicio_dir;          /* primer bloque del directorio */
    uint32_t       inicio_datos;        /* primer bloque de datos */

    uint32_t       fat_entradas_por_bloque;
    uint32_t       dir_entradas_por_bloque;

    int            retardo_ms;
    int            sync_aplicacion;
    t_log*         logger;
    pthread_mutex_t mutex;              /* protege FAT y directorio */
} t_fs;

static t_fs fs = { .archivo = NULL, .mutex = PTHREAD_MUTEX_INITIALIZER };

/* ---- Utilidades ---------------------------------------------------------- */

static void esperar_acceso(void) {
    if (fs.retardo_ms <= 0) return;
    struct timespec ts;
    ts.tv_sec  = fs.retardo_ms / 1000;
    ts.tv_nsec = (long)(fs.retardo_ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

static uint32_t bloques_necesarios(uint32_t tamanio) {
    /* Un Checkpoint ocupa al menos un bloque, así su entrada siempre apunta a un bloque válido */
    if (tamanio == 0) return 1;
    return (tamanio + fs.tam_bloque - 1) / fs.tam_bloque;
}

static int nombre_valido(const char* nombre) {
    if (nombre == NULL) return 0;
    size_t len = strlen(nombre);
    return len > 0 && len < FS_NOMBRE_MAX;
}

static void sincronizar(void) {
    fflush(fs.archivo);
    fsync(fileno(fs.archivo));
}

static void sincronizar_aplicacion(void) {
    if (fs.sync_aplicacion) sincronizar();
}
/* ---- Acceso crudo al archivo --------------------------------------------- */

static uint64_t offset_bloque(uint32_t numero) {
    return (uint64_t)numero * fs.tam_bloque;
}
 
static int leer_bytes(uint64_t offset, void* destino, size_t cantidad) {
    if (fseeko(fs.archivo, (off_t)offset, SEEK_SET) != 0 ||
        fread(destino, 1, cantidad, fs.archivo) != cantidad) {
        log_error(fs.logger, "Error de lectura en el volumen (offset %llu)", (unsigned long long)offset);
        return -1;
    }
    return 0;
}
 
static int escribir_bytes(uint64_t offset, const void* origen, size_t cantidad) {
    if (fseeko(fs.archivo, (off_t)offset, SEEK_SET) != 0 ||
        fwrite(origen, 1, cantidad, fs.archivo) != cantidad) {
        log_error(fs.logger, "Error de escritura en el volumen (offset %llu)", (unsigned long long)offset);
        return -1;
    }
    return 0;
}

/* ---- Acceso a la FAT (con retardo y log obligatorio) --------------------- */

static uint64_t offset_fat(uint32_t entrada) {
    return offset_bloque(fs.inicio_fat) + (uint64_t)entrada * sizeof(uint32_t);
}
 
static uint32_t fat_leer(uint32_t entrada) {
    esperar_acceso();
    uint32_t valor = FAT_RESERVADO;
    leer_bytes(offset_fat(entrada), &valor, sizeof(valor));
    valor &= FAT_MASCARA;
    log_info(fs.logger, "## Acceso FAT - Entrada: %u - Valor: 0x%08X", entrada, valor);
    return valor;
}
 
static void fat_escribir(uint32_t entrada, uint32_t valor) {
    esperar_acceso();
    valor &= FAT_MASCARA;
    escribir_bytes(offset_fat(entrada), &valor, sizeof(valor));
    log_info(fs.logger, "## Acceso FAT - Entrada: %u - Valor: 0x%08X", entrada, valor);
}

/* ---- Acceso a bloques de datos (con retardo y log obligatorio) ----------- */

static void bloque_leer(const char* nombre, uint32_t numero, uint8_t* destino, uint32_t cantidad) {
    esperar_acceso();
    log_info(fs.logger, "## Acceso Bloque - Checkpoint: %s - Bloque: %u", nombre, numero);
    leer_bytes(offset_bloque(numero), destino, cantidad);
}
 
static void bloque_escribir(const char* nombre, uint32_t numero, const uint8_t* origen, uint32_t cantidad) {
    esperar_acceso();
    log_info(fs.logger, "## Acceso Bloque - Checkpoint: %s - Bloque: %u", nombre, numero);
 
    uint8_t* bloque = calloc(1, fs.tam_bloque);     /* ya viene en ceros: padding */
    if (bloque == NULL) {
        log_error(fs.logger, "Sin memoria para escribir el bloque %u", numero);
        return;
    }
    if (cantidad > 0) memcpy(bloque, origen, cantidad);
    escribir_bytes(offset_bloque(numero), bloque, fs.tam_bloque);
    free(bloque);
}

/* ---- Acceso al directorio ------------------------------------------------ */

static uint64_t offset_dir_entrada(uint32_t idx) {
    return offset_bloque(fs.inicio_dir) + (uint64_t)idx * sizeof(t_entrada_dir);
}

/* Lee un bloque del directorio y cobra un acceso */
static int dir_leer_bloque(uint32_t b, uint8_t* buffer) {
    esperar_acceso();
    return leer_bytes(offset_bloque(fs.inicio_dir + b), buffer, fs.tam_bloque);
}

/* Lee una entrada puntual, sin retardo (el bloque ya se cobró en dir_buscar) */
static void dir_leer_entrada(uint32_t idx, t_entrada_dir* entrada) {
    if (leer_bytes(offset_dir_entrada(idx), entrada, sizeof(t_entrada_dir)) != 0) {
        memset(entrada, 0, sizeof(t_entrada_dir));
    }
}

// Busca un Checkpoint por nombre. Devuelve su índice o -1 si no existe.

static int dir_buscar(const char* nombre) {
    uint8_t* bloque = malloc(fs.tam_bloque);
    if (bloque == NULL) return -1;

    for (uint32_t b = 0; b < fs.bloques_directorio; b++) {
        if (dir_leer_bloque(b, bloque) != 0) break;

        t_entrada_dir* entradas = (t_entrada_dir*)bloque;
        for (uint32_t e = 0; e < fs.dir_entradas_por_bloque; e++) {
            if (entradas[e].estado == 1 && !strncmp(entradas[e].nombre, nombre, FS_NOMBRE_MAX)) {
                free(bloque);
                return (int)(b * fs.dir_entradas_por_bloque + e);
            }
        }
    }

    free(bloque);
    return -1;
}

static int dir_buscar_libre(void) {
    uint8_t* bloque = malloc(fs.tam_bloque);
    if (bloque == NULL) return -1;

    for (uint32_t b = 0; b < fs.bloques_directorio; b++) {
        if (dir_leer_bloque(b, bloque) != 0) break;

        t_entrada_dir* entradas = (t_entrada_dir*)bloque;
        for (uint32_t e = 0; e < fs.dir_entradas_por_bloque; e++) {
            if (entradas[e].estado == 0) {
                free(bloque);
                return (int)(b * fs.dir_entradas_por_bloque + e);
            }
        }
    }

    free(bloque);
    return -1;
}

static void dir_escribir(uint32_t idx, const t_entrada_dir* nuevaEntrada) {
    esperar_acceso();

    t_entrada_dir entrada;
    memset(&entrada, 0, sizeof(entrada));
    entrada.estado = nuevaEntrada->estado;
    strncpy(entrada.nombre, nuevaEntrada->nombre, FS_NOMBRE_MAX - 1);
    entrada.tamanio = nuevaEntrada->tamanio;
    entrada.primer_bloque = nuevaEntrada->primer_bloque;

    escribir_bytes(offset_dir_entrada(idx), &entrada, sizeof(entrada));
}

/* ---- Búsqueda de bloques libres ------------------------------------------ */

static uint32_t contar_bloques_libres(void) {
    uint8_t* bloque = malloc(fs.tam_bloque);
    if (bloque == NULL) return 0;

    uint32_t cantidad = 0;
    uint32_t primero = fs.inicio_datos / fs.fat_entradas_por_bloque;     
    uint32_t ultimo  = (fs.cant_bloques - 1) / fs.fat_entradas_por_bloque;

    for (uint32_t b = primero; b <= ultimo; b++) {
        esperar_acceso();
        if (leer_bytes(offset_bloque(fs.inicio_fat + b), bloque, fs.tam_bloque) != 0) break;

        uint32_t* entradas = (uint32_t*)bloque;
        for (uint32_t e = 0; e < fs.fat_entradas_por_bloque; e++) {
            uint32_t i = b * fs.fat_entradas_por_bloque + e;   
            if (i < fs.inicio_datos) continue;              
            if (i >= fs.cant_bloques) break; 
            if ((entradas[e] & FAT_MASCARA) == FAT_LIBRE) cantidad++;
        }
    }

    free(bloque);
    return cantidad;
}


static int buscar_bloque_libre(uint32_t* desde, uint32_t* encontrado) {
    uint8_t* bloque = malloc(fs.tam_bloque);
    if (bloque == NULL) return 0;

    uint32_t primero = *desde / fs.fat_entradas_por_bloque;
    uint32_t ultimo  = (fs.cant_bloques - 1) / fs.fat_entradas_por_bloque;

    for (uint32_t b = primero; b <= ultimo; b++) {
        esperar_acceso();
        if (leer_bytes(offset_bloque(fs.inicio_fat + b), bloque, fs.tam_bloque) != 0) break;

        uint32_t* entradas = (uint32_t*)bloque;
        for (uint32_t e = 0; e < fs.fat_entradas_por_bloque; e++) {
            uint32_t i = b * fs.fat_entradas_por_bloque + e;
            if (i < *desde) continue;                  
            if (i >= fs.cant_bloques) break;
            if ((entradas[e] & FAT_MASCARA) == FAT_LIBRE) {
                *encontrado = i;
                *desde = i + 1;
                free(bloque);
                return 1;
            }
        }
    }

    free(bloque);
    return 0;
}

static uint32_t cadena_obtener(uint32_t primer_bloque, uint32_t* destino, uint32_t tope) {
    uint32_t cantidad = 0;
    uint32_t actual = primer_bloque;
 
    while (cantidad < tope) {
        destino[cantidad++] = actual;
        uint32_t siguiente = fat_leer(actual);
        if (siguiente == FAT_FIN || siguiente == FAT_LIBRE || siguiente == FAT_RESERVADO) break;
        actual = siguiente;
    }
    return cantidad;
}

/* ---- Formateo e inicialización ------------------------------------------- */

static int formatear_volumen(void) {
    t_superbloque sb;
    memset(&sb, 0, sizeof(sb));
    memcpy(sb.firma, FS_FIRMA, FS_FIRMA_LEN);
    sb.tam_bloque = fs.tam_bloque;
    sb.cant_bloques = fs.cant_bloques;
    sb.bloques_directorio = fs.bloques_directorio;
    if (escribir_bytes(0, &sb, sizeof(sb)) != 0) return -1;
 
    size_t bytes_fat = (size_t)fs.bloques_fat * fs.tam_bloque;
    uint8_t* tabla = calloc(1, bytes_fat);
    if (tabla == NULL) return -1;
 
    uint32_t* entradas = (uint32_t*)tabla;
    for (uint32_t i = 0; i < fs.inicio_datos; i++) {
        entradas[i] = FAT_RESERVADO;
    }
    int resultado = escribir_bytes(offset_bloque(fs.inicio_fat), tabla, bytes_fat);
    free(tabla);
 
    sincronizar();
    return resultado;
}
 
static int validar_superbloque_existente(void) {
    t_superbloque sb;
    if (leer_bytes(0, &sb, sizeof(sb)) != 0) return -1;
 
    if (memcmp(sb.firma, FS_FIRMA, FS_FIRMA_LEN) != 0) {
        log_error(fs.logger, "El volumen existente no tiene la firma %s", FS_FIRMA);
        return -1;
    }
    if (sb.tam_bloque != fs.tam_bloque || sb.cant_bloques != fs.cant_bloques ||
        sb.bloques_directorio != fs.bloques_directorio) {
        log_error(fs.logger, "El superbloque del volumen no coincide con el archivo de configuración "
                             "(volumen: bloque=%u cant=%u dir=%u)",
                  sb.tam_bloque, sb.cant_bloques, sb.bloques_directorio);
        return -1;
    }
    return 0;
}


/* ---- Journaling: aplicar un asiento y recuperación ------------------------ */
 
static void aplicar_asiento(const t_asiento* asiento) {
    for (uint32_t i = 0; i < asiento->cant; i++) {
        const t_modificacion* m = &asiento->mods[i];
 
        switch (m->tipo) {
            case MOD_DIR_OCUPAR: {
                t_entrada_dir entrada;
                memset(&entrada, 0, sizeof(entrada));
                entrada.estado = 1;
                strncpy(entrada.nombre, m->nombre, FS_NOMBRE_MAX - 1);
                entrada.tamanio = m->tamanio;
                entrada.primer_bloque = m->valor;
                dir_escribir(m->indice, &entrada);
                break;
            }
            case MOD_DIR_LIBERAR: {
                t_entrada_dir vacia;
                memset(&vacia, 0, sizeof(vacia));
                dir_escribir(m->indice, &vacia);
                break;
            }
            case MOD_FAT:
                fat_escribir(m->indice, m->valor);
                break;
            case MOD_WRITE:
                bloque_escribir(asiento->nombre, m->indice, m->contenido, fs.tam_bloque);
                break;
        }
    }
 
    sincronizar_aplicacion();
}
 
/* Protege contra un journal dañado: ninguna modificación puede apuntar fuera del volumen */
static int modificacion_valida(const t_modificacion* m) {
    switch (m->tipo) {
        case MOD_DIR_OCUPAR:
        case MOD_DIR_LIBERAR: return m->indice < fs.bloques_directorio * fs.dir_entradas_por_bloque;
        case MOD_FAT:         return m->indice < fs.cant_bloques;
        case MOD_WRITE:       return m->indice >= fs.inicio_datos && m->indice < fs.cant_bloques;
    }
    return 0;
}
 
static void recuperar_journal(void) {
    uint32_t cantidad = 0;
    t_asiento** asientos = journal_leer_asientos(&cantidad);
 
    for (uint32_t i = 0; i < cantidad; i++) {
        t_asiento* asiento = asientos[i];
 
        for (uint32_t j = 0; asiento->valido && j < asiento->cant; j++) {
            if (!modificacion_valida(&asiento->mods[j])) asiento->valido = false;
        }
 
        if (asiento->valido && asiento->commit && !asiento->applied) {
            log_info(fs.logger, "## Recuperación - Asiento: %u - APLICADO", asiento->id);
            aplicar_asiento(asiento);
            journal_marcar_applied(asiento);
        } else {
            log_info(fs.logger, "## Recuperación - Asiento: %u - DESCARTADO", asiento->id);
        }
    }
 
    journal_liberar_asientos(asientos, cantidad);
}

int fs_inicializar(t_config_storage storageConfig, t_log* logger) {
    fs.logger = logger;
    fs.retardo_ms = storageConfig.retardo_acceso_bloque;
    fs.sync_aplicacion = storageConfig.sync_aplicacion;
    char* path_storage = storageConfig.path_storage;

    if (storageConfig.cant_bloques <= 0 || storageConfig.bloques_directorio <= 0 || storageConfig.cant_bloques >= FAT_RESERVADO) {
        log_error(logger, "CANT_BLOQUES o BLOQUES_DIRECTORIO inválidos");
        return -1;
    }

    fs.tam_bloque = storageConfig.tam_bloque;
    fs.cant_bloques = storageConfig.cant_bloques;
    fs.bloques_directorio = storageConfig.bloques_directorio;

    fs.fat_entradas_por_bloque = fs.tam_bloque / sizeof(uint32_t);
    fs.dir_entradas_por_bloque = fs.tam_bloque / sizeof(t_entrada_dir);
    fs.bloques_fat = (fs.cant_bloques + fs.fat_entradas_por_bloque - 1) / fs.fat_entradas_por_bloque;
    fs.tam_volumen = (size_t)fs.cant_bloques * fs.tam_bloque;
    fs.inicio_fat = 1;
    fs.inicio_dir = fs.inicio_fat + fs.bloques_fat;
    fs.inicio_datos = fs.inicio_dir + fs.bloques_directorio;

    if (fs.cant_bloques <= fs.inicio_datos) {
        log_error(logger, "CANT_BLOQUES (%u) no alcanza: superbloque + FAT (%u) + directorio (%u) "
                          "ocupan %u bloques y no quedan bloques de datos",
                  fs.cant_bloques, fs.bloques_fat, fs.bloques_directorio, fs.inicio_datos);
        return -1;
    }

    // Archivo de volumen


    char path_volumen[4096];
    size_t len = strlen(path_storage);
    snprintf(path_volumen, sizeof(path_volumen), "%s%s%s",
             path_storage, (len > 0 && path_storage[len - 1] == '/') ? "" : "/", FS_ARCHIVO_VOLUMEN);
 
    /* "r+b" abre para leer y escribir SIN borrar el contenido, y falla si el archivo no existe.
     * Solo si falló porque no existe se lo crea con "w+b" (que lo crearía vacío, y si ya existiera
     * lo truncaría: por eso se chequea ENOENT antes de usarlo). */
    fs.archivo = fopen(path_volumen, "r+b");
    int existe = (fs.archivo != NULL);
    if (!existe && errno == ENOENT) {
        fs.archivo = fopen(path_volumen, "w+b");
    }
    if (fs.archivo == NULL) {
        log_error(logger, "No se pudo abrir el volumen %s: %s", path_volumen, strerror(errno));
        return -1;
    }
 
    if (existe) {
        if (fseeko(fs.archivo, 0, SEEK_END) != 0 || (uint64_t)ftello(fs.archivo) != fs.tam_volumen) {
            log_error(logger, "El tamaño del volumen existente no coincide con CANT_BLOQUES * TAM_BLOQUE (%llu bytes)",
                      (unsigned long long)fs.tam_volumen);
            fs_destruir();
            return -1;
        }
        if (validar_superbloque_existente() == -1) {
            fs_destruir();
            return -1;
        }
        log_debug(logger, "Volumen existente cargado desde %s", path_volumen);
    } else {
        if (ftruncate(fileno(fs.archivo), (off_t)fs.tam_volumen) != 0 || formatear_volumen() != 0) {
            log_error(logger, "No se pudo formatear el volumen: %s", strerror(errno));
            fs_destruir();
            return -1;
        }
        log_debug(logger, "Volumen formateado: %u bloques de %u bytes (FAT: %u bloques, directorio: %u bloques, datos desde el bloque %u)",
                  fs.cant_bloques, fs.tam_bloque, fs.bloques_fat, fs.bloques_directorio, fs.inicio_datos);
    }
 
    if (journal_abrir(path_storage, fs.tam_bloque, storageConfig.retardo_commit,
                      fs.sync_aplicacion, logger, !existe) != 0) {
        fs_destruir();
        return -1;
    }
    if (existe) recuperar_journal();
 
    return 0;
}
 
void fs_destruir(void) {
    journal_cerrar();
    if (fs.archivo != NULL) {
        fflush(fs.archivo);
        fclose(fs.archivo);
        fs.archivo = NULL;
    }
}

/* ---- Operaciones --------------------------------------------------------- */
t_resultado_fs fs_guardar(const char* nombre, const void* datos, uint32_t tamanio) {
    if (!nombre_valido(nombre)) return FS_ERR_NOMBRE_INVALIDO;
 
    t_resultado_fs res = FS_OK;
    uint32_t* previos = NULL;
    uint32_t* bloques = NULL;
    t_asiento* asiento = NULL;
    uint32_t n_previos = 0;
    uint32_t necesarios = bloques_necesarios(tamanio);
    uint32_t reutilizables, a_pedir, cursor, i, destino;
    int libre = -1, idx;
    t_entrada_dir entrada;
 
    pthread_mutex_lock(&fs.mutex);
    log_info(fs.logger, "## Solicitud Guardar Checkpoint: %s", nombre);
 
    idx = dir_buscar(nombre);
    if (idx < 0) {
        libre = dir_buscar_libre();
        if (libre < 0) {
            log_info(fs.logger, "## ERROR - Directorio lleno al intentar guardar: %s", nombre);
            res = FS_ERR_DIR_LLENO;
            goto fin;
        }
    }
 
    /* Si pide más bloques de datos de los que existen, no entra ni con el volumen vacío */
    if (necesarios > fs.cant_bloques - fs.inicio_datos) {
        log_info(fs.logger, "## ERROR - Falta de espacio en FAT al intentar guardar: %s", nombre);
        res = FS_ERR_SIN_ESPACIO;
        goto fin;
    }
 
    /* Si ya existe, se reutilizan sus bloques */
    if (idx >= 0) {
        dir_leer_entrada((uint32_t)idx, &entrada);
        uint32_t esperados = bloques_necesarios(entrada.tamanio);
        if (esperados > fs.cant_bloques) esperados = fs.cant_bloques;   /* protección ante un volumen corrupto */
        previos = malloc((size_t)esperados * sizeof(uint32_t));
        n_previos = cadena_obtener(entrada.primer_bloque, previos, esperados);
    }

    reutilizables = n_previos < necesarios ? n_previos : necesarios;
    a_pedir = necesarios - reutilizables;
 
    if (a_pedir > 0 && contar_bloques_libres() < a_pedir) {
        log_info(fs.logger, "## ERROR - Falta de espacio en FAT al intentar guardar: %s", nombre);
        res = FS_ERR_SIN_ESPACIO;
        goto fin;
    }
 
    bloques = malloc((size_t)necesarios * sizeof(uint32_t));
    for (i = 0; i < reutilizables; i++) bloques[i] = previos[i];
 
    cursor = fs.inicio_datos;
    for (i = reutilizables; i < necesarios; i++) {
        if (!buscar_bloque_libre(&cursor, &bloques[i])) {
            log_info(fs.logger, "## ERROR - Falta de espacio en FAT al intentar guardar: %s", nombre);
            res = FS_ERR_SIN_ESPACIO;
            goto fin;
        }
    }
 
    destino = (uint32_t)(idx >= 0 ? idx : libre);
    asiento = journal_asiento_nuevo(nombre);
    if (asiento == NULL) {
        res = FS_ERR_INTERNO;
        goto fin;
    }
 
    journal_agregar_dir_ocupar(asiento, destino, nombre, tamanio, bloques[0]);
 
    for (i = 0; i < necesarios; i++) {
        journal_agregar_fat(asiento, bloques[i], (i + 1 < necesarios) ? bloques[i + 1] : FAT_FIN);
    }
    for (i = necesarios; i < n_previos; i++) {
        journal_agregar_fat(asiento, previos[i], FAT_LIBRE);        /* bloques que sobran de la versión anterior */
    }
 
    for (i = 0; i < necesarios; i++) {
        uint8_t* contenido = journal_agregar_write(asiento, bloques[i]);    /* viene en ceros: el padding */
        if (contenido == NULL) {
            res = FS_ERR_INTERNO;
            goto fin;
        }
        uint64_t offset = (uint64_t)i * fs.tam_bloque;
        if (offset < tamanio) {
            uint64_t resto = tamanio - offset;
            uint32_t cantidad = resto < fs.tam_bloque ? (uint32_t)resto : fs.tam_bloque;
            memcpy(contenido, (const uint8_t*)datos + offset, cantidad);
        }
    }
 
    /* Paso 1: el asiento completo queda en el journal, con su marca COMMIT */
    if (journal_registrar(asiento) != 0) {
        log_error(fs.logger, "No se pudo escribir el asiento %u en el journal", asiento->id);
        res = FS_ERR_INTERNO;
        goto fin;
    }
 
    /* Paso 2: recién ahora se modifica el filesystem, y después se marca el asiento como APPLIED */
    aplicar_asiento(asiento);
    journal_marcar_applied(asiento);
 
    log_info(fs.logger, "## Guardado Checkpoint: %s - Tamaño: %u completada", nombre, tamanio);
 
fin:
    journal_asiento_destruir(asiento);
    free(previos);
    free(bloques);
    pthread_mutex_unlock(&fs.mutex);
    return res;
}
 
t_resultado_fs fs_leer(const char* nombre, uint32_t limite, uint8_t** datos,
                       uint32_t* leidos, uint32_t* tamanio_total) {
    if (!nombre_valido(nombre)) return FS_ERR_NOMBRE_INVALIDO;
 
    pthread_mutex_lock(&fs.mutex);
    log_info(fs.logger, "## Solicitud Cargar Checkpoint: %s", nombre);
 
    int idx = dir_buscar(nombre);
    if (idx < 0) {
        pthread_mutex_unlock(&fs.mutex);
        return FS_ERR_NO_EXISTE;
    }
 
    t_entrada_dir entrada;
    dir_leer_entrada((uint32_t)idx, &entrada);
 
    uint32_t tamanio = entrada.tamanio;
    uint32_t a_leer = tamanio < limite ? tamanio : limite;
    uint8_t* buffer = malloc(a_leer ? a_leer : 1);
 
    uint32_t actual = entrada.primer_bloque;
    uint32_t restante = a_leer;
    uint32_t offset = 0;
 
    while (restante > 0) {
        uint32_t cantidad = restante < fs.tam_bloque ? restante : fs.tam_bloque;
        bloque_leer(nombre, actual, buffer + offset, cantidad);
        offset += cantidad;
        restante -= cantidad;
        if (restante == 0) break;
 
        actual = fat_leer(actual);
        if (actual == FAT_FIN || actual == FAT_LIBRE || actual == FAT_RESERVADO) {
            free(buffer);
            pthread_mutex_unlock(&fs.mutex);
            return FS_ERR_INTERNO;      /* cadena corrupta */
        }
    }
 
    log_info(fs.logger, "## Carga Checkpoint: %s - Tamaño: %u completada", nombre, tamanio);
    pthread_mutex_unlock(&fs.mutex);
 
    *datos = buffer;
    if (leidos) *leidos = a_leer;
    if (tamanio_total) *tamanio_total = tamanio;
    return FS_OK;
}
 
t_resultado_fs fs_cargar(const char* nombre, uint8_t** datos, uint32_t* tamanio) {
    return fs_leer(nombre, UINT32_MAX, datos, tamanio, NULL);
}
 
t_resultado_fs fs_eliminar(const char* nombre) {
    if (!nombre_valido(nombre)) return FS_ERR_NOMBRE_INVALIDO;
 
    t_resultado_fs res = FS_OK;
    uint32_t* bloques = NULL;
    t_asiento* asiento = NULL;
    t_entrada_dir entrada;
    uint32_t tamanio, esperados, n_bloques, i;
    int idx;
 
    pthread_mutex_lock(&fs.mutex);
    log_info(fs.logger, "## Solicitud Eliminacion Checkpoint: %s", nombre);
 
    idx = dir_buscar(nombre);
    if (idx < 0) {
        res = FS_ERR_NO_EXISTE;
        goto fin;
    }
 
    dir_leer_entrada((uint32_t)idx, &entrada);
    tamanio = entrada.tamanio;
 
    esperados = bloques_necesarios(tamanio);
    if (esperados > fs.cant_bloques) esperados = fs.cant_bloques; 
    bloques = malloc((size_t)esperados * sizeof(uint32_t));
    n_bloques = cadena_obtener(entrada.primer_bloque, bloques, esperados);
 
    /* Se arma el asiento: la cadena entera vuelve a libre y la entrada del directorio también */
    asiento = journal_asiento_nuevo(nombre);
    if (asiento == NULL) {
        res = FS_ERR_INTERNO;
        goto fin;
    }
 
    journal_agregar_dir_liberar(asiento, (uint32_t)idx, nombre);
    for (i = 0; i < n_bloques; i++) {
        journal_agregar_fat(asiento, bloques[i], FAT_LIBRE);
    }
 
    /* Paso 1: journal con COMMIT. Paso 2: aplicar y marcar APPLIED */
    if (journal_registrar(asiento) != 0) {
        log_error(fs.logger, "No se pudo escribir el asiento %u en el journal", asiento->id);
        res = FS_ERR_INTERNO;
        goto fin;
    }
    aplicar_asiento(asiento);
    journal_marcar_applied(asiento);
 
    log_info(fs.logger, "## Eliminacion Checkpoint: %s - Tamaño: %u completada", nombre, tamanio);
 
fin:
    journal_asiento_destruir(asiento);
    free(bloques);
    pthread_mutex_unlock(&fs.mutex);
    return res;
}
 
/* ---- Comandos locales ---------------------------------------------------- */
 
void fs_mostrar_info(void) {
    pthread_mutex_lock(&fs.mutex);
 
    t_superbloque sb;
    if (leer_bytes(0, &sb, sizeof(sb)) != 0) {      /* se lee lo que hay realmente en el volumen */
        pthread_mutex_unlock(&fs.mutex);
        printf("No se pudo leer el superbloque\n");
        return;
    }
 
    char firma[FS_FIRMA_LEN + 1];
    memcpy(firma, sb.firma, FS_FIRMA_LEN);
    firma[FS_FIRMA_LEN] = '\0';
 
    printf("Superbloque:\n");
    printf("  Firma:                  %s\n", firma);
    printf("  Tamaño de bloque:       %u bytes\n", sb.tam_bloque);
    printf("  Cantidad de bloques:    %u\n", sb.cant_bloques);
    printf("  Bloques del directorio: %u\n", sb.bloques_directorio);
 
    pthread_mutex_unlock(&fs.mutex);
}
 
void fs_listar(void) {
    pthread_mutex_lock(&fs.mutex);
 
    size_t bytes = (size_t)fs.bloques_directorio * fs.tam_bloque;
    t_entrada_dir* entradas = malloc(bytes);
    if (entradas == NULL || leer_bytes(offset_bloque(fs.inicio_dir), entradas, bytes) != 0) {
        free(entradas);
        pthread_mutex_unlock(&fs.mutex);
        printf("No se pudo leer el directorio\n");
        return;
    }
 
    uint32_t total = fs.bloques_directorio * fs.dir_entradas_por_bloque;
    printf("%-6s %-8s %-23s %-10s %s\n", "Idx", "Estado", "Nombre", "Tamanio", "Primer bloque");
 
    for (uint32_t i = 0; i < total; i++) {
        t_entrada_dir* ent = &entradas[i];
        printf("%-6u %-8u %-23s %-10u 0x%08X\n", i, ent->estado,
               ent->nombre[0] != '\0' ? ent->nombre : "-", ent->tamanio, ent->primer_bloque);
    }
 
    free(entradas);
    pthread_mutex_unlock(&fs.mutex);
}
 
const char* fs_mensaje_error(t_resultado_fs resultado) {
    switch (resultado) {
        case FS_OK:                  return "OK";
        case FS_ERR_NO_EXISTE:       return "el Checkpoint no existe";
        case FS_ERR_SIN_ESPACIO:     return "falta de espacio en FAT";
        case FS_ERR_DIR_LLENO:       return "directorio lleno";
        case FS_ERR_NOMBRE_INVALIDO: return "nombre inválido (1 a 22 caracteres)";
        default:                     return "error interno (cadena corrupta)";
    }
}