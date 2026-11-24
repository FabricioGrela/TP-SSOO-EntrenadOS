#include "memoria.h"
#include "offload.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <commons/collections/list.h>

// --- Estructuras ---------------------------------------------------------

// Entrada de la tabla de páginas de un Job.
typedef struct {
    bool asignada;      // la página pertenece a una asignación vigente (ALLOC sin FREE)
    bool presente;      // está cargada en un marco
    uint32_t marco;     // válido solo si presente
    uint32_t slot;      // lugar reservado en el Offload (válido si asignada)
    bool en_offload;    // el Offload tiene una copia válida de su contenido
} t_pagina;

// Registro de un ALLOC, para que FREE sepa cuántas páginas liberar.
typedef struct {
    uint32_t pagina_inicio;
    uint32_t cant_paginas;
    uint32_t tamanio;
} t_asignacion;

typedef struct {
    uint32_t jid;
    t_pagina* paginas;        // tabla de páginas (fuera de la memoria de datos)
    uint32_t cant_paginas;    // largo del arreglo (incluye huecos no asignados)
    t_list* asignaciones;
} t_job_memoria;

// Estado de cada marco de la memoria de datos.
typedef struct {
    bool libre;
    uint32_t jid;
    uint32_t pagina;
    bool lockeado;
    bool uso;               // para CLOCK-M
    bool modificado;        // para CLOCK-M y para decidir si hay que bajar al Offload
    uint64_t ultimo_acceso; // para LRU
} t_marco;

// --- Estado global -------------------------------------------------------

static void* memoria = NULL;       // memoria de datos contigua
static t_marco* marcos = NULL;
static uint32_t tam_memoria, tam_pagina, cant_marcos, retardo_ms;
static bool usar_lru;
static uint32_t puntero_clock = 0;
static uint64_t reloj = 0;
static t_list* jobs = NULL;
static t_log* logger = NULL;

// Un único mutex protege toda la memoria (marcos, tablas de páginas, datos).
static pthread_mutex_t mutex_memoria = PTHREAD_MUTEX_INITIALIZER;

// --- Auxiliares (llamar con mutex_memoria tomado) -------------------------

static t_job_memoria* buscar_job(uint32_t jid) {
    for (int i = 0; i < list_size(jobs); i++) {
        t_job_memoria* job = list_get(jobs, i);
        if (job->jid == jid) return job;
    }
    return NULL;
}

static void esperar_retardo(void) {
    usleep(retardo_ms * 1000);
}

static void tocar_marco(uint32_t idx, bool escritura) {
    reloj++;
    marcos[idx].ultimo_acceso = reloj;
    marcos[idx].uso = true;
    if (escritura) marcos[idx].modificado = true;
}

static void liberar_marco(uint32_t idx) {
    marcos[idx].libre = true;
    marcos[idx].lockeado = false;
    marcos[idx].uso = false;
    marcos[idx].modificado = false;
}

static int buscar_marco_libre(void) {
    for (uint32_t i = 0; i < cant_marcos; i++) {
        if (marcos[i].libre) return (int) i;
    }
    return -1;
}

// --- Algoritmos de reemplazo ----------------------------------------------

static int victima_lru(void) {
    int v = -1;
    for (uint32_t i = 0; i < cant_marcos; i++) {
        if (marcos[i].libre || marcos[i].lockeado) continue;
        if (v == -1 || marcos[i].ultimo_acceso < marcos[v].ultimo_acceso) v = (int) i;
    }
    return v;
}

// Clock Modificado: 1ra pasada busca (uso=0, mod=0) sin tocar nada; 2da busca
// (uso=0, mod=1) y va poniendo uso=0 a lo que pasa. Si ninguna encuentra,
// se repite (tras la 2da pasada todos tienen uso=0, así que la 2da vuelta
// siempre termina si hay algún marco sin lockear).
static int victima_clock_m(void) {
    for (int vuelta = 0; vuelta < 2; vuelta++) {
        for (uint32_t i = 0; i < cant_marcos; i++) {
            uint32_t idx = (puntero_clock + i) % cant_marcos;
            t_marco* m = &marcos[idx];
            if (m->libre || m->lockeado) continue;
            if (!m->uso && !m->modificado) {
                puntero_clock = (idx + 1) % cant_marcos;
                return (int) idx;
            }
        }
        for (uint32_t i = 0; i < cant_marcos; i++) {
            uint32_t idx = (puntero_clock + i) % cant_marcos;
            t_marco* m = &marcos[idx];
            if (m->libre || m->lockeado) continue;
            if (!m->uso && m->modificado) {
                puntero_clock = (idx + 1) % cant_marcos;
                return (int) idx;
            }
            m->uso = false;
        }
    }
    return -1;
}

// Devuelve un marco listo para usar: uno libre o uno recién desalojado.
// -1 si no hay libres y todos los residentes están lockeados.
static int conseguir_marco(void) {
    int idx = buscar_marco_libre();
    if (idx >= 0) return idx;

    int v = usar_lru ? victima_lru() : victima_clock_m();
    if (v < 0) return -1;

    t_marco* victima = &marcos[v];
    t_job_memoria* job_v = buscar_job(victima->jid);
    t_pagina* pag_v = &job_v->paginas[victima->pagina];

    log_info(logger, "## Reemplazo - Marco: %d - JID Víctima: %u - Página Víctima: %u",
             v, victima->jid, victima->pagina);

    // Solo se baja al Offload si cambió desde que se subió. Si no cambió, o
    // el Offload ya tiene su copia o su contenido sigue siendo todo ceros.
    if (victima->modificado) {
        offload_escribir(pag_v->slot, (char*) memoria + (size_t) v * tam_pagina);
        pag_v->en_offload = true;
        log_info(logger, "## JID: %u - Bajada al Offload - Página: %u", victima->jid, victima->pagina);
    }

    pag_v->presente = false;
    liberar_marco((uint32_t) v);
    return v;
}

// --- Inicialización ---------------------------------------------------------

bool memoria_init(uint32_t tam_mem, uint32_t tam_pag, uint32_t retardo, char* algoritmo, t_log* log) {
    if (tam_pag == 0 || tam_mem < tam_pag || tam_mem % tam_pag != 0) return false;

    logger = log;
    tam_memoria = tam_mem;
    tam_pagina = tam_pag;
    retardo_ms = retardo;
    cant_marcos = tam_mem / tam_pag;
    usar_lru = (strcmp(algoritmo, "LRU") == 0);

    memoria = calloc(1, tam_memoria);
    marcos = calloc(cant_marcos, sizeof(t_marco));
    if (memoria == NULL || marcos == NULL) return false;

    for (uint32_t i = 0; i < cant_marcos; i++) marcos[i].libre = true;

    jobs = list_create();
    return true;
}

static void destruir_job(void* elemento) {
    t_job_memoria* job = elemento;
    list_destroy_and_destroy_elements(job->asignaciones, free);
    free(job->paginas);
    free(job);
}

void memoria_destroy(void) {
    list_destroy_and_destroy_elements(jobs, destruir_job);
    free(marcos);
    free(memoria);
}

// --- Jobs -------------------------------------------------------------------

bool memoria_crear_job(uint32_t jid) {
    pthread_mutex_lock(&mutex_memoria);

    if (buscar_job(jid) != NULL) {
        pthread_mutex_unlock(&mutex_memoria);
        return false;
    }

    t_job_memoria* job = malloc(sizeof(t_job_memoria));
    job->jid = jid;
    job->paginas = NULL;
    job->cant_paginas = 0;
    job->asignaciones = list_create();
    list_add(jobs, job);

    pthread_mutex_unlock(&mutex_memoria);
    return true;
}

bool memoria_finalizar_job(uint32_t jid) {
    pthread_mutex_lock(&mutex_memoria);

    t_job_memoria* job = buscar_job(jid);
    if (job == NULL) {
        pthread_mutex_unlock(&mutex_memoria);
        return false;
    }

    for (uint32_t i = 0; i < job->cant_paginas; i++) {
        t_pagina* p = &job->paginas[i];
        if (!p->asignada) continue;
        if (p->presente) liberar_marco(p->marco);
        offload_liberar(p->slot);
    }

    list_remove_element(jobs, job);
    destruir_job(job);

    pthread_mutex_unlock(&mutex_memoria);
    return true;
}

// --- ALLOC / FREE -----------------------------------------------------------

t_resultado_mem memoria_asignar(uint32_t jid, uint32_t tamanio, uint32_t* dir_logica) {
    if (tamanio == 0) return MEM_ERROR;
    uint32_t n = (tamanio + tam_pagina - 1) / tam_pagina;

    pthread_mutex_lock(&mutex_memoria);

    t_job_memoria* job = buscar_job(jid);
    if (job == NULL) {
        pthread_mutex_unlock(&mutex_memoria);
        return MEM_ERROR;
    }

    // 1) Reservar el lugar en el Offload. Si falta espacio, no se toca nada.
    uint32_t* slots = malloc(n * sizeof(uint32_t));
    for (uint32_t k = 0; k < n; k++) {
        if (!offload_reservar(&slots[k])) {
            for (uint32_t j = 0; j < k; j++) offload_liberar(slots[j]);
            free(slots);
            pthread_mutex_unlock(&mutex_memoria);
            return MEM_SIN_ESPACIO;
        }
    }

    // 2) Buscar n páginas consecutivas sin asignar (first-fit). Si no hay,
    //    se extiende la tabla (aprovechando un hueco final si lo hubiera).
    uint32_t inicio = 0, start = 0, run = 0;
    bool encontrado = false;
    for (uint32_t i = 0; i < job->cant_paginas; i++) {
        if (!job->paginas[i].asignada) {
            if (run == 0) start = i;
            run++;
            if (run == n) { inicio = start; encontrado = true; break; }
        } else {
            run = 0;
        }
    }

    if (!encontrado) {
        inicio = (run > 0) ? start : job->cant_paginas;
        uint32_t nuevo = inicio + n;
        t_pagina* tabla = realloc(job->paginas, nuevo * sizeof(t_pagina));
        if (tabla == NULL) {
            for (uint32_t k = 0; k < n; k++) offload_liberar(slots[k]);
            free(slots);
            pthread_mutex_unlock(&mutex_memoria);
            return MEM_ERROR;
        }
        memset(&tabla[job->cant_paginas], 0, (nuevo - job->cant_paginas) * sizeof(t_pagina));
        job->paginas = tabla;
        job->cant_paginas = nuevo;
    }

    // 3) Registrar las páginas. Nacen sin marco: se cargan recién al accederlas.
    for (uint32_t k = 0; k < n; k++) {
        t_pagina* p = &job->paginas[inicio + k];
        p->asignada = true;
        p->presente = false;
        p->en_offload = false;
        p->slot = slots[k];
    }
    free(slots);

    t_asignacion* asig = malloc(sizeof(t_asignacion));
    asig->pagina_inicio = inicio;
    asig->cant_paginas = n;
    asig->tamanio = tamanio;
    list_add(job->asignaciones, asig);

    *dir_logica = inicio * tam_pagina;
    log_info(logger, "## JID: %u - Asignación - Dirección Lógica: %u - Tamaño: %u",
             jid, *dir_logica, tamanio);

    pthread_mutex_unlock(&mutex_memoria);
    return MEM_OK;
}

t_resultado_mem memoria_liberar(uint32_t jid, uint32_t dir_logica) {
    pthread_mutex_lock(&mutex_memoria);

    t_job_memoria* job = buscar_job(jid);
    if (job == NULL || dir_logica % tam_pagina != 0) {
        pthread_mutex_unlock(&mutex_memoria);
        return MEM_ERROR;
    }

    uint32_t pagina_inicio = dir_logica / tam_pagina;
    t_asignacion* asig = NULL;
    for (int i = 0; i < list_size(job->asignaciones); i++) {
        t_asignacion* a = list_get(job->asignaciones, i);
        if (a->pagina_inicio == pagina_inicio) { asig = a; break; }
    }

    if (asig == NULL) {
        pthread_mutex_unlock(&mutex_memoria);
        return MEM_ERROR;
    }

    for (uint32_t k = 0; k < asig->cant_paginas; k++) {
        t_pagina* p = &job->paginas[asig->pagina_inicio + k];
        if (p->presente) liberar_marco(p->marco);
        offload_liberar(p->slot);
        memset(p, 0, sizeof(t_pagina));
    }

    log_info(logger, "## JID: %u - Liberación - Dirección Lógica: %u - Tamaño: %u",
             jid, dir_logica, asig->tamanio);

    list_remove_element(job->asignaciones, asig);
    free(asig);

    pthread_mutex_unlock(&mutex_memoria);
    return MEM_OK;
}

// --- Obtención de marco / carga de página -----------------------------------

t_resultado_mem memoria_obtener_marco(uint32_t jid, uint32_t pagina, uint32_t* marco) {
    pthread_mutex_lock(&mutex_memoria);

    t_job_memoria* job = buscar_job(jid);
    if (job == NULL || pagina >= job->cant_paginas || !job->paginas[pagina].asignada) {
        pthread_mutex_unlock(&mutex_memoria);
        return MEM_ERROR;
    }

    t_pagina* p = &job->paginas[pagina];
    if (!p->presente) {
        pthread_mutex_unlock(&mutex_memoria);
        return MEM_PAGE_FAULT;
    }

    *marco = p->marco;
    marcos[p->marco].lockeado = true;
    tocar_marco(p->marco, false);
    log_debug(logger, "## JID: %u - Obtener marco - Página: %u - Marco: %u", jid, pagina, p->marco);

    pthread_mutex_unlock(&mutex_memoria);
    esperar_retardo();   // acceso a una página
    return MEM_OK;
}

t_resultado_mem memoria_cargar_pagina(uint32_t jid, uint32_t pagina) {
    pthread_mutex_lock(&mutex_memoria);

    t_job_memoria* job = buscar_job(jid);
    if (job == NULL || pagina >= job->cant_paginas || !job->paginas[pagina].asignada) {
        pthread_mutex_unlock(&mutex_memoria);
        return MEM_ERROR;
    }

    t_pagina* p = &job->paginas[pagina];
    if (p->presente) {   // ya la había traído otro pedido
        pthread_mutex_unlock(&mutex_memoria);
        return MEM_OK;
    }

    int idx = conseguir_marco();
    if (idx < 0) {
        pthread_mutex_unlock(&mutex_memoria);
        return MEM_SIN_VICTIMA;
    }

    void* destino = (char*) memoria + (size_t) idx * tam_pagina;
    if (p->en_offload) {
        offload_leer(p->slot, destino);
    } else {
        memset(destino, 0, tam_pagina);   // página nunca escrita: no hay nada que leer
    }

    marcos[idx].libre = false;
    marcos[idx].jid = jid;
    marcos[idx].pagina = pagina;
    marcos[idx].lockeado = false;
    marcos[idx].modificado = false;
    tocar_marco((uint32_t) idx, false);

    p->presente = true;
    p->marco = (uint32_t) idx;

    log_info(logger, "## JID: %u - Subida a Memoria - Página: %u - Marco: %d", jid, pagina, idx);

    pthread_mutex_unlock(&mutex_memoria);
    return MEM_OK;
}

// --- Lectura / escritura ----------------------------------------------------

static t_resultado_mem acceder(uint32_t jid, uint32_t dir_fisica, uint32_t tamanio,
                               void* buffer, bool escritura) {
    pthread_mutex_lock(&mutex_memoria);

    if (buscar_job(jid) == NULL || tamanio == 0 || (uint64_t) dir_fisica + tamanio > tam_memoria) {
        pthread_mutex_unlock(&mutex_memoria);
        return MEM_ERROR;
    }

    uint32_t primero = dir_fisica / tam_pagina;
    uint32_t ultimo = (dir_fisica + tamanio - 1) / tam_pagina;

    // Todos los marcos tocados deben estar ocupados y ser de este Job.
    for (uint32_t f = primero; f <= ultimo; f++) {
        if (marcos[f].libre || marcos[f].jid != jid) {
            pthread_mutex_unlock(&mutex_memoria);
            return MEM_ERROR;
        }
    }

    if (escritura) memcpy((char*) memoria + dir_fisica, buffer, tamanio);
    else           memcpy(buffer, (char*) memoria + dir_fisica, tamanio);

    for (uint32_t f = primero; f <= ultimo; f++) tocar_marco(f, escritura);

    log_info(logger, "## JID: %u - %s - Dir. Física: %u - Tamaño: %u",
             jid, escritura ? "Escritura" : "Lectura", dir_fisica, tamanio);

    pthread_mutex_unlock(&mutex_memoria);
    esperar_retardo();   // acceso a una página
    return MEM_OK;
}

t_resultado_mem memoria_leer(uint32_t jid, uint32_t dir_fisica, uint32_t tamanio, void* destino) {
    return acceder(jid, dir_fisica, tamanio, destino, false);
}

t_resultado_mem memoria_escribir(uint32_t jid, uint32_t dir_fisica, uint32_t tamanio, void* origen) {
    return acceder(jid, dir_fisica, tamanio, origen, true);
}

// --- Deslockeo ----------------------------------------------------------------

void memoria_deslockear(uint32_t jid) {
    pthread_mutex_lock(&mutex_memoria);
    for (uint32_t i = 0; i < cant_marcos; i++) {
        if (!marcos[i].libre && marcos[i].jid == jid) marcos[i].lockeado = false;
    }
    log_debug(logger, "## JID: %u - Deslockeo de marcos", jid);
    pthread_mutex_unlock(&mutex_memoria);
}

// --- Comandos de consola ------------------------------------------------------

void memoria_info(void) {
    pthread_mutex_lock(&mutex_memoria);

    uint32_t libres = 0, lockeados = 0;
    for (uint32_t i = 0; i < cant_marcos; i++) {
        if (marcos[i].libre) libres++;
        else if (marcos[i].lockeado) lockeados++;
    }
    uint32_t ocupados = cant_marcos - libres;
    uint32_t off_ocup = offload_slots_ocupados();
    uint32_t off_tot = offload_slots_totales();

    printf("Memoria ocupada: %.2f%% (%u de %u marcos)\n",
           100.0 * ocupados / cant_marcos, ocupados, cant_marcos);
    printf("Offload ocupado: %.2f%% (%u de %u slots)\n",
           off_tot ? 100.0 * off_ocup / off_tot : 0.0, off_ocup, off_tot);
    printf("Marcos - libres: %u / lockeados: %u / totales: %u\n", libres, lockeados, cant_marcos);
    printf("Jobs actuales: %d\n", list_size(jobs));

    pthread_mutex_unlock(&mutex_memoria);
}

void memoria_tls(void) {
    pthread_mutex_lock(&mutex_memoria);

    if (list_is_empty(jobs)) printf("No hay Jobs registrados\n");

    for (int i = 0; i < list_size(jobs); i++) {
        t_job_memoria* job = list_get(jobs, i);
        uint32_t residentes = 0, totales = 0;
        for (uint32_t p = 0; p < job->cant_paginas; p++) {
            if (job->paginas[p].asignada) totales++;
            if (job->paginas[p].presente) residentes++;
        }
        printf("JID: %u - Páginas residentes: %u - Páginas totales: %u\n",
               job->jid, residentes, totales);
    }

    pthread_mutex_unlock(&mutex_memoria);
}
