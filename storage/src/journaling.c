
#define _GNU_SOURCE

#include "journal.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <stdarg.h>
#include <pthread.h>
#include <unistd.h>
#include <limits.h>

#define JOURNAL_ARCHIVO "journal.log"

static FILE* archivo_journal = NULL;
static pthread_mutex_t mutex_journal = PTHREAD_MUTEX_INITIALIZER;

static uint64_t siguiente_id = 1;


static int journal_escribir_formato(const char* formato, ...) {

    va_list argumentos;
    va_start(argumentos, formato);

    char* texto = NULL;
    int longitud = vasprintf(&texto, formato, argumentos);

    va_end(argumentos);

    if (longitud < 0)
        return -1;

    size_t escritos = fwrite(texto, 1, longitud, archivo_journal);

    free(texto);

    if (escritos != (size_t)longitud)
        return -1;

    return 0;
}


static int journal_sincronizar(void) {

    if (fflush(archivo_journal) != 0)
        return -1;

    if (fsync(fileno(archivo_journal)) != 0)
        return -1;

    return 0;
}


static int journal_escribir_hex(const uint8_t* contenido, uint32_t tamanio) {

    if (contenido == NULL && tamanio > 0)
        return -1;

    for (uint32_t i = 0; i < tamanio; i++) {

        if (journal_escribir_formato("%02X", contenido[i]) != 0)
            return -1;
    }

    return 0;
}

int journal_inicializar(const char* path_storage) {

    if (path_storage == NULL)
        return -1;

    pthread_mutex_lock(&mutex_journal);

    size_t longitud = strlen(path_storage) + strlen(JOURNAL_ARCHIVO) + 2;

    char* path = malloc(longitud);

    if (path == NULL) {
        pthread_mutex_unlock(&mutex_journal);
        return -1;
    }

    snprintf(path, longitud, "%s%s%s",
             path_storage,
             (path_storage[strlen(path_storage) - 1] == '/') ? "" : "/",
             JOURNAL_ARCHIVO);

    archivo_journal = fopen(path, "a+");

    free(path);

    if (archivo_journal == NULL) {
        perror("No se pudo abrir el journal");
        pthread_mutex_unlock(&mutex_journal);
        return -1;
    }

    rewind(archivo_journal);

    char* linea = NULL;
    size_t capacidad = 0;
    ssize_t longitud_linea;

    uint64_t mayor_id = 0;

    while ((longitud_linea = getline(&linea, &capacidad,
                                     archivo_journal)) != -1) {

        (void)longitud_linea;

        unsigned long long id;

        if (sscanf(linea, "RECORD_STARTED: %llu", &id) == 1) {

            if ((uint64_t)id > mayor_id)
                mayor_id = (uint64_t)id;
        }
    }

    free(linea);

    if (ferror(archivo_journal)) {
        fclose(archivo_journal);
        archivo_journal = NULL;

        pthread_mutex_unlock(&mutex_journal);
        return -1;
    }

    if (mayor_id == UINT64_MAX) {
        fclose(archivo_journal);
        archivo_journal = NULL;

        pthread_mutex_unlock(&mutex_journal);
        return -1;
    }

    siguiente_id = mayor_id + 1;

    if (fseek(archivo_journal, 0, SEEK_END) != 0) {

        fclose(archivo_journal);
        archivo_journal = NULL;

        pthread_mutex_unlock(&mutex_journal);
        return -1;
    }

    pthread_mutex_unlock(&mutex_journal);

    return 0;
}


int journal_registrar(t_asiento* asiento) {

    if (asiento == NULL || archivo_journal == NULL)
        return -1;

    if (asiento->cantidad_operaciones > 0 &&
        asiento->operaciones == NULL)
        return -1;

    pthread_mutex_lock(&mutex_journal);

    if (siguiente_id == UINT64_MAX) {
        pthread_mutex_unlock(&mutex_journal);
        return -1;
    }

    asiento->id = siguiente_id++;

    if (journal_escribir_formato(
            "RECORD_STARTED: %llu\n",
            (unsigned long long)asiento->id) != 0)
        goto error;


    for (uint32_t i = 0; i < asiento->cantidad_operaciones; i++) {

        t_operacion_journal* op = &asiento->operaciones[i];

        switch (op->tipo) {

            case JOURNAL_OP_DIR: {

                t_entrada_dir* entrada = &op->datos.dir.entrada;

                char nombre[FS_NOMBRE_MAX + 1];

                memcpy(nombre, entrada->nombre, FS_NOMBRE_MAX);
                nombre[FS_NOMBRE_MAX] = '\0';

                if (journal_escribir_formato(
                        "OP_DIR: Directorio %u - Estado %u - "
                        "Checkpoint \"%s\" - Tamaño %u - "
                        "Bloque Inicial 0x%08X\n",
                        op->datos.dir.indice,
                        entrada->estado,
                        nombre,
                        entrada->tamanio,
                        entrada->primer_bloque) != 0)
                    goto error;

                break;
            }

            case JOURNAL_OP_FAT: {

                if (journal_escribir_formato(
                        "OP_FAT: Entrada 0x%08X -> Valor 0x%08X\n",
                        op->datos.fat.bloque,
                        op->datos.fat.valor) != 0)
                    goto error;

                break;
            }

            case JOURNAL_OP_WRITE: {

                if (op->datos.write.contenido == NULL &&
                    op->datos.write.tamanio > 0)
                    goto error;

                if (journal_escribir_formato(
                        "OP_WRITE: Bloque 0x%08X - Contenido: ",
                        op->datos.write.bloque) != 0)
                    goto error;

                if (journal_escribir_hex(
                        op->datos.write.contenido,
                        op->datos.write.tamanio) != 0)
                    goto error;

                if (journal_escribir_formato("\n") != 0)
                    goto error;

                break;
            }

            default:
                goto error;
        }
    }

    if (journal_sincronizar() != 0)
        goto error;

    pthread_mutex_unlock(&mutex_journal);

    return 0;

error:

    pthread_mutex_unlock(&mutex_journal);

    return -1;
}

int journal_commit(uint64_t id) {

    if (archivo_journal == NULL)
        return -1;

    pthread_mutex_lock(&mutex_journal);

    int resultado = journal_escribir_formato(
        "RECORD_COMMITED %llu\n",
        (unsigned long long)id
    );

    if (resultado == 0)
        resultado = journal_sincronizar();

    pthread_mutex_unlock(&mutex_journal);

    return resultado;
}


int journal_applied(uint64_t id) {

    if (archivo_journal == NULL)
        return -1;

    pthread_mutex_lock(&mutex_journal);

    int resultado = journal_escribir_formato(
        "RECORD_APPLIED %llu\n",
        (unsigned long long)id
    );

    if (resultado == 0)
        resultado = journal_sincronizar();

    pthread_mutex_unlock(&mutex_journal);

    return resultado;
}


void journal_destruir(void) {

    pthread_mutex_lock(&mutex_journal);

    if (archivo_journal != NULL) {

        if (fclose(archivo_journal) != 0)
            perror("Error al cerrar el journal");

        archivo_journal = NULL;
    }

    pthread_mutex_unlock(&mutex_journal);
}
