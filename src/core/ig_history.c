#include "ig_internal.h"

#include <string.h>

/* ==================== Reactive Route History Stack ==================== */

static void ig_history_sync_sigs(ig_ctx_t *ctx, ig_history_t *h) {
    if (!ctx || !h) return;
    bool cb = ig_history_can_back(h);
    bool cf = ig_history_can_forward(h);
    IG_BATCH(ctx) {
        if (!ig_sig_is_null(h->can_back_sig))    ig_sig_set_bool(ctx, h->can_back_sig, cb);
        if (!ig_sig_is_null(h->can_forward_sig)) ig_sig_set_bool(ctx, h->can_forward_sig, cf);
    }
}

void ig_history_init(ig_ctx_t *ctx, ig_history_t *h) {
    if (!h) return;
    memset(h, 0, sizeof(*h));
    h->cursor = -1;
    if (ctx) {
        if (h == &ctx->history) ctx->history_free_fn = ig_history_free;
        h->can_back_sig    = ig_sig_bool(ctx, false);
        h->can_forward_sig = ig_sig_bool(ctx, false);
    }
}

void ig_history_free(ig_ctx_t *ctx, ig_history_t *h) {
    if (!h) return;
    ig_alloc_t a = ctx ? ctx->alloc : ig_alloc_default();
    for (uint32_t i = 0u; i < h->count && i < IG_HISTORY_MAX_ENTRIES; i++) {
        ig_mem_free(&a, h->entries[i]);
        h->entries[i] = NULL;
    }
    h->count  = 0u;
    h->cursor = -1;
}

void ig_history_push(ig_ctx_t *ctx, ig_history_t *h, const char *route) {
    if (!ctx || !h || !route || route[0] == '\0') return;
    /* Deduplicate consecutive identical routes */
    if (h->cursor >= 0 && (uint32_t)h->cursor < h->count &&
        h->entries[h->cursor] && strcmp(h->entries[h->cursor], route) == 0) {
        return;
    }
    /* Truncate forward entries if pushing after navigating back */
    if (h->cursor + 1 < (int32_t)h->count) {
        for (uint32_t i = (uint32_t)(h->cursor + 1); i < h->count; i++) {
            ig_mem_free(&ctx->alloc, h->entries[i]);
            h->entries[i] = NULL;
        }
        h->count = (uint32_t)(h->cursor + 1);
    }
    /* Evict oldest entry when capped ring reaches capacity */
    if (h->count >= IG_HISTORY_MAX_ENTRIES) {
        ig_mem_free(&ctx->alloc, h->entries[0]);
        memmove(&h->entries[0], &h->entries[1],
                (IG_HISTORY_MAX_ENTRIES - 1u) * sizeof(h->entries[0]));
        h->entries[IG_HISTORY_MAX_ENTRIES - 1u] = NULL;
        h->count = IG_HISTORY_MAX_ENTRIES - 1u;
        if (h->cursor > 0) h->cursor--;
    }
    char *copy = ig_strdup_alloc(&ctx->alloc, route);
    if (!copy) return;
    h->entries[h->count] = copy;
    h->cursor            = (int32_t)h->count;
    h->count++;
    ig_history_sync_sigs(ctx, h);
}

const char *ig_history_back(ig_ctx_t *ctx, ig_history_t *h) {
    if (!ctx || !h || h->cursor <= 0) return NULL;
    h->cursor--;
    ig_history_sync_sigs(ctx, h);
    return h->entries[h->cursor];
}

const char *ig_history_forward(ig_ctx_t *ctx, ig_history_t *h) {
    if (!ctx || !h || h->cursor < 0 || (uint32_t)(h->cursor + 1) >= h->count) return NULL;
    h->cursor++;
    ig_history_sync_sigs(ctx, h);
    return h->entries[h->cursor];
}

const char *ig_history_current(const ig_history_t *h) {
    if (!h || h->cursor < 0 || (uint32_t)h->cursor >= h->count) return NULL;
    return h->entries[h->cursor];
}

bool ig_history_can_back(const ig_history_t *h) {
    return h != NULL && h->cursor > 0;
}

bool ig_history_can_forward(const ig_history_t *h) {
    return h != NULL && h->cursor >= 0 && (uint32_t)(h->cursor + 1) < h->count;
}

uint32_t ig_history_count(const ig_history_t *h) {
    return h ? h->count : 0u;
}

ig_history_t *ig_ctx_history(ig_ctx_t *ctx) {
    if (!ctx) return NULL;
    if (!ctx->history_inited) {
        /* Own context-global history signals in root_scope so child scope disposal never drops them */
        ig_scope_push(ctx, ctx->root_scope);
        ig_history_init(ctx, &ctx->history);
        ig_scope_pop(ctx);
        ctx->history_free_fn = ig_history_free;
        ctx->history_inited  = true;
    }
    return &ctx->history;
}

void ig_ctx_history_push(ig_ctx_t *ctx, const char *route) {
    ig_history_t *h = ig_ctx_history(ctx);
    if (h) ig_history_push(ctx, h, route);
}

const char *ig_ctx_history_back(ig_ctx_t *ctx) {
    ig_history_t *h = ig_ctx_history(ctx);
    return h ? ig_history_back(ctx, h) : NULL;
}

const char *ig_ctx_history_forward(ig_ctx_t *ctx) {
    ig_history_t *h = ig_ctx_history(ctx);
    return h ? ig_history_forward(ctx, h) : NULL;
}

const char *ig_ctx_history_current(const ig_ctx_t *ctx) {
    if (!ctx || !ctx->history_inited) return NULL;
    return ig_history_current(&ctx->history);
}

ig_sig_t ig_ctx_history_can_back_sig(ig_ctx_t *ctx) {
    ig_history_t *h = ig_ctx_history(ctx);
    return h ? h->can_back_sig : IG_SIG_NULL;
}

ig_sig_t ig_ctx_history_can_forward_sig(ig_ctx_t *ctx) {
    ig_history_t *h = ig_ctx_history(ctx);
    return h ? h->can_forward_sig : IG_SIG_NULL;
}
