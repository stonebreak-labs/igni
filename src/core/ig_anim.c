#include "ig_internal.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

typedef struct {
    uint16_t off;
    uint8_t  elem_sz;
} ig_anim_col_t;

static const ig_anim_col_t k_anim_cols[] = {
    { (uint16_t)offsetof(ig_anims_soa_t, alive),          sizeof(uint8_t) },
    { (uint16_t)offsetof(ig_anims_soa_t, generation),     sizeof(uint16_t) },
    { (uint16_t)offsetof(ig_anims_soa_t, is_spring),      sizeof(uint8_t) },
    { (uint16_t)offsetof(ig_anims_soa_t, prop),           sizeof(ig_anim_prop_t) },
    { (uint16_t)offsetof(ig_anims_soa_t, node),           sizeof(ig_node_t) },
    { (uint16_t)offsetof(ig_anims_soa_t, sig),            sizeof(ig_sig_t) },
    { (uint16_t)offsetof(ig_anims_soa_t, val),            sizeof(float) },
    { (uint16_t)offsetof(ig_anims_soa_t, vel),            sizeof(float) },
    { (uint16_t)offsetof(ig_anims_soa_t, start_val),      sizeof(float) },
    { (uint16_t)offsetof(ig_anims_soa_t, target_val),     sizeof(float) },
    { (uint16_t)offsetof(ig_anims_soa_t, start_rgba),     sizeof(ig_rgba_t) },
    { (uint16_t)offsetof(ig_anims_soa_t, target_rgba),    sizeof(ig_rgba_t) },
    { (uint16_t)offsetof(ig_anims_soa_t, start_bg_tok),   sizeof(uint8_t) },
    { (uint16_t)offsetof(ig_anims_soa_t, target_bg_tok),  sizeof(uint8_t) },
    { (uint16_t)offsetof(ig_anims_soa_t, target_bg_kind), sizeof(uint8_t) },
    { (uint16_t)offsetof(ig_anims_soa_t, elapsed),        sizeof(float) },
    { (uint16_t)offsetof(ig_anims_soa_t, duration),       sizeof(float) },
    { (uint16_t)offsetof(ig_anims_soa_t, ease),           sizeof(ig_ease_t) },
    { (uint16_t)offsetof(ig_anims_soa_t, cfg),            sizeof(ig_spring_cfg_t) },
};

static bool ig_anims_grow(ig_ctx_t *ctx, uint32_t min_cap) {
    ig_anims_soa_t *m = &ctx->anims;
    if (min_cap <= m->cap) return true;
    uint32_t ncap = m->cap ? m->cap * 2u : 32u;
    while (ncap < min_cap) ncap *= 2u;
    const ig_alloc_t *a = &ctx->alloc;
    uint32_t ocap = m->cap;
    char *base = (char *)m;
    for (uint32_t k = 0u; k < (uint32_t)(sizeof(k_anim_cols) / sizeof(k_anim_cols[0])); k++) {
        void *cur = NULL;
        memcpy(&cur, base + k_anim_cols[k].off, sizeof(void *));
        void *np = ig_grow_array_raw(a, cur, ocap, ncap, k_anim_cols[k].elem_sz);
        if (!np) return false;
        memcpy(base + k_anim_cols[k].off, &np, sizeof(void *));
    }
    for (uint32_t i = ocap; i < ncap; i++) m->generation[i] = 1u;
    m->cap = ncap;
    return true;
}

void ig_anim_init_ctx(ig_ctx_t *ctx) {
    (void)ctx; /* lazy-grown on first animation so static apps pay 0 bytes */
}

typedef struct {
    ig_node_t node;
    float     old_x;
    float     old_y;
} ig_flip_item_t;

typedef struct {
    bool            active;
    bool            pending;
    ig_node_t       parent;
    float           duration_sec;
    ig_ease_t       ease;
    ig_flip_item_t *items;
    uint32_t        count;
    uint32_t        cap;
} ig_flip_batch_t;

typedef struct {
    ig_flip_batch_t *batches;
    uint32_t         count;
    uint32_t         cap;
} ig_flip_pool_t;

static void ig_flip_shutdown(ig_ctx_t *ctx) {
    ig_flip_pool_t *fp = (ig_flip_pool_t *)ctx->flip_pool;
    if (!fp) return;
    for (uint32_t i = 0u; i < fp->count; i++) {
        ig_mem_free(&ctx->alloc, fp->batches[i].items);
    }
    ig_mem_free(&ctx->alloc, fp->batches);
    ig_mem_free(&ctx->alloc, fp);
    ctx->flip_pool = NULL;
}

static ig_flip_batch_t *ig_flip_find_batch(ig_ctx_t *ctx, ig_node_t parent, bool create) {
    ig_flip_pool_t *fp = (ig_flip_pool_t *)ctx->flip_pool;
    if (!fp) {
        if (!create) return NULL;
        fp = (ig_flip_pool_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(ig_flip_pool_t));
        if (!fp) return NULL;
        ctx->flip_pool = fp;
    }
    ig_flip_batch_t *free_slot = NULL;
    for (uint32_t i = 0u; i < fp->count; i++) {
        if (fp->batches[i].active && ig_node_eq(fp->batches[i].parent, parent)) {
            return &fp->batches[i];
        }
        if (!fp->batches[i].active && !free_slot) {
            free_slot = &fp->batches[i];
        }
    }
    if (!create) return NULL;
    if (free_slot) {
        free_slot->active  = true;
        free_slot->pending = false;
        free_slot->parent  = parent;
        free_slot->count   = 0u;
        return free_slot;
    }
    if (fp->count >= fp->cap) {
        uint32_t ncap = fp->cap ? fp->cap * 2u : 4u;
        ig_flip_batch_t *nb = (ig_flip_batch_t *)ig_mem_realloc(
            &ctx->alloc, fp->batches, (size_t)ncap * sizeof(ig_flip_batch_t));
        if (!nb) return NULL;
        memset(nb + fp->cap, 0, (size_t)(ncap - fp->cap) * sizeof(ig_flip_batch_t));
        fp->batches = nb;
        fp->cap     = ncap;
    }
    ig_flip_batch_t *b = &fp->batches[fp->count++];
    b->active  = true;
    b->pending = false;
    b->parent  = parent;
    b->count   = 0u;
    return b;
}

static void ig_anim_free_idx(ig_ctx_t *ctx, uint32_t idx);

static void ig_anim_cancel_node_prop(ig_ctx_t *ctx, ig_node_t node, ig_anim_prop_t prop) {
    if (!ctx || ctx->anims.active_count == 0u || ig_node_is_null(node)) return;
    for (uint32_t i = 0u; i < ctx->anims.count; i++) {
        if (ctx->anims.alive[i] && ctx->anims.prop[i] == prop && ig_node_eq(ctx->anims.node[i], node)) {
            ig_anim_free_idx(ctx, i);
        }
    }
}

static void ig_flip_apply_batch(ig_ctx_t *ctx, ig_flip_batch_t *b) {
    if (!ctx || !b || !b->active) return;
    uint32_t pidx = 0u;
    if (!ctx->calm_motion && b->duration_sec > 0.001f &&
        ig_node_resolve(ctx, b->parent, &pidx)) {
        for (uint32_t i = 0u; i < b->count; i++) {
            uint32_t cidx = 0u;
            if (!ig_node_resolve(ctx, b->items[i].node, &cidx)) continue;
            if (ctx->nodes.parent[cidx] != pidx) continue;
            if (!ctx->nodes.layout_out[cidx].place_valid) continue;
            float dx = b->items[i].old_x - ctx->nodes.layout_out[cidx].rect.x;
            float dy = b->items[i].old_y - ctx->nodes.layout_out[cidx].rect.y;
            bool move_x = fabsf(dx) > 0.5f;
            bool move_y = fabsf(dy) > 0.5f;

            const ig_style_ext_t *ext = ig_node_style_ext_ro(ctx, cidx);
            if (!move_x) ig_anim_cancel_node_prop(ctx, b->items[i].node, IG_ANIM_PROP_TX);
            if (!move_y) ig_anim_cancel_node_prop(ctx, b->items[i].node, IG_ANIM_PROP_TY);
            if (!move_x && !move_y) {
                if (ext && ext->has_transform &&
                    (fabsf(ext->transform.tx) > 1e-4f || fabsf(ext->transform.ty) > 1e-4f)) {
                    ig_affine2d_t tf = ext->transform;
                    tf.tx = 0.0f;
                    tf.ty = 0.0f;
                    ig_node_set_transform(ctx, b->items[i].node, tf);
                    ig_style_ext_t *mext = ig_node_style_ext_mut_if(ctx, cidx);
                    if (mext && fabsf(tf.sx - 1.0f) < 1e-4f && fabsf(tf.sy - 1.0f) < 1e-4f &&
                        fabsf(tf.rot_rad) < 1e-4f) {
                        mext->has_transform = false;
                    }
                }
                continue;
            }

            ig_affine2d_t tf = (ext && ext->has_transform) ? ext->transform : ig_affine_identity();
            tf.tx = move_x ? dx : 0.0f;
            tf.ty = move_y ? dy : 0.0f;
            ig_node_set_transform(ctx, b->items[i].node, tf);
            if (move_x) {
                (void)ig_transition_node(ctx, b->items[i].node, IG_ANIM_PROP_TX,
                                         0.0f, b->duration_sec, b->ease);
            }
            if (move_y) {
                (void)ig_transition_node(ctx, b->items[i].node, IG_ANIM_PROP_TY,
                                         0.0f, b->duration_sec, b->ease);
            }
        }
    }
    b->active  = false;
    b->pending = false;
    b->count   = 0u;
}

void ig_anim_flip_record(ig_ctx_t *ctx, ig_node_t parent) {
    uint32_t pidx = 0u;
    if (!ctx || ctx->calm_motion || ctx->layout_stats.layout_pass_count == 0u) return;
    if (!ig_node_resolve(ctx, parent, &pidx)) return;

    uint32_t cc = ctx->nodes.child_count[pidx];
    if (cc == 0u) return;

    ig_flip_batch_t *b = ig_flip_find_batch(ctx, parent, true);
    if (!b) return;
    ctx->flip_flush    = ig_anim_flip_flush_after_layout;
    ctx->flip_shutdown = ig_flip_shutdown;
    b->count   = 0u;
    b->pending = false;

    if (cc > b->cap) {
        uint32_t ncap = b->cap ? b->cap * 2u : 16u;
        while (ncap < cc) ncap *= 2u;
        ig_flip_item_t *ni = (ig_flip_item_t *)ig_mem_realloc(
            &ctx->alloc, b->items, (size_t)ncap * sizeof(ig_flip_item_t));
        if (!ni) { b->active = false; return; }
        b->items = ni;
        b->cap   = ncap;
    }

    for (uint32_t c = ctx->nodes.first_child[pidx]; c != IG_INVALID_IDX; c = ctx->nodes.next_sib[c]) {
        if (!ctx->nodes.alive[c] || !ctx->nodes.layout_out[c].place_valid) continue;
        const ig_style_ext_t *ext = ig_node_style_ext_ro(ctx, c);
        float cur_tx = (ext && ext->has_transform) ? ext->transform.tx : 0.0f;
        float cur_ty = (ext && ext->has_transform) ? ext->transform.ty : 0.0f;
        ig_flip_item_t *it = &b->items[b->count++];
        it->node  = ig_node_from_idx(ctx, c);
        it->old_x = ctx->nodes.layout_out[c].rect.x + cur_tx;
        it->old_y = ctx->nodes.layout_out[c].rect.y + cur_ty;
    }
    if (b->count == 0u) b->active = false;
}

void ig_anim_flip_play(ig_ctx_t *ctx, ig_node_t parent, float duration_sec, ig_ease_t ease) {
    if (!ctx) return;
    ig_flip_batch_t *b = ig_flip_find_batch(ctx, parent, false);
    if (!b) return;
    if (ctx->calm_motion || !isfinite(duration_sec) || duration_sec <= 0.001f) {
        b->active  = false;
        b->pending = false;
        b->count   = 0u;
        return;
    }
    b->duration_sec = duration_sec;
    b->ease         = ease;

    uint32_t pidx = 0u;
    if (!ig_node_resolve(ctx, parent, &pidx)) {
        b->active = false;
        b->count  = 0u;
        return;
    }
    bool layout_pending = (ctx->nodes.dirty[pidx] & (IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE)) != 0u;
    if (!layout_pending) {
        ig_win_t w = ig_node_window(ctx, parent);
        uint32_t widx = 0u, ridx = 0u;
        if (ig_win_resolve(ctx, w, &widx) && ig_node_resolve(ctx, ctx->wins.root[widx], &ridx)) {
            layout_pending = (ctx->nodes.dirty[ridx] & (IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE)) != 0u;
        }
    }
    if (layout_pending) {
        b->pending = true;
    } else {
        ig_flip_apply_batch(ctx, b);
    }
}

void ig_anim_flip_flush_after_layout(ig_ctx_t *ctx, ig_win_t win) {
    if (!ctx || !ctx->flip_pool) return;
    ig_flip_pool_t *fp = (ig_flip_pool_t *)ctx->flip_pool;
    for (uint32_t i = 0u; i < fp->count; i++) {
        ig_flip_batch_t *b = &fp->batches[i];
        if (!b->active || !b->pending) continue;
        if (!ig_node_is_alive(ctx, b->parent)) {
            b->active  = false;
            b->pending = false;
            b->count   = 0u;
            continue;
        }
        ig_win_t bw = ig_node_window(ctx, b->parent);
        if (ig_win_is_null(bw) || ig_win_eq(bw, win)) {
            ig_flip_apply_batch(ctx, b);
        }
    }
}

void ig_anim_shutdown_ctx(ig_ctx_t *ctx) {
    const ig_alloc_t *a = &ctx->alloc;
    if (ctx->flip_shutdown) ctx->flip_shutdown(ctx);
    ig_anims_soa_t *m = &ctx->anims;
    ig_mem_free(a, m->free_stack);
    char *base = (char *)m;
    for (uint32_t k = 0u; k < (uint32_t)(sizeof(k_anim_cols) / sizeof(k_anim_cols[0])); k++) {
        void *cur = NULL;
        memcpy(&cur, base + k_anim_cols[k].off, sizeof(void *));
        ig_mem_free(a, cur);
    }
}

static void ig_anim_free_idx(ig_ctx_t *ctx, uint32_t idx) {
    ig_anims_soa_t *m = &ctx->anims;
    if (!m->alive[idx]) return;
    m->alive[idx]      = 0u;
    m->generation[idx] = ig_gen_next(m->generation[idx]);
    if (m->active_count > 0u) m->active_count--;
    if (m->free_count >= m->free_cap) {
        uint32_t ncap = m->free_cap ? m->free_cap * 2u : 32u;
        uint32_t *nf = (uint32_t *)ig_mem_realloc(&ctx->alloc, m->free_stack,
                                                   (size_t)ncap * sizeof(uint32_t));
        if (nf) { m->free_stack = nf; m->free_cap = ncap; }
    }
    if (m->free_count < m->free_cap) m->free_stack[m->free_count++] = idx;
}

void ig_anim_cancel_for_node(ig_ctx_t *ctx, ig_node_t node) {
    if (!ctx || ctx->anims.active_count == 0u || ig_node_is_null(node)) return;
    for (uint32_t i = 0; i < ctx->anims.count; i++) {
        if (ctx->anims.alive[i] && ig_node_eq(ctx->anims.node[i], node)) {
            ig_anim_free_idx(ctx, i);
        }
    }
}

void ig_set_calm_motion(ig_ctx_t *ctx, bool enabled) {
    if (ctx) ctx->calm_motion = enabled;
}

bool ig_calm_motion(const ig_ctx_t *ctx) {
    return ctx ? ctx->calm_motion : false;
}

static float ig_read_node_prop(const ig_ctx_t *ctx, ig_node_t node, ig_anim_prop_t prop) {
    uint32_t nidx = 0u;
    if (!ig_node_resolve(ctx, node, &nidx)) return 0.0f;
    if (prop == IG_ANIM_PROP_OPACITY) return ctx->nodes.style_hot[nidx].opacity;
    const ig_style_ext_t *ext = ig_node_style_ext_ro(ctx, nidx);
    ig_affine2d_t tf = ext ? ext->transform : ig_affine_identity();
    switch (prop) {
        case IG_ANIM_PROP_TX:      return tf.tx;
        case IG_ANIM_PROP_TY:      return tf.ty;
        case IG_ANIM_PROP_SX:      return tf.sx;
        case IG_ANIM_PROP_SY:      return tf.sy;
        case IG_ANIM_PROP_ROT_RAD: return tf.rot_rad;
        default:                    return 0.0f;
    }
}

static void ig_write_node_prop(ig_ctx_t *ctx, ig_node_t node, ig_anim_prop_t prop, float v) {
    uint32_t nidx = 0u;
    if (!ig_node_resolve(ctx, node, &nidx)) return;
    if (prop == IG_ANIM_PROP_OPACITY) {
        ig_node_set_opacity(ctx, node, v);
        return;
    }
    const ig_style_ext_t *ext = ig_node_style_ext_ro(ctx, nidx);
    ig_affine2d_t tf = ext ? ext->transform : ig_affine_identity();
    switch (prop) {
        case IG_ANIM_PROP_TX:      tf.tx = v; break;
        case IG_ANIM_PROP_TY:      tf.ty = v; break;
        case IG_ANIM_PROP_SX:      tf.sx = v; break;
        case IG_ANIM_PROP_SY:      tf.sy = v; break;
        case IG_ANIM_PROP_ROT_RAD: tf.rot_rad = v; break;
        default:                    return;
    }
    ig_node_set_transform(ctx, node, tf); /* Paint-only: 0 layout work! */
}

static uint32_t ig_anim_find_or_alloc(ig_ctx_t *ctx, ig_node_t node, ig_sig_t sig,
                                       ig_anim_prop_t prop, bool *reused) {
    ig_anims_soa_t *m = &ctx->anims;
    for (uint32_t i = 0; i < m->count; i++) {
        if (!m->alive[i] || m->prop[i] != prop) continue;
        if (!ig_node_is_null(node) && ig_node_eq(m->node[i], node)) { *reused = true; return i; }
        if (!ig_sig_is_null(sig) && ig_sig_eq(m->sig[i], sig))      { *reused = true; return i; }
    }
    *reused = false;
    uint32_t idx;
    if (m->free_count > 0u) {
        idx = m->free_stack[--m->free_count];
    } else {
        if (!ig_anims_grow(ctx, m->count + 1u)) return IG_INVALID_IDX;
        idx = m->count++;
    }
    m->alive[idx] = 1u;
    m->active_count++;
    return idx;
}

static void ig_sanitize_spring_cfg(ig_spring_cfg_t *c) {
    if (!isfinite(c->mass) || c->mass <= 1e-4f)           c->mass      = 1.0f;
    if (!isfinite(c->stiffness) || c->stiffness <= 1e-4f) c->stiffness = 260.0f;
    if (!isfinite(c->damping) || c->damping <= 1e-4f)     c->damping   = 24.0f;
    if (!isfinite(c->epsilon) || c->epsilon <= 1e-6f)     c->epsilon   = 0.001f;
}

ig_anim_t ig_spring_node(ig_ctx_t *ctx, ig_node_t node, ig_anim_prop_t prop,
                           float target, ig_spring_cfg_t cfg) {
    if (!ctx || !ig_node_is_alive(ctx, node) || !isfinite(target)) return IG_ANIM_NULL;
    if (ctx->calm_motion) {
        ig_write_node_prop(ctx, node, prop, target);
        return IG_ANIM_NULL;
    }
    bool reused = false;
    uint32_t idx = ig_anim_find_or_alloc(ctx, node, IG_SIG_NULL, prop, &reused);
    if (idx == IG_INVALID_IDX) return IG_ANIM_NULL;

    ig_anims_soa_t *m = &ctx->anims;
    m->is_spring[idx]  = 1u;
    m->prop[idx]       = prop;
    m->node[idx]       = node;
    m->sig[idx]        = IG_SIG_NULL;
    if (!reused) {
        float cur = ig_read_node_prop(ctx, node, prop);
        m->val[idx] = isfinite(cur) ? cur : target;
        m->vel[idx] = 0.0f;
    }
    m->target_val[idx] = target;
    m->cfg[idx]        = cfg;
    ig_sanitize_spring_cfg(&m->cfg[idx]);

    ig_anim_t h = { ig_handle_make(idx, m->generation[idx]) };
    return h;
}

ig_anim_t ig_spring_sig_f32(ig_ctx_t *ctx, ig_sig_t sig, float target, ig_spring_cfg_t cfg) {
    if (!ctx || !ig_sig_is_alive(ctx, sig) || !isfinite(target)) return IG_ANIM_NULL;
    if (ctx->calm_motion) {
        ig_sig_set_f32(ctx, sig, target);
        return IG_ANIM_NULL;
    }
    bool reused = false;
    uint32_t idx = ig_anim_find_or_alloc(ctx, IG_NODE_NULL, sig, IG_ANIM_PROP_SIGNAL_F32, &reused);
    if (idx == IG_INVALID_IDX) return IG_ANIM_NULL;

    ig_anims_soa_t *m = &ctx->anims;
    m->is_spring[idx]  = 1u;
    m->prop[idx]       = IG_ANIM_PROP_SIGNAL_F32;
    m->node[idx]       = IG_NODE_NULL;
    m->sig[idx]        = sig;
    if (!reused) {
        ig_untrack_begin(ctx);
        float cur = ig_sig_get_f32(ctx, sig);
        ig_untrack_end(ctx);
        m->val[idx] = isfinite(cur) ? cur : target;
        m->vel[idx] = 0.0f;
    }
    m->target_val[idx] = target;
    m->cfg[idx]        = cfg;
    ig_sanitize_spring_cfg(&m->cfg[idx]);

    ig_anim_t h = { ig_handle_make(idx, m->generation[idx]) };
    return h;
}

ig_anim_t ig_transition_node(ig_ctx_t *ctx, ig_node_t node, ig_anim_prop_t prop,
                               float target, float duration_sec, ig_ease_t ease) {
    if (!ctx || !ig_node_is_alive(ctx, node) || !isfinite(target)) return IG_ANIM_NULL;
    if (ctx->calm_motion || !isfinite(duration_sec) || duration_sec <= 0.001f) {
        ig_write_node_prop(ctx, node, prop, target);
        return IG_ANIM_NULL;
    }
    bool reused = false;
    uint32_t idx = ig_anim_find_or_alloc(ctx, node, IG_SIG_NULL, prop, &reused);
    if (idx == IG_INVALID_IDX) return IG_ANIM_NULL;

    ig_anims_soa_t *m = &ctx->anims;
    m->is_spring[idx]  = 0u;
    m->prop[idx]       = prop;
    m->node[idx]       = node;
    m->sig[idx]        = IG_SIG_NULL;
    m->start_val[idx]  = ig_read_node_prop(ctx, node, prop);
    m->val[idx]        = m->start_val[idx];
    m->target_val[idx] = target;
    m->elapsed[idx]    = 0.0f;
    m->duration[idx]   = duration_sec;
    m->ease[idx]       = ease;

    ig_anim_t h = { ig_handle_make(idx, m->generation[idx]) };
    return h;
}

static void ig_anim_finish_bg(ig_ctx_t *ctx, ig_node_t node,
                              ig_color_tok_t target_tok, ig_bg_kind_t final_kind,
                              ig_rgba_t final_rgba) {
    uint32_t nidx = 0u;
    if (!ig_node_resolve(ctx, node, &nidx)) return;
    ig_tokens_t ltok;
    const ig_tokens_t *tok = ig_node_tokens(ctx, node, &ltok);
    ig_style_hot_t *st = &ctx->nodes.style_hot[nidx];
    st->bg_kind  = (uint8_t)final_kind;
    st->bg_tok   = (uint8_t)target_tok;
    st->bg_color = (target_tok != IG_TOK_NONE)
                 ? ig_tok_color(tok, target_tok)
                 : final_rgba;
    ig_node_mark_dirty(ctx, node, IG_DIRTY_PAINT);
}

ig_anim_t ig_transition_bg_tok(ig_ctx_t *ctx, ig_node_t node,
                               ig_color_tok_t target_tok, ig_bg_kind_t final_kind,
                               ig_rgba_t fallback_rgba, float duration_sec, ig_ease_t ease) {
    uint32_t nidx = 0u;
    if (!ig_node_resolve(ctx, node, &nidx)) return IG_ANIM_NULL;
    if (ctx->calm_motion || !isfinite(duration_sec) || duration_sec <= 0.001f) {
        ig_anim_cancel_node_prop(ctx, node, IG_ANIM_PROP_BG_COLOR);
        ig_anim_finish_bg(ctx, node, target_tok, final_kind, fallback_rgba);
        return IG_ANIM_NULL;
    }
    bool reused = false;
    uint32_t idx = ig_anim_find_or_alloc(ctx, node, IG_SIG_NULL, IG_ANIM_PROP_BG_COLOR, &reused);
    if (idx == IG_INVALID_IDX) return IG_ANIM_NULL;

    ig_tokens_t ltok;
    const ig_tokens_t *tok = ig_node_tokens(ctx, node, &ltok);
    const ig_style_hot_t *st = &ctx->nodes.style_hot[nidx];
    ig_rgba_t start = st->bg_tok != (uint8_t)IG_TOK_NONE
                    ? ig_tok_color(tok, (ig_color_tok_t)st->bg_tok)
                    : st->bg_color;
    ig_rgba_t target_col = (target_tok != IG_TOK_NONE)
                         ? ig_tok_color(tok, target_tok)
                         : fallback_rgba;

    ig_anims_soa_t *m = &ctx->anims;
    uint8_t start_tok = st->bg_tok;
    if (start_tok == (uint8_t)IG_TOK_NONE && reused) {
        start_tok = (m->target_bg_tok[idx] != (uint8_t)IG_TOK_NONE)
                  ? m->target_bg_tok[idx]
                  : m->start_bg_tok[idx];
    }

    m->is_spring[idx]      = 0u;
    m->prop[idx]           = IG_ANIM_PROP_BG_COLOR;
    m->node[idx]           = node;
    m->sig[idx]            = IG_SIG_NULL;
    m->start_rgba[idx]     = start;
    m->target_rgba[idx]    = target_col;
    m->start_bg_tok[idx]   = start_tok;
    m->target_bg_tok[idx]  = (uint8_t)target_tok;
    m->target_bg_kind[idx] = (uint8_t)final_kind;
    m->elapsed[idx]        = 0.0f;
    m->duration[idx]       = duration_sec;
    m->ease[idx]           = ease;

    ig_anim_t h = { ig_handle_make(idx, m->generation[idx]) };
    return h;
}

ig_color_tok_t ig_anim_active_bg_tok(const ig_ctx_t *ctx, ig_node_t node) {
    if (!ctx || ctx->anims.active_count == 0u || ig_node_is_null(node)) return IG_TOK_NONE;
    const ig_anims_soa_t *m = &ctx->anims;
    for (uint32_t i = 0u; i < m->count; i++) {
        if (!m->alive[i] || m->prop[i] != IG_ANIM_PROP_BG_COLOR) continue;
        if (!ig_node_eq(m->node[i], node)) continue;
        if (m->target_bg_tok[i] != (uint8_t)IG_TOK_NONE) {
            return (ig_color_tok_t)m->target_bg_tok[i];
        }
        if (m->target_bg_kind[i] == (uint8_t)IG_BG_NONE &&
            m->start_bg_tok[i] != (uint8_t)IG_TOK_NONE) {
            return (ig_color_tok_t)m->start_bg_tok[i];
        }
        return IG_TOK_NONE;
    }
    return IG_TOK_NONE;
}

ig_anim_t ig_transition_bg_color(ig_ctx_t *ctx, ig_node_t node, ig_rgba_t target,
                                   float duration_sec, ig_ease_t ease) {
    return ig_transition_bg_tok(ctx, node, IG_TOK_NONE, IG_BG_SOLID, target, duration_sec, ease);
}

void ig_node_enter(ig_ctx_t *ctx, ig_node_t node, ig_transition_kind_t trans,
                   uint16_t duration_ms) {
    if (!ctx || trans == IG_TRANS_NONE || !ig_node_is_alive(ctx, node)) return;
    if (ctx->calm_motion || ctx->layout_stats.layout_pass_count == 0u) return;
    float dur = (duration_ms > 0u) ? ((float)duration_ms * 0.001f) : 0.15f;
    if (dur < 0.04f) dur = 0.04f;
    if (dur > 0.60f) dur = 0.60f;
    ig_affine2d_t tf = ig_affine_identity();
    bool has_tf = false;
    switch (trans) {
        case IG_TRANS_FADE_UP:    tf.ty = 8.0f;  has_tf = true; break;
        case IG_TRANS_FADE_DOWN:  tf.ty = -8.0f; has_tf = true; break;
        case IG_TRANS_SLIDE_LEFT: tf.tx = 12.0f; has_tf = true; break;
        case IG_TRANS_SLIDE_RIGHT:tf.tx = -12.0f;has_tf = true; break;
        case IG_TRANS_SCALE_FADE: tf.sx = 0.96f; tf.sy = 0.96f; has_tf = true; break;
        case IG_TRANS_FADE:
        default: break;
    }
    ig_node_set_opacity(ctx, node, 0.0f);
    (void)ig_transition_node(ctx, node, IG_ANIM_PROP_OPACITY, 1.0f, dur, IG_EASE_OUT_CUBIC);
    if (has_tf) {
        ig_node_set_transform(ctx, node, tf);
        if (tf.tx != 0.0f) (void)ig_transition_node(ctx, node, IG_ANIM_PROP_TX, 0.0f, dur, IG_EASE_OUT_CUBIC);
        if (tf.ty != 0.0f) (void)ig_transition_node(ctx, node, IG_ANIM_PROP_TY, 0.0f, dur, IG_EASE_OUT_CUBIC);
        if (tf.sx != 1.0f) (void)ig_transition_node(ctx, node, IG_ANIM_PROP_SX, 1.0f, dur, IG_EASE_OUT_CUBIC);
        if (tf.sy != 1.0f) (void)ig_transition_node(ctx, node, IG_ANIM_PROP_SY, 1.0f, dur, IG_EASE_OUT_CUBIC);
    }
}

void ig_anim_cancel(ig_ctx_t *ctx, ig_anim_t anim) {
    if (!ctx || anim.raw == 0u) return;
    uint32_t idx = ig_handle_idx(anim.raw);
    if (idx >= ctx->anims.count || !ctx->anims.alive[idx]) return;
    if (ctx->anims.generation[idx] != ig_handle_gen(anim.raw)) return;
    ig_anim_free_idx(ctx, idx);
}

bool ig_anim_is_active(const ig_ctx_t *ctx, ig_anim_t anim) {
    if (!ctx || anim.raw == 0u) return false;
    uint32_t idx = ig_handle_idx(anim.raw);
    return idx < ctx->anims.count && ctx->anims.alive[idx] &&
           ctx->anims.generation[idx] == ig_handle_gen(anim.raw);
}

uint32_t ig_anim_active_count(const ig_ctx_t *ctx) {
    return ctx ? ctx->anims.active_count : 0u;
}

bool ig_anim_has_active(const ig_ctx_t *ctx) {
    return ctx != NULL && (ctx->anims.active_count > 0u ||
                           ctx->active_scroll_anims > 0u ||
                           ctx->touch_mom_active);
}

static float ig_eval_ease(ig_ease_t ease, float t) {
    t = ig_clampf(t, 0.0f, 1.0f);
    switch (ease) {
        case IG_EASE_OUT_CUBIC: {
            float u = 1.0f - t;
            return 1.0f - u * u * u;
        }
        case IG_EASE_IN_OUT_CUBIC:
            return t < 0.5f ? (4.0f * t * t * t) : (1.0f - powf(-2.0f * t + 2.0f, 3.0f) * 0.5f);
        case IG_EASE_OUT_EXPO:
            return t >= 1.0f ? 1.0f : (1.0f - powf(2.0f, -10.0f * t));
        case IG_EASE_LINEAR:
        default:
            return t;
    }
}

bool ig_anim_tick(ig_ctx_t *ctx, float dt_sec) {
    if (!ctx) return false;
    if (dt_sec <= 0.0f && !ctx->calm_motion) {
        return ig_anim_has_active(ctx);
    }
    bool scroll_active = ig_scroll_tick_all(ctx, dt_sec);
    bool touch_active  = ig_touch_momentum_tick(ctx, dt_sec);
    if (ctx->anims.active_count == 0u) return scroll_active || touch_active;
    if (dt_sec > 0.1f) dt_sec = 0.1f;

    ig_anims_soa_t *m = &ctx->anims;
    IG_BATCH(ctx) {
        for (uint32_t i = 0; i < m->count; i++) {
            if (!m->alive[i]) continue;
            bool done = false;

            if (ctx->calm_motion) {
                done = true;
                if (m->prop[i] == IG_ANIM_PROP_BG_COLOR) {
                    ig_anim_finish_bg(ctx, m->node[i],
                                      (ig_color_tok_t)m->target_bg_tok[i],
                                      (ig_bg_kind_t)m->target_bg_kind[i],
                                      m->target_rgba[i]);
                } else if (m->prop[i] == IG_ANIM_PROP_SIGNAL_F32) {
                    ig_sig_set_f32(ctx, m->sig[i], m->target_val[i]);
                } else {
                    ig_write_node_prop(ctx, m->node[i], m->prop[i], m->target_val[i]);
                }
            } else if (m->is_spring[i]) {
                /* Sub-stepped semi-implicit Euler at <= 1/240s for rock-solid 144Hz stability */
                float rem = dt_sec;
                const float max_sub = 1.0f / 240.0f;
                ig_spring_cfg_t cfg = m->cfg[i];
                float x = m->val[i];
                float v = m->vel[i];
                float tgt = m->target_val[i];
                while (rem > 1e-6f) {
                    float h = rem > max_sub ? max_sub : rem;
                    float f = -cfg.stiffness * (x - tgt) - cfg.damping * v;
                    v += (f / cfg.mass) * h;
                    x += v * h;
                    if (!isfinite(x) || !isfinite(v)) {
                        x = isfinite(tgt) ? tgt : 0.0f;
                        v = 0.0f;
                        done = true;
                        break;
                    }
                    rem -= h;
                }
                if (done || (fabsf(x - tgt) <= cfg.epsilon && fabsf(v) <= cfg.epsilon)) {
                    x = isfinite(tgt) ? tgt : 0.0f;
                    v = 0.0f;
                    done = true;
                }
                m->val[i] = x;
                m->vel[i] = v;
                if (m->prop[i] == IG_ANIM_PROP_SIGNAL_F32) {
                    ig_sig_set_f32(ctx, m->sig[i], x);
                } else {
                    ig_write_node_prop(ctx, m->node[i], m->prop[i], x);
                }
            } else {
                m->elapsed[i] += dt_sec;
                float t = m->duration[i] > 0.0f ? (m->elapsed[i] / m->duration[i]) : 1.0f;
                if (t >= 1.0f) { t = 1.0f; done = true; }
                float e = ig_eval_ease(m->ease[i], t);
                if (m->prop[i] == IG_ANIM_PROP_BG_COLOR) {
                    if (done) {
                        ig_anim_finish_bg(ctx, m->node[i],
                                          (ig_color_tok_t)m->target_bg_tok[i],
                                          (ig_bg_kind_t)m->target_bg_kind[i],
                                          m->target_rgba[i]);
                    } else {
                        ig_rgba_t c = ig_rgba_mix_premul(m->start_rgba[i], m->target_rgba[i], e);
                        ig_node_set_bg_color(ctx, m->node[i], c);
                    }
                } else {
                    float x = m->start_val[i] + (m->target_val[i] - m->start_val[i]) * e;
                    m->val[i] = x;
                    ig_write_node_prop(ctx, m->node[i], m->prop[i], x);
                }
            }

            if (done) {
                if (m->prop[i] == IG_ANIM_PROP_TX || m->prop[i] == IG_ANIM_PROP_TY ||
                    m->prop[i] == IG_ANIM_PROP_SX || m->prop[i] == IG_ANIM_PROP_SY ||
                    m->prop[i] == IG_ANIM_PROP_ROT_RAD) {
                    uint32_t nidx = 0u;
                    if (ig_node_resolve(ctx, m->node[i], &nidx)) {
                        ig_style_ext_t *ext = ig_node_style_ext_mut_if(ctx, nidx);
                        if (ext && ext->has_transform &&
                            fabsf(ext->transform.tx) < 1e-4f && fabsf(ext->transform.ty) < 1e-4f &&
                            fabsf(ext->transform.sx - 1.0f) < 1e-4f && fabsf(ext->transform.sy - 1.0f) < 1e-4f &&
                            fabsf(ext->transform.rot_rad) < 1e-4f) {
                            ext->has_transform = false;
                        }
                    }
                }
                ig_anim_free_idx(ctx, i);
            }
        }
    }
    return m->active_count > 0u || scroll_active || touch_active;
}
