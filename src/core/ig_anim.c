#include "ig_internal.h"

#include <math.h>
#include <string.h>

#define IG_ANIM_GROW(alloc, ptr, old_cap, new_cap, type) \
    do { \
        type *_np = (type *)ig_mem_realloc((alloc), (ptr), (size_t)(new_cap) * sizeof(type)); \
        if (!_np) return false; \
        if ((new_cap) > (old_cap)) { \
            memset(_np + (old_cap), 0, (size_t)((new_cap) - (old_cap)) * sizeof(type)); \
        } \
        (ptr) = _np; \
    } while (0)

static bool ig_anims_grow(ig_ctx_t *ctx, uint32_t min_cap) {
    ig_anims_soa_t *m = &ctx->anims;
    if (min_cap <= m->cap) return true;
    uint32_t ncap = m->cap ? m->cap * 2u : 32u;
    while (ncap < min_cap) ncap *= 2u;
    const ig_alloc_t *a = &ctx->alloc;
    uint32_t ocap = m->cap;
    IG_ANIM_GROW(a, m->alive,       ocap, ncap, uint8_t);
    IG_ANIM_GROW(a, m->generation,  ocap, ncap, uint16_t);
    IG_ANIM_GROW(a, m->is_spring,   ocap, ncap, uint8_t);
    IG_ANIM_GROW(a, m->prop,        ocap, ncap, ig_anim_prop_t);
    IG_ANIM_GROW(a, m->node,        ocap, ncap, ig_node_t);
    IG_ANIM_GROW(a, m->sig,         ocap, ncap, ig_sig_t);
    IG_ANIM_GROW(a, m->val,         ocap, ncap, float);
    IG_ANIM_GROW(a, m->vel,         ocap, ncap, float);
    IG_ANIM_GROW(a, m->start_val,   ocap, ncap, float);
    IG_ANIM_GROW(a, m->target_val,  ocap, ncap, float);
    IG_ANIM_GROW(a, m->start_rgba,  ocap, ncap, ig_rgba_t);
    IG_ANIM_GROW(a, m->target_rgba, ocap, ncap, ig_rgba_t);
    IG_ANIM_GROW(a, m->elapsed,     ocap, ncap, float);
    IG_ANIM_GROW(a, m->duration,    ocap, ncap, float);
    IG_ANIM_GROW(a, m->ease,        ocap, ncap, ig_ease_t);
    IG_ANIM_GROW(a, m->cfg,         ocap, ncap, ig_spring_cfg_t);
    for (uint32_t i = ocap; i < ncap; i++) m->generation[i] = 1u;
    m->cap = ncap;
    return true;
}

void ig_anim_init_ctx(ig_ctx_t *ctx) {
    ig_anims_grow(ctx, 32u);
}

void ig_anim_shutdown_ctx(ig_ctx_t *ctx) {
    const ig_alloc_t *a = &ctx->alloc;
    ig_mem_free(a, ctx->anims.free_stack);
    ig_mem_free(a, ctx->anims.alive);
    ig_mem_free(a, ctx->anims.generation);
    ig_mem_free(a, ctx->anims.is_spring);
    ig_mem_free(a, ctx->anims.prop);
    ig_mem_free(a, ctx->anims.node);
    ig_mem_free(a, ctx->anims.sig);
    ig_mem_free(a, ctx->anims.val);
    ig_mem_free(a, ctx->anims.vel);
    ig_mem_free(a, ctx->anims.start_val);
    ig_mem_free(a, ctx->anims.target_val);
    ig_mem_free(a, ctx->anims.start_rgba);
    ig_mem_free(a, ctx->anims.target_rgba);
    ig_mem_free(a, ctx->anims.elapsed);
    ig_mem_free(a, ctx->anims.duration);
    ig_mem_free(a, ctx->anims.ease);
    ig_mem_free(a, ctx->anims.cfg);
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

ig_anim_t ig_transition_bg_color(ig_ctx_t *ctx, ig_node_t node, ig_rgba_t target,
                                   float duration_sec, ig_ease_t ease) {
    uint32_t nidx = 0u;
    if (!ig_node_resolve(ctx, node, &nidx)) return IG_ANIM_NULL;
    if (ctx->calm_motion || duration_sec <= 0.001f) {
        ig_node_set_bg_color(ctx, node, target);
        return IG_ANIM_NULL;
    }
    bool reused = false;
    uint32_t idx = ig_anim_find_or_alloc(ctx, node, IG_SIG_NULL, IG_ANIM_PROP_BG_COLOR, &reused);
    if (idx == IG_INVALID_IDX) return IG_ANIM_NULL;

    ig_rgba_t start = ctx->nodes.style_hot[nidx].bg_tok != (uint8_t)IG_TOK_NONE
                     ? ig_tok_color(&ctx->tokens, (ig_color_tok_t)ctx->nodes.style_hot[nidx].bg_tok)
                     : ctx->nodes.style_hot[nidx].bg_color;

    ig_anims_soa_t *m = &ctx->anims;
    m->is_spring[idx]   = 0u;
    m->prop[idx]        = IG_ANIM_PROP_BG_COLOR;
    m->node[idx]        = node;
    m->sig[idx]         = IG_SIG_NULL;
    m->start_rgba[idx]  = start;
    m->target_rgba[idx] = target;
    m->elapsed[idx]     = 0.0f;
    m->duration[idx]    = duration_sec;
    m->ease[idx]        = ease;

    ig_anim_t h = { ig_handle_make(idx, m->generation[idx]) };
    return h;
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
    bool scroll_active = ig_scroll_tick_all(ctx, dt_sec);
    bool touch_active  = ig_touch_momentum_tick(ctx, dt_sec);
    if (ctx->anims.active_count == 0u) return scroll_active || touch_active;
    if (dt_sec <= 0.0f) return true;
    if (dt_sec > 0.1f) dt_sec = 0.1f;

    ig_anims_soa_t *m = &ctx->anims;
    IG_BATCH(ctx) {
        for (uint32_t i = 0; i < m->count; i++) {
            if (!m->alive[i]) continue;
            bool done = false;

            if (ctx->calm_motion) {
                done = true;
                if (m->prop[i] == IG_ANIM_PROP_BG_COLOR) {
                    ig_node_set_bg_color(ctx, m->node[i], m->target_rgba[i]);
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
                    ig_rgba_t c = ig_rgba_mix(m->start_rgba[i], m->target_rgba[i], e);
                    ig_node_set_bg_color(ctx, m->node[i], c);
                } else {
                    float x = m->start_val[i] + (m->target_val[i] - m->start_val[i]) * e;
                    m->val[i] = x;
                    ig_write_node_prop(ctx, m->node[i], m->prop[i], x);
                }
            }

            if (done) ig_anim_free_idx(ctx, i);
        }
    }
    return m->active_count > 0u || scroll_active || touch_active;
}
