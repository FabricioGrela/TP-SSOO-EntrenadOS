// Mock de Planificador (puerto 8080) + Placa (puerto 8081) para probar el Core solo.
//
// Compilar (desde la raiz del repo):
//   gcc -g -Wall tests/mock_entorno.c -o tests/mock_entorno -Iutils/src -Lutils/lib -lutils -lcommons -lpthread
// Uso:
//   ./tests/mock_entorno            -> corre el Job completo sin interrumpir
//   ./tests/mock_entorno 5          -> manda una INTERRUPCION al recibir el 5to fetch
//
// El "Job" que sirve la Placa es un loop contador:
//   0: SET AX 3
//   1: SUB AX 1
//   2: JNZ AX 1
//   3: EXIT

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <poll.h>
#include <commons/log.h>
#include <utils/conexion.h>
#include <utils/paquete.h>
#include <utils/buffer.h>
#include <utils/contexto.h>

static char* programa[] = { "SET AX 3", "SUB AX 1", "JNZ AX 1", "EXIT" };
#define CANT_INSTRUCCIONES 4

static void enviar_job(int fd, uint32_t jid, t_contexto* ctx) {
    t_paquete* p = paquete_create(EJECUTAR_JOB);
    p->buffer = buffer_create(sizeof(uint32_t) + CONTEXTO_SIZE);
    buffer_add_uint32(p->buffer, jid);
    contexto_serializar(p->buffer, ctx);
    enviar_paquete(p, fd);
    paquete_destroy(p);
    printf("[MOCK] EJECUTAR_JOB enviado - JID: %u - PC: %u - AX: %u\n", jid, ctx->PC, ctx->AX);
}

static void enviar_interrupcion(int fd, uint32_t jid) {
    t_paquete* p = paquete_create(INTERRUPCION);
    p->buffer = buffer_create(2 * sizeof(uint32_t));
    buffer_add_uint32(p->buffer, jid);
    buffer_add_uint32(p->buffer, MOTIVO_INTERRUPCION);
    enviar_paquete(p, fd);
    paquete_destroy(p);
    printf("[MOCK] INTERRUPCION enviada - JID: %u\n", jid);
}

int main(int argc, char* argv[]) {
    int interrumpir_en = (argc > 1) ? atoi(argv[1]) : 0;
    int interrupcion_enviada = 0;
    int fetches = 0;

    t_log* logger = log_create(NULL, "MOCK", true, LOG_LEVEL_INFO);

    int srv_plan = iniciar_servidor(NULL, "8080", logger);
    int srv_placa = iniciar_servidor(NULL, "8081", logger);
    if (srv_plan == -1 || srv_placa == -1) return 1;

    printf("[MOCK] Esperando al Core...\n");

    // Handshake con el Core, lado Planificador (el Core espera HANDSHAKE_OK)
    int fd_plan = esperar_cliente(srv_plan, logger);
    t_paquete* hs = recibir_paquete(fd_plan);
    paquete_destroy(hs);
    t_paquete* ok = paquete_create(HANDSHAKE_OK);
    enviar_paquete(ok, fd_plan);
    paquete_destroy(ok);

    // Handshake con el Core, lado Placa
    int fd_placa = esperar_cliente(srv_placa, logger);
    hs = recibir_paquete(fd_placa);
    paquete_destroy(hs);

    uint32_t jid = 0;
    t_contexto ctx;
    contexto_inicializar(&ctx);
    enviar_job(fd_plan, jid, &ctx);

    struct pollfd fds[2] = {
        { .fd = fd_plan,  .events = POLLIN },
        { .fd = fd_placa, .events = POLLIN }
    };

    int terminado = 0;
    while (!terminado) {
        if (poll(fds, 2, -1) < 0) break;

        // --- Placa: pedidos de instruccion ---
        if (fds[1].revents & (POLLIN | POLLHUP)) {
            t_paquete* p = recibir_paquete(fd_placa);
            if (p == NULL) { printf("[MOCK] Core cerro la conexion con la Placa\n"); break; }

            if (p->codigo_operacion == FETCH_INSTRUCCION) {
                uint32_t jid_f = buffer_read_uint32(p->buffer);
                uint32_t pc = buffer_read_uint32(p->buffer);
                fetches++;
                printf("[MOCK] FETCH #%d - JID: %u - PC: %u\n", fetches, jid_f, pc);

                // La interrupcion se manda ANTES de responder el fetch, asi el Core
                // ya la tiene en el socket cuando llega a su Check Interrupt.
                if (interrumpir_en > 0 && !interrupcion_enviada && fetches == interrumpir_en) {
                    enviar_interrupcion(fd_plan, jid_f);
                    interrupcion_enviada = 1;
                }

                char* inst = (pc < CANT_INSTRUCCIONES) ? programa[pc] : "EXIT";
                t_paquete* r = paquete_create(INSTRUCCION);
                r->buffer = buffer_create(sizeof(uint32_t) + strlen(inst) + 1);
                buffer_add_string(r->buffer, inst);
                enviar_paquete(r, fd_placa);
                paquete_destroy(r);
            }
            paquete_destroy(p);
        }

        // --- Planificador: el Core devuelve el Job ---
        if (!terminado && (fds[0].revents & (POLLIN | POLLHUP))) {
            t_paquete* p = recibir_paquete(fd_plan);
            if (p == NULL) { printf("[MOCK] Core cerro la conexion con el Planificador\n"); break; }

            if (p->codigo_operacion == DEVOLVER_JOB) {
                uint32_t jid_d = buffer_read_uint32(p->buffer);
                uint32_t motivo = buffer_read_uint32(p->buffer);
                ctx = contexto_deserializar(p->buffer);
                printf("[MOCK] DEVOLVER_JOB - JID: %u - Motivo: %s - PC: %u - AX: %u\n",
                       jid_d, motivo == MOTIVO_SYSCALL_EXIT ? "EXIT" : "INTERRUPCION", ctx.PC, ctx.AX);

                if (motivo == MOTIVO_SYSCALL_EXIT) {
                    terminado = 1;
                } else {
                    enviar_job(fd_plan, jid_d, &ctx);  // vuelve a ejecutarlo con el contexto guardado
                }
            }
            paquete_destroy(p);
        }
    }

    printf("[MOCK] Fin de la prueba\n");
    close(fd_plan);
    close(fd_placa);
    close(srv_plan);
    close(srv_placa);
    log_destroy(logger);
    return 0;
}