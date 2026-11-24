#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <stdint.h>
#include <readline/readline.h>
#include <readline/history.h>

#include "comandos.h"
#include "filesystem.h"

#define MAX_WRITE_BYTES 20

// --- Comandos de consola ------------------------------------------------

static void comando_cat(const char* nombre, const char* cant_str) {
    if (nombre == NULL || cant_str == NULL) {
        printf("Uso: CAT <CheckpointName> <cantBytes>\n");
        return;
    }

    char* fin;

    if (!isdigit((unsigned char) cant_str[0])) {
        printf("cantBytes debe ser un número positivo\n");
        return;
    }

    unsigned long cant = strtoul(cant_str, &fin, 10);

    if (*fin != '\0') {
        printf("cantBytes debe ser un número positivo\n");
        return;
    }

    if (cant > UINT32_MAX) cant = UINT32_MAX;

    uint8_t* datos = NULL;
    uint32_t leidos = 0, total = 0;

    t_resultado_fs res = fs_leer(nombre, (uint32_t) cant, &datos, &leidos, &total);

    if (res != FS_OK) {
        printf("Error: %s\n", fs_mensaje_error(res));
        return;
    }

    printf("%s (%u de %u bytes): ", nombre, leidos, total);

    for (uint32_t i = 0; i < leidos; i++) {
        printf("%02X", datos[i]);
    }

    printf("\n");
    free(datos);
}

static void comando_write(const char* nombre, const char* hexa) {
    if (nombre == NULL || hexa == NULL) {
        printf("Uso: WRITE <CheckpointName> <hexaContent>\n");
        return;
    }

    size_t len = strlen(hexa);

    if (len == 0 || len % 2 != 0 || len > 2 * MAX_WRITE_BYTES) {
        printf("El contenido debe tener una cantidad par de dígitos hexadecimales, hasta %d bytes (%d dígitos)\n",
               MAX_WRITE_BYTES, 2 * MAX_WRITE_BYTES);
        return;
    }

    uint8_t bytes[MAX_WRITE_BYTES];

    for (size_t i = 0; i < len / 2; i++) {
        char par[3] = { hexa[2 * i], hexa[2 * i + 1], '\0' };

        if (!isxdigit((unsigned char) par[0]) ||
            !isxdigit((unsigned char) par[1])) {
            printf("El contenido tiene caracteres que no son hexadecimales\n");
            return;
        }

        bytes[i] = (uint8_t) strtoul(par, NULL, 16);
    }

    t_resultado_fs res = fs_guardar(nombre, bytes, (uint32_t) (len / 2));

    if (res == FS_OK) {
        printf("Checkpoint %s guardado (%zu bytes)\n", nombre, len / 2);
    } else {
        printf("Error: %s\n", fs_mensaje_error(res));
    }
}

static void comando_rm(const char* nombre) {
    if (nombre == NULL) {
        printf("Uso: RM <CheckpointName>\n");
        return;
    }

    t_resultado_fs res = fs_eliminar(nombre);

    if (res == FS_OK) {
        printf("Checkpoint %s eliminado\n", nombre);
    } else {
        printf("Error: %s\n", fs_mensaje_error(res));
    }
}

// --- Interpretación de comandos -----------------------------------------

static void ejecutar_comando(char* linea) {
    char* saveptr = NULL;

    char* comando = strtok_r(linea, " \t", &saveptr);

    if (comando == NULL) return;

    char* arg1 = strtok_r(NULL, " \t", &saveptr);
    char* arg2 = strtok_r(NULL, " \t", &saveptr);

    if (strcasecmp(comando, "INFO") == 0) {
        fs_mostrar_info();

    } else if (strcasecmp(comando, "LS") == 0) {
        fs_listar();

    } else if (strcasecmp(comando, "CAT") == 0) {
        comando_cat(arg1, arg2);

    } else if (strcasecmp(comando, "WRITE") == 0) {
        comando_write(arg1, arg2);

    } else if (strcasecmp(comando, "RM") == 0) {
        comando_rm(arg1);

    } else {
        printf("Comando desconocido: %s (disponibles: INFO, LS, CAT, WRITE, RM)\n", comando);
    }
}

// --- Hilo de consola -----------------------------------------------------

void* consola(void* arg) {
    (void) arg;

    char* linea;

    rl_catch_signals = 0;
    while ((linea = readline("storage> ")) != NULL) {

        if (*linea) {
            add_history(linea);
        }

        ejecutar_comando(linea);
        free(linea);
    }

    return NULL;
}