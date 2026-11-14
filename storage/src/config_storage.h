#ifndef CONFIG_STORAGE_H_
#define CONFIG_STORAGE_H_

typedef struct {
    char* puerto_escucha;
    char* log_level;
    char* path_storage;
    int cant_bloques;
    int tam_bloque;
    int bloques_directorio;
    int retardo_acceso_bloque;
    int retardo_commit;
    int sync_aplicacion;
} t_config_storage;

#endif
