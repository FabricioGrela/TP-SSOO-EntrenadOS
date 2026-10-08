#include <utils/contexto.h>
#include <string.h>

void contexto_inicializar(t_contexto* ctx) {
    memset(ctx, 0, sizeof(t_contexto));
}

void contexto_serializar(t_buffer* buffer, t_contexto* ctx) {
    buffer_add_uint32(buffer, ctx->PC);
    buffer_add_uint32(buffer, ctx->P0);
    buffer_add_uint32(buffer, ctx->P1);
    buffer_add_uint32(buffer, ctx->P2);
    buffer_add_uint32(buffer, ctx->P3);
    buffer_add_uint32(buffer, ctx->P4);
    buffer_add_uint32(buffer, ctx->P5);
    buffer_add_uint32(buffer, ctx->AX);
    buffer_add_uint32(buffer, ctx->BX);
    buffer_add_uint32(buffer, ctx->CX);
    buffer_add_uint32(buffer, ctx->DX);
    buffer_add_uint32(buffer, ctx->E1);
    buffer_add_uint32(buffer, ctx->E2);
    buffer_add_uint32(buffer, ctx->E3);
}

t_contexto contexto_deserializar(t_buffer* buffer) {
    t_contexto ctx;
    ctx.PC = buffer_read_uint32(buffer);
    ctx.P0 = buffer_read_uint32(buffer);
    ctx.P1 = buffer_read_uint32(buffer);
    ctx.P2 = buffer_read_uint32(buffer);
    ctx.P3 = buffer_read_uint32(buffer);
    ctx.P4 = buffer_read_uint32(buffer);
    ctx.P5 = buffer_read_uint32(buffer);
    ctx.AX = buffer_read_uint32(buffer);
    ctx.BX = buffer_read_uint32(buffer);
    ctx.CX = buffer_read_uint32(buffer);
    ctx.DX = buffer_read_uint32(buffer);
    ctx.E1 = buffer_read_uint32(buffer);
    ctx.E2 = buffer_read_uint32(buffer);
    ctx.E3 = buffer_read_uint32(buffer);
    return ctx;
}