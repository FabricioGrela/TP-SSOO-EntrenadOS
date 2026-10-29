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
    int            fd;
    uint8_t*       base;                /* volumen completo mapeado en memoria */
    size_t         tam_volumen;

    uint32_t       tam_bloque;
    uint32_t       cant_bloques;
    uint32_t       bloques_directorio;
    uint32_t       bloques_fat;

    uint32_t       inicio_fat;          /* primer bloque de la FAT */
    uint32_t       inicio_dir;          /* primer bloque del directorio */
    uint32_t       inicio_datos;        /* primer bloque de datos */

    uint32_t       entradas_por_bloque;
    uint32_t*      fat;                 /* apunta dentro de 'base' */
    t_entrada_dir* dir;                 /* apunta dentro de 'base' */

    int            retardo_ms;
    t_log*         logger;
    pthread_mutex_t mutex;              /* protege FAT y directorio */
} t_fs;

static t_fs fs = { .fd = -1, .base = NULL, .mutex = PTHREAD_MUTEX_INITIALIZER };

/* ---- Utilidades ---------------------------------------------------------- */

static int es_potencia_de_2(uint32_t n) {
    return n != 0 && (n & (n - 1)) == 0;
}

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
    return (uint32_t)(((uint64_t)tamanio + fs.tam_bloque - 1) / fs.tam_bloque);
}

static int nombre_valido(const char* nombre) {
    if (nombre == NULL) return 0;
    size_t len = strlen(nombre);
    return len > 0 && len < FS_NOMBRE_MAX;
}

static void sincronizar(void) {
    msync(fs.base, fs.tam_volumen, MS_SYNC);
}

/* ---- Acceso a la FAT (con retardo y log obligatorio) --------------------- */

static uint32_t fat_leer(uint32_t entrada) {
    esperar_acceso();
    uint32_t valor = fs.fat[entrada] & FAT_MASCARA;
    log_info(fs.logger, "## Acceso FAT - Entrada: %u - Valor: 0x%08X", entrada, valor);
    return valor;
}

static void fat_escribir(uint32_t entrada, uint32_t valor) {
    esperar_acceso();
    fs.fat[entrada] = valor & FAT_MASCARA;
    log_info(fs.logger, "## Acceso FAT - Entrada: %u - Valor: 0x%08X", entrada, valor & FAT_MASCARA);
}

/* ---- Acceso a bloques de datos (con retardo y log obligatorio) ----------- */

static uint8_t* ptr_bloque(uint32_t numero) {
    return fs.base + (size_t)numero * fs.tam_bloque;
}

static void bloque_leer(const char* nombre, uint32_t numero, uint8_t* destino, uint32_t cantidad) {
    esperar_acceso();
    log_info(fs.logger, "## Acceso Bloque - Checkpoint: %s - Bloque: %u", nombre, numero);
    memcpy(destino, ptr_bloque(numero), cantidad);
}

static void bloque_escribir(const char* nombre, uint32_t numero, const uint8_t* origen, uint32_t cantidad) {
    esperar_acceso();
    log_info(fs.logger, "## Acceso Bloque - Checkpoint: %s - Bloque: %u", nombre, numero);
    memset(ptr_bloque(numero), 0, fs.tam_bloque);   /* padding con ceros */
    if (cantidad > 0) memcpy(ptr_bloque(numero), origen, cantidad);
}

/* ---- Acceso al directorio ------------------------------------------------ */

/* Busca un Checkpoint por nombre. Devuelve su índice o -1 si no existe.
 * Si 'libre' no es NULL, devuelve en él la primera entrada libre (o -1).
 * Se cuenta un acceso (retardo) por cada bloque del directorio recorrido. */
static int dir_buscar(const char* nombre, int* libre) {
    if (libre) *libre = -1;

    for (uint32_t b = 0; b < fs.bloques_directorio; b++) {
        esperar_acceso();
        for (uint32_t e = 0; e < fs.entradas_por_bloque; e++) {
            uint32_t idx = b * fs.entradas_por_bloque + e;
            t_entrada_dir* ent = &fs.dir[idx];

            if (ent->estado == 1) {
                if (strncmp(ent->nombre, nombre, FS_NOMBRE_MAX) == 0) return (int)idx;
            } else if (libre && *libre < 0) {
                *libre = (int)idx;
            }
        }
    }
    return -1;
}

static void dir_escribir(uint32_t idx, uint8_t estado, const char* nombre,
                         uint32_t tamanio, uint32_t primer_bloque) {
    esperar_acceso();
    t_entrada_dir* ent = &fs.dir[idx];
    memset(ent, 0, sizeof(t_entrada_dir));
    ent->estado = estado;
    if (nombre) strncpy(ent->nombre, nombre, FS_NOMBRE_MAX - 1);
    ent->tamanio = tamanio;
    ent->primer_bloque = primer_bloque;
}

/* ---- Búsqueda de bloques libres ------------------------------------------ */
/* Es una búsqueda interna sobre la FAT: no loguea ni aplica retardo por cada
 * entrada revisada. Cada entrada que efectivamente se modifica sí pasa por
 * fat_escribir() (con su log y su retardo). */

static uint32_t contar_libres(void) {
    uint32_t cantidad = 0;
    for (uint32_t i = fs.inicio_datos; i < fs.cant_bloques; i++) {
        if ((fs.fat[i] & FAT_MASCARA) == FAT_LIBRE) cantidad++;
    }
    return cantidad;
}

static int buscar_libre(uint32_t* desde, uint32_t* encontrado) {
    for (uint32_t i = *desde; i < fs.cant_bloques; i++) {
        if ((fs.fat[i] & FAT_MASCARA) == FAT_LIBRE) {
            *encontrado = i;
            *desde = i + 1;
            return 1;
        }
    }
    return 0;
}

/* Recorre la cadena de un Checkpoint desde su primer bloque (hasta 'tope' bloques) */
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

static void formatear_volumen(void) {
    memset(fs.base, 0, fs.tam_volumen);

    t_superbloque sb;
    memset(&sb, 0, sizeof(sb));
    memcpy(sb.firma, FS_FIRMA, FS_FIRMA_LEN);
    sb.tam_bloque = fs.tam_bloque;
    sb.cant_bloques = fs.cant_bloques;
    sb.bloques_directorio = fs.bloques_directorio;
    memcpy(fs.base, &sb, sizeof(sb));           /* el resto del bloque 0 queda en ceros */

    /* Superbloque, FAT y directorio quedan reservados; los de datos libres (0) */
    for (uint32_t i = 0; i < fs.inicio_datos; i++) {
        fs.fat[i] = FAT_RESERVADO;
    }

    /* El directorio ya está en ceros: todas sus entradas libres */
    sincronizar();
}

static int validar_superbloque_existente(void) {
    t_superbloque sb;
    memcpy(&sb, fs.base, sizeof(sb));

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

int fs_inicializar(const char* path_storage, int cant_bloques, int tam_bloque,
                   int bloques_directorio, int retardo_acceso_bloque, t_log* logger) {
    fs.logger = logger;
    fs.retardo_ms = retardo_acceso_bloque;

    /* Validaciones de configuración */
    if (tam_bloque < 32 || !es_potencia_de_2((uint32_t)tam_bloque)) {
        log_error(logger, "TAM_BLOQUE debe ser potencia de 2 y al menos 32 (valor: %d)", tam_bloque);
        return -1;
    }
    if (cant_bloques <= 0 || bloques_directorio <= 0 || (uint32_t)cant_bloques >= FAT_RESERVADO) {
        log_error(logger, "CANT_BLOQUES o BLOQUES_DIRECTORIO inválidos");
        return -1;
    }

    fs.tam_bloque = (uint32_t)tam_bloque;
    fs.cant_bloques = (uint32_t)cant_bloques;
    fs.bloques_directorio = (uint32_t)bloques_directorio;

    uint64_t bytes_fat = (uint64_t)fs.cant_bloques * sizeof(uint32_t);
    fs.bloques_fat = (uint32_t)((bytes_fat + fs.tam_bloque - 1) / fs.tam_bloque);

    fs.inicio_fat = 1;
    fs.inicio_dir = fs.inicio_fat + fs.bloques_fat;
    fs.inicio_datos = fs.inicio_dir + fs.bloques_directorio;
    fs.entradas_por_bloque = fs.tam_bloque / (uint32_t)sizeof(t_entrada_dir);
    fs.tam_volumen = (size_t)fs.cant_bloques * fs.tam_bloque;

    if (fs.cant_bloques <= fs.inicio_datos) {
        log_error(logger, "CANT_BLOQUES (%u) no alcanza: superbloque + FAT (%u) + directorio (%u) "
                          "ocupan %u bloques y no quedan bloques de datos",
                  fs.cant_bloques, fs.bloques_fat, fs.bloques_directorio, fs.inicio_datos);
        return -1;
    }

    /* Carpeta y archivo del volumen */
    if (mkdir(path_storage, 0755) == -1 && errno != EEXIST) {
        log_error(logger, "No se pudo crear la carpeta %s: %s", path_storage, strerror(errno));
        return -1;
    }

    char path_volumen[4096];
    size_t len = strlen(path_storage);
    snprintf(path_volumen, sizeof(path_volumen), "%s%s%s",
             path_storage, (len > 0 && path_storage[len - 1] == '/') ? "" : "/", FS_ARCHIVO_VOLUMEN);

    int existe = (access(path_volumen, F_OK) == 0);

    fs.fd = open(path_volumen, O_RDWR | O_CREAT, 0644);
    if (fs.fd == -1) {
        log_error(logger, "No se pudo abrir el volumen %s: %s", path_volumen, strerror(errno));
        return -1;
    }

    if (existe) {
        struct stat st;
        if (fstat(fs.fd, &st) == -1 || (size_t)st.st_size != fs.tam_volumen) {
            log_error(logger, "El tamaño del volumen existente no coincide con CANT_BLOQUES * TAM_BLOQUE (%zu bytes)",
                      fs.tam_volumen);
            close(fs.fd);
            fs.fd = -1;
            return -1;
        }
    } else if (ftruncate(fs.fd, (off_t)fs.tam_volumen) == -1) {
        log_error(logger, "No se pudo dimensionar el volumen: %s", strerror(errno));
        close(fs.fd);
        fs.fd = -1;
        return -1;
    }

    fs.base = mmap(NULL, fs.tam_volumen, PROT_READ | PROT_WRITE, MAP_SHARED, fs.fd, 0);
    if (fs.base == MAP_FAILED) {
        log_error(logger, "No se pudo mapear el volumen: %s", strerror(errno));
        fs.base = NULL;
        close(fs.fd);
        fs.fd = -1;
        return -1;
    }

    fs.fat = (uint32_t*)(fs.base + (size_t)fs.inicio_fat * fs.tam_bloque);
    fs.dir = (t_entrada_dir*)(fs.base + (size_t)fs.inicio_dir * fs.tam_bloque);

    if (!existe) {
        formatear_volumen();
        log_debug(logger, "Volumen formateado: %u bloques de %u bytes (FAT: %u bloques, directorio: %u bloques, datos desde el bloque %u)",
                  fs.cant_bloques, fs.tam_bloque, fs.bloques_fat, fs.bloques_directorio, fs.inicio_datos);
    } else {
        if (validar_superbloque_existente() == -1) {
            fs_destruir();
            return -1;
        }
        log_debug(logger, "Volumen existente cargado desde %s", path_volumen);
    }

    return 0;
}

void fs_destruir(void) {
    if (fs.base != NULL) {
        msync(fs.base, fs.tam_volumen, MS_SYNC);
        munmap(fs.base, fs.tam_volumen);
        fs.base = NULL;
    }
    if (fs.fd != -1) {
        close(fs.fd);
        fs.fd = -1;
    }
}

/* ---- Operaciones --------------------------------------------------------- */

t_resultado_fs fs_guardar(const char* nombre, const void* datos, uint32_t tamanio) {
    if (!nombre_valido(nombre)) return FS_ERR_NOMBRE_INVALIDO;

    t_resultado_fs res = FS_OK;
    uint32_t* previos = NULL;
    uint32_t* bloques = NULL;
    uint32_t n_previos = 0;
    uint32_t necesarios = bloques_necesarios(tamanio);
    uint32_t reutilizables, a_pedir, cursor, i;
    int libre = -1, idx;

    pthread_mutex_lock(&fs.mutex);
    log_info(fs.logger, "## Solicitud Guardar Checkpoint: %s", nombre);

    idx = dir_buscar(nombre, &libre);

    if (idx < 0 && libre < 0) {
        log_info(fs.logger, "## ERROR - Directorio lleno al intentar guardar: %s", nombre);
        res = FS_ERR_DIR_LLENO;
        goto fin;
    }

    /* Si ya existe, se reutilizan sus bloques */
    if (idx >= 0) {
        uint32_t esperados = bloques_necesarios(fs.dir[idx].tamanio);
        previos = malloc((size_t)esperados * sizeof(uint32_t));
        n_previos = cadena_obtener(fs.dir[idx].primer_bloque, previos, esperados);
    }

    /* Se verifica que alcance el espacio ANTES de modificar nada */
    reutilizables = n_previos < necesarios ? n_previos : necesarios;
    a_pedir = necesarios - reutilizables;
    if (contar_libres() < a_pedir) {
        log_info(fs.logger, "## ERROR - Falta de espacio en FAT al intentar guardar: %s", nombre);
        res = FS_ERR_SIN_ESPACIO;
        goto fin;
    }

    bloques = malloc((size_t)necesarios * sizeof(uint32_t));
    for (i = 0; i < reutilizables; i++) bloques[i] = previos[i];
    cursor = fs.inicio_datos;
    for (i = reutilizables; i < necesarios; i++) {
        buscar_libre(&cursor, &bloques[i]);
    }

    /* 1) FAT: encadenar los bloques y liberar los que sobren de la versión anterior */
    for (i = 0; i < necesarios; i++) {
        fat_escribir(bloques[i], (i + 1 < necesarios) ? bloques[i + 1] : FAT_FIN);
    }
    for (i = necesarios; i < n_previos; i++) {
        fat_escribir(previos[i], FAT_LIBRE);
    }

    /* 2) Bloques de datos */
    for (i = 0; i < necesarios; i++) {
        uint64_t offset = (uint64_t)i * fs.tam_bloque;
        uint32_t cantidad = 0;
        if (offset < tamanio) {
            uint64_t resto = tamanio - offset;
            cantidad = resto < fs.tam_bloque ? (uint32_t)resto : fs.tam_bloque;
        }
        bloque_escribir(nombre, bloques[i], cantidad ? (const uint8_t*)datos + offset : NULL, cantidad);
    }

    /* 3) Entrada de directorio */
    dir_escribir((uint32_t)(idx >= 0 ? idx : libre), 1, nombre, tamanio, bloques[0]);

    sincronizar();
    log_info(fs.logger, "## Guardado Checkpoint: %s - Tamaño: %u completada", nombre, tamanio);

fin:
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

    int idx = dir_buscar(nombre, NULL);
    if (idx < 0) {
        pthread_mutex_unlock(&fs.mutex);
        return FS_ERR_NO_EXISTE;
    }

    uint32_t tamanio = fs.dir[idx].tamanio;
    uint32_t a_leer = tamanio < limite ? tamanio : limite;
    uint8_t* buffer = malloc(a_leer ? a_leer : 1);

    uint32_t actual = fs.dir[idx].primer_bloque;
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

    pthread_mutex_lock(&fs.mutex);
    log_info(fs.logger, "## Solicitud Eliminacion Checkpoint: %s", nombre);

    int idx = dir_buscar(nombre, NULL);
    if (idx < 0) {
        pthread_mutex_unlock(&fs.mutex);
        return FS_ERR_NO_EXISTE;
    }

    uint32_t tamanio = fs.dir[idx].tamanio;
    uint32_t actual = fs.dir[idx].primer_bloque;
    uint32_t cantidad = bloques_necesarios(tamanio);

    /* Se libera toda la cadena en la FAT */
    for (uint32_t i = 0; i < cantidad; i++) {
        uint32_t siguiente = fat_leer(actual);
        fat_escribir(actual, FAT_LIBRE);
        if (siguiente == FAT_FIN || siguiente == FAT_LIBRE || siguiente == FAT_RESERVADO) break;
        actual = siguiente;
    }

    /* Y se marca la entrada del directorio como libre */
    dir_escribir((uint32_t)idx, 0, NULL, 0, 0);

    sincronizar();
    log_info(fs.logger, "## Eliminacion Checkpoint: %s - Tamaño: %u completada", nombre, tamanio);
    pthread_mutex_unlock(&fs.mutex);
    return FS_OK;
}

/* ---- Comandos locales ---------------------------------------------------- */

void fs_mostrar_info(void) {
    pthread_mutex_lock(&fs.mutex);

    t_superbloque sb;
    memcpy(&sb, fs.base, sizeof(sb));       /* se lee lo que hay realmente en el volumen */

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

    uint32_t total = fs.bloques_directorio * fs.entradas_por_bloque;
    printf("%-6s %-8s %-23s %-10s %s\n", "Idx", "Estado", "Nombre", "Tamanio", "Primer bloque");

    for (uint32_t i = 0; i < total; i++) {
        t_entrada_dir* ent = &fs.dir[i];
        printf("%-6u %-8u %-23s %-10u 0x%08X\n", i, ent->estado,
               ent->nombre[0] ? ent->nombre : "-", ent->tamanio, ent->primer_bloque);
    }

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
