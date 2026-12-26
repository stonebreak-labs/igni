#include "ig_internal.h"

#include <string.h>

/* ==================== Workbench Host A/B Review Inspection & Mutation API ====================
 * Isolated into its own TU (`libigni_wasm_os.a` / `libigni_wasm_pic.a`) so minimal apps and
 * initial WASM shells dead-code-strip host A/B diffing & inspection while keeping the 5
 * guest-facing `ig_ab_register`/`ig_ab_get`/`ig_ab_signal` hooks available to `#/studio`.
 */

void ig_ab_enable(ig_ctx_t *ctx, bool enabled) {
    if (!ctx) return;
    if (!enabled) {
        if (ctx->ab) ctx->ab->enabled = false;
        return;
    }
    if (!ctx->ab) {
        ig_ab_registry_t *ab = (ig_ab_registry_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_ab_registry_t));
        if (!ab) return;
        ig_scope_push(ctx, ctx->root_scope);
        ab->version_sig = ig_sig_i32(ctx, 0);
        ig_scope_pop(ctx);
        ctx->ab = ab;
    }
    ctx->ab->enabled = true;
}

uint32_t ig_ab_count(const ig_ctx_t *ctx) {
    if (!ctx || !ctx->ab || !ctx->ab->enabled) return 0u;
    return ctx->ab->count;
}

int32_t ig_ab_active_idx(const ig_ctx_t *ctx) {
    if (!ctx || !ctx->ab || !ctx->ab->enabled || ctx->ab->count == 0u) return 0;
    int32_t a = ctx->ab->active_idx;
    if (a < 0) a = 0;
    if ((uint32_t)a >= ctx->ab->count) a = (int32_t)(ctx->ab->count - 1u);
    return a;
}

void ig_ab_set_active_idx(ig_ctx_t *ctx, int32_t idx) {
    if (!ctx || !ctx->ab || !ctx->ab->enabled || ctx->ab->count == 0u) return;
    if (idx < 0) idx = 0;
    if ((uint32_t)idx >= ctx->ab->count) idx = (int32_t)(ctx->ab->count - 1u);
    if (ctx->ab->active_idx != idx) {
        ctx->ab->active_idx = idx;
        ig_ab_bump_version_(ctx, ctx->ab);
    }
}

bool ig_ab_item_info(const ig_ctx_t *ctx, uint32_t idx, ig_ab_item_info_t *out) {
    if (!ctx || !ctx->ab || !ctx->ab->enabled || idx >= ctx->ab->count || !out) return false;
    *out = ctx->ab->items[idx];
    return true;
}

bool ig_ab_set_option(ig_ctx_t *ctx, uint32_t idx, int32_t option_idx) {
    if (!ctx || !ctx->ab || !ctx->ab->enabled || idx >= ctx->ab->count) return false;
    ig_ab_item_info_t *it = &ctx->ab->items[idx];
    if (option_idx < 0 || (uint32_t)option_idx >= it->option_count) return false;
    it->selected_idx = option_idx;
    if (!ig_sig_is_null(it->sig)) {
        ig_sig_set_i32(ctx, it->sig, option_idx);
    }
    ig_ab_bump_version_(ctx, ctx->ab);
    return true;
}

bool ig_ab_pick_option(ig_ctx_t *ctx, uint32_t idx, int32_t option_idx) {
    if (!ctx || !ctx->ab || !ctx->ab->enabled || idx >= ctx->ab->count) return false;
    ig_ab_item_info_t *it = &ctx->ab->items[idx];
    if (option_idx < -1 || (option_idx >= 0 && (uint32_t)option_idx >= it->option_count)) return false;
    it->picked_idx = option_idx;
    if (option_idx >= 0) {
        it->selected_idx = option_idx;
        if (!ig_sig_is_null(it->sig)) {
            ig_sig_set_i32(ctx, it->sig, option_idx);
        }
    }
    ig_ab_bump_version_(ctx, ctx->ab);
    return true;
}

void ig_ab_clear_picks(ig_ctx_t *ctx) {
    if (!ctx || !ctx->ab || !ctx->ab->enabled) return;
    for (uint32_t i = 0u; i < ctx->ab->count; i++) {
        ctx->ab->items[i].picked_idx = -1;
    }
    ig_ab_bump_version_(ctx, ctx->ab);
}

void ig_ab_begin_reload(ig_ctx_t *ctx) {
    if (!ctx || !ctx->ab || !ctx->ab->enabled) return;
    ig_ab_registry_t *ab = ctx->ab;
    ab->in_reload = true;
    for (uint32_t i = 0u; i < ab->count; i++) {
        ab->seen[i]              = false;
        ab->items[i].marked_node = IG_NODE_NULL;
    }
}

void ig_ab_end_reload(ig_ctx_t *ctx) {
    if (!ctx || !ctx->ab || !ctx->ab->enabled) return;
    ig_ab_registry_t *ab = ctx->ab;
    ab->in_reload = false;
    uint32_t dst = 0u;
    for (uint32_t i = 0u; i < ab->count; i++) {
        if (ab->seen[i]) {
            if (dst != i) {
                ab->items[dst] = ab->items[i];
                ab->seen[dst]  = true;
            }
            dst++;
        } else {
            if (!ig_sig_is_null(ab->items[i].sig)) {
                ig_sig_dispose(ctx, ab->items[i].sig);
            }
        }
    }
    ab->count = dst;
    if (ab->count == 0u) {
        ab->active_idx = 0;
    } else if (ab->active_idx < 0) {
        ab->active_idx = 0;
    } else if ((uint32_t)ab->active_idx >= ab->count) {
        ab->active_idx = (int32_t)(ab->count - 1u);
    }
    ig_ab_bump_version_(ctx, ab);
}

ig_sig_t ig_ab_version_signal(ig_ctx_t *ctx) {
    if (!ctx || !ctx->ab || !ctx->ab->enabled) return IG_SIG_NULL;
    return ctx->ab->version_sig;
}

uint64_t ig_ab_node_visual_hash(const ig_ctx_t *ctx, ig_node_t node) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return 0u;

    const ig_style_hot_t *sh = &ctx->nodes.style_hot[idx];
    uint32_t words[24];
    uint32_t wc = 0u;
    words[wc++] = (uint32_t)ctx->nodes.kind[idx];
    words[wc++] = (uint32_t)sh->bg_kind | ((uint32_t)sh->bg_tok << 8) |
                  ((uint32_t)sh->border_tok << 16) | ((uint32_t)sh->elev << 24);
    words[wc++] = (uint32_t)(int)(sh->border_w * 10.0f + 0.5f);
    words[wc++] = (uint32_t)(int)(sh->radius_all * 10.0f + 0.5f);
    words[wc++] = (uint32_t)(int)(sh->opacity * 100.0f + 0.5f);
    words[wc++] = (uint32_t)sh->inner_rim_q | ((uint32_t)sh->flags << 8);
    if (sh->bg_kind == (uint8_t)IG_BG_SOLID && sh->bg_tok == (uint8_t)IG_TOK_NONE) {
        words[wc++] = (uint32_t)(int)(sh->bg_color.r * 255.0f + 0.5f) |
                      ((uint32_t)(int)(sh->bg_color.g * 255.0f + 0.5f) << 8) |
                      ((uint32_t)(int)(sh->bg_color.b * 255.0f + 0.5f) << 16) |
                      ((uint32_t)(int)(sh->bg_color.a * 255.0f + 0.5f) << 24);
    }

    const ig_style_ext_t *sx = ig_node_style_ext_ro(ctx, idx);
    if (sx) {
        words[wc++] = (uint32_t)(int)(sx->backdrop_blur_px * 10.0f + 0.5f) |
                      ((sx->glass_crystal ? 1u : 0u) << 16);
        words[wc++] = (uint32_t)(int)(sx->radius.tl * 10.0f + 0.5f) |
                      ((uint32_t)(int)(sx->radius.br * 10.0f + 0.5f) << 16);
    }

    const ig_node_content_t *cn = ig_node_content_ro(ctx, idx);
    if (cn) {
        words[wc++] = (uint32_t)cn->type_role | ((uint32_t)cn->fg_tok << 8) |
                      ((cn->monospace ? 1u : 0u) << 16) | ((uint32_t)cn->text_align << 18);
        if (cn->has_fg_color && cn->fg_tok == IG_TOK_NONE) {
            words[wc++] = (uint32_t)(int)(cn->fg_color.r * 255.0f + 0.5f) |
                          ((uint32_t)(int)(cn->fg_color.g * 255.0f + 0.5f) << 8) |
                          ((uint32_t)(int)(cn->fg_color.b * 255.0f + 0.5f) << 16) |
                          ((uint32_t)(int)(cn->fg_color.a * 255.0f + 0.5f) << 24);
        }
        if (ctx->nodes.kind[idx] == (uint8_t)IG_NODE_ICON) {
            words[wc++] = (uint32_t)cn->icon | ((uint32_t)(int)(cn->icon_size_rem * 100.0f + 0.5f) << 16);
        }
    }

    const ig_node_a11y_t *a11y = ig_node_a11y_ro(ctx, idx);
    if (a11y) {
        words[wc++] = (uint32_t)a11y->role | ((uint32_t)a11y->heading_level << 16);
    }

    return ig_hash_bytes(words, (size_t)wc * sizeof(uint32_t));
}

bool ig_ab_preview_set_now(ig_ctx_t *ctx, ig_sig_t sig, int32_t value) {
    if (!ctx || ig_sig_is_null(sig) || ctx->flushing) return false;
    uint32_t saved_batch = ctx->batch_depth;
    ctx->batch_depth = 0u;
    ig_reactive_flush(ctx);
    bool changed = ig_sig_set_i32(ctx, sig, value);
    ig_reactive_flush(ctx);
    ctx->batch_depth = saved_batch;
    return changed;
}
