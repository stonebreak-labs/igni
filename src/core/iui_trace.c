#include "iui_internal.h"
#include <stdio.h>
#include <string.h>

#define IUI_TRACE_DEFAULT_CAP 256u

static const char *iui_trace_val_kind_name(uint32_t vk) {
    switch ((iui_val_kind_t)vk) {
        case IUI_VAL_BOOL: return "bool";
        case IUI_VAL_I32:  return "i32";
        case IUI_VAL_F32:  return "f32";
        case IUI_VAL_RGBA: return "rgba";
        case IUI_VAL_STR:  return "str";
        case IUI_VAL_PTR:  return "ptr";
        default:           return "unknown";
    }
}

const char *iui_trace_kind_name(iui_trace_kind_t kind) {
    switch (kind) {
        case IUI_TRACE_SIGNAL_WRITE:   return "signal_write";
        case IUI_TRACE_NODE_DIRTY:     return "node_dirty";
        case IUI_TRACE_LAYOUT_SOLVE:   return "layout_solve";
        case IUI_TRACE_RENDER_COMPILE: return "render_compile";
        default:                       return "unknown";
    }
}

void iui_trace_set_enabled(iui_ctx_t *ctx, bool enabled) {
    if (!ctx) return;
    if (enabled && !ctx->trace_ring) {
        ctx->trace_ring = (iui_trace_ev_t *)iui_mem_calloc(
            &ctx->alloc, IUI_TRACE_DEFAULT_CAP, sizeof(iui_trace_ev_t));
        if (!ctx->trace_ring) {
            ctx->trace_enabled = false;
            return;
        }
        ctx->trace_cap = IUI_TRACE_DEFAULT_CAP;
    }
    ctx->trace_enabled = enabled;
}

bool iui_trace_is_enabled(const iui_ctx_t *ctx) {
    return ctx ? ctx->trace_enabled : false;
}

void iui_trace_clear(iui_ctx_t *ctx) {
    if (!ctx) return;
    ctx->trace_head  = 0u;
    ctx->trace_count = 0u;
    ctx->trace_total = 0u;
}

uint32_t iui_trace_count(const iui_ctx_t *ctx) {
    return ctx ? ctx->trace_count : 0u;
}

uint64_t iui_trace_total(const iui_ctx_t *ctx) {
    return ctx ? ctx->trace_total : 0u;
}

bool iui_trace_get(const iui_ctx_t *ctx, uint32_t index, iui_trace_ev_t *out) {
    if (!ctx || !out || !ctx->trace_ring || index >= ctx->trace_count || ctx->trace_cap == 0u) {
        return false;
    }
    uint32_t start = (ctx->trace_count < ctx->trace_cap)
                   ? 0u
                   : ctx->trace_head;
    uint32_t slot = (start + index) % ctx->trace_cap;
    *out = ctx->trace_ring[slot];
    return true;
}

void iui_trace_record(iui_ctx_t *ctx, iui_trace_kind_t kind, uint32_t handle_raw,
                      uint32_t a, uint32_t b, uint64_t c) {
    if (!ctx || !ctx->trace_enabled || !ctx->trace_ring || ctx->trace_cap == 0u) return;
    uint32_t slot = ctx->trace_head;
    iui_trace_ev_t *ev = &ctx->trace_ring[slot];
    ev->seq        = ++ctx->trace_total;
    ev->kind       = kind;
    ev->handle_raw = handle_raw;
    ev->a          = a;
    ev->b          = b;
    ev->c          = c;
    ctx->trace_head = (slot + 1u) % ctx->trace_cap;
    if (ctx->trace_count < ctx->trace_cap) {
        ctx->trace_count++;
    }
}

void iui_trace_shutdown_ctx(iui_ctx_t *ctx) {
    if (!ctx) return;
    iui_mem_free(&ctx->alloc, ctx->trace_ring);
    ctx->trace_ring    = NULL;
    ctx->trace_cap     = 0u;
    ctx->trace_head    = 0u;
    ctx->trace_count   = 0u;
    ctx->trace_total   = 0u;
    ctx->trace_enabled = false;
}

bool iui_trace_write_json(const iui_ctx_t *ctx, iui_str_buf_t *out) {
    if (!ctx || !out) return false;
    iui_str_buf_clear(out);

    char hdr[256];
    snprintf(hdr, sizeof(hdr),
             "{\"ok\":true,\"enabled\":%s,\"capacity\":%u,\"count\":%u,\"total\":%llu,\"events\":[",
             ctx->trace_enabled ? "true" : "false",
             ctx->trace_cap,
             ctx->trace_count,
             (unsigned long long)ctx->trace_total);
    iui_str_buf_append_cstr(out, hdr);

    for (uint32_t i = 0u; i < ctx->trace_count; i++) {
        iui_trace_ev_t ev;
        if (!iui_trace_get(ctx, i, &ev)) break;
        if (i > 0u) iui_str_buf_append_cstr(out, ",");

        char item[256];
        switch (ev.kind) {
            case IUI_TRACE_SIGNAL_WRITE:
                snprintf(item, sizeof(item),
                         "{\"seq\":%llu,\"kind\":\"signal_write\",\"sig\":%u,"
                         "\"val_kind\":\"%s\",\"subs\":%u,\"version\":%llu}",
                         (unsigned long long)ev.seq, ev.handle_raw,
                         iui_trace_val_kind_name(ev.a), ev.b,
                         (unsigned long long)ev.c);
                break;
            case IUI_TRACE_NODE_DIRTY:
                snprintf(item, sizeof(item),
                         "{\"seq\":%llu,\"kind\":\"node_dirty\",\"node\":%u,"
                         "\"mask\":%u,\"layout\":%s,\"paint\":%s}",
                         (unsigned long long)ev.seq, ev.handle_raw, ev.a,
                         (ev.a & IUI_DIRTY_LAYOUT) ? "true" : "false",
                         (ev.a & IUI_DIRTY_PAINT) ? "true" : "false");
                break;
            case IUI_TRACE_LAYOUT_SOLVE:
                snprintf(item, sizeof(item),
                         "{\"seq\":%llu,\"kind\":\"layout_solve\",\"win\":%u,"
                         "\"visits\":%u,\"cache_hits\":%u,\"pass\":%llu}",
                         (unsigned long long)ev.seq, ev.handle_raw,
                         ev.a, ev.b, (unsigned long long)ev.c);
                break;
            case IUI_TRACE_RENDER_COMPILE:
                snprintf(item, sizeof(item),
                         "{\"seq\":%llu,\"kind\":\"render_compile\",\"win\":%u,"
                         "\"cmds\":%u,\"compile\":%llu}",
                         (unsigned long long)ev.seq, ev.handle_raw,
                         ev.a, (unsigned long long)ev.c);
                break;
            default:
                snprintf(item, sizeof(item),
                         "{\"seq\":%llu,\"kind\":\"unknown\",\"handle\":%u}",
                         (unsigned long long)ev.seq, ev.handle_raw);
                break;
        }
        iui_str_buf_append_cstr(out, item);
    }

    iui_str_buf_append_cstr(out, "]}");
    return true;
}
