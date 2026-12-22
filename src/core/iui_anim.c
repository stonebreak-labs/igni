#include "iui_internal.h"

#include <math.h>
#include <string.h>

#define IUI_ANIM_GROW(alloc, ptr, old_cap, new_cap, type) \
    do { \
        type *_np = (type *)iui_mem_realloc((alloc), (ptr), (size_t)(new_cap) * sizeof(type)); \
        if (!_np) return false; \
        if ((new_cap) > (old_cap)) { \
            memset(_np + (old_cap), 0, (size_t)((new_cap) - (old_cap)) * sizeof(type)); \
        } \
        (ptr) = _np; \
    } while (0)

static bool iui_anims_grow(iui_ctx_t *ctx, uint32_t min_cap) {
    iui_anims_soa_t *m = &ctx->anims;
    if (min_cap <= m->cap) return true;
    uint32_t ncap = m->cap ? m->cap * 2u : 32u;
    while (ncap < min_cap) ncap *= 2u;
    const iui_alloc_t *a = &ctx->alloc;
    uint32_t ocap = m->cap;
    IUI_ANIM_GROW(a, m->alive,       ocap, ncap, uint8_t);
    IUI_ANIM_GROW(a, m->generation,  ocap, ncap, uint16_t);
    IUI_ANIM_GROW(a, m->is_spring,   ocap, ncap, uint8_t);
    IUI_ANIM_GROW(a, m->prop,        ocap, ncap, iui_anim_prop_t);
    IUI_ANIM_GROW(a, m->node,        ocap, ncap, iui_node_t);
    IUI_ANIM_GROW(a, m->sig,         ocap, ncap, iui_sig_t);
    IUI_ANIM_GROW(a, m->val,         ocap, ncap, float);
    IUI_ANIM_GROW(a, m->vel,         ocap, ncap, float);
    IUI_ANIM_GROW(a, m->start_val,   ocap, ncap, float);
    IUI_ANIM_GROW(a, m->target_val,  ocap, ncap, float);
    IUI_ANIM_GROW(a, m->start_rgba,  ocap, ncap, iui_rgba_t);
    IUI_ANIM_GROW(a, m->target_rgba, ocap, ncap, iui_rgba_t);
    IUI_ANIM_GROW(a, m->elapsed,     ocap, ncap, float);
    IUI_ANIM_GROW(a, m->duration,    ocap, ncap, float);
    IUI_ANIM_GROW(a, m->ease,        ocap, ncap, iui_ease_t);
    IUI_ANIM_GROW(a, m->cfg,         ocap, ncap, iui_spring_cfg_t);
    for (uint32_t i = ocap; i < ncap; i++) m->generation[i] = 1u;
    m->cap = ncap;
    return true;
}

void iui_anim_init_ctx(iui_ctx_t *ctx) {
    iui_anims_grow(ctx, 32u);
}

void iui_anim_shutdown_ctx(iui_ctx_t *ctx) {
    const iui_alloc_t *a = &ctx->alloc;
    iui_mem_free(a, ctx->anims.free_stack);
    iui_mem_free(a, ctx->anims.alive);
    iui_mem_free(a, ctx->anims.generation);
    iui_mem_free(a, ctx->anims.is_spring);
    iui_mem_free(a, ctx->anims.prop);
    iui_mem_free(a, ctx->anims.node);
    iui_mem_free(a, ctx->anims.sig);
    iui_mem_free(a, ctx->anims.val);
    iui_mem_free(a, ctx->anims.vel);
    iui_mem_free(a, ctx->anims.start_val);
    iui_mem_free(a, ctx->anims.target_val);
    iui_mem_free(a, ctx->anims.start_rgba);
    iui_mem_free(a, ctx->anims.target_rgba);
    iui_mem_free(a, ctx->anims.elapsed);
    iui_mem_free(a, ctx->anims.duration);
    iui_mem_free(a, ctx->anims.ease);
    iui_mem_free(a, ctx->anims.cfg);
}

static void iui_anim_free_idx(iui_ctx_t *ctx, uint32_t idx) {
    iui_anims_soa_t *m = &ctx->anims;
    if (!m->alive[idx]) return;
    m->alive[idx]      = 0u;
    m->generation[idx] = iui_gen_next(m->generation[idx]);
    if (m->active_count > 0u) m->active_count--;
    if (m->free_count >= m->free_cap) {
        uint32_t ncap = m->free_cap ? m->free_cap * 2u : 32u;
        uint32_t *nf = (uint32_t *)iui_mem_realloc(&ctx->alloc, m->free_stack,
                                                   (size_t)ncap * sizeof(uint32_t));
        if (nf) { m->free_stack = nf; m->free_cap = ncap; }
    }
    if (m->free_count < m->free_cap) m->free_stack[m->free_count++] = idx;
}

void iui_anim_cancel_for_node(iui_ctx_t *ctx, iui_node_t node) {
    if (!ctx || ctx->anims.active_count == 0u || iui_node_is_null(node)) return;
    for (uint32_t i = 0; i < ctx->anims.count; i++) {
        if (ctx->anims.alive[i] && iui_node_eq(ctx->anims.node[i], node)) {
            iui_anim_free_idx(ctx, i);
        }
    }
}

void iui_set_calm_motion(iui_ctx_t *ctx, bool enabled) {
    if (ctx) ctx->calm_motion = enabled;
}

bool iui_calm_motion(const iui_ctx_t *ctx) {
    return ctx ? ctx->calm_motion : false;
}

static float iui_read_node_prop(const iui_ctx_t *ctx, iui_node_t node, iui_anim_prop_t prop) {
    uint32_t nidx = 0u;
    if (!iui_node_resolve(ctx, node, &nidx)) return 0.0f;
    if (prop == IUI_ANIM_PROP_OPACITY) return ctx->nodes.style_hot[nidx].opacity;
    const iui_style_ext_t *ext = iui_node_style_ext_ro(ctx, nidx);
    iui_affine2d_t tf = ext ? ext->transform : iui_affine_identity();
    switch (prop) {
        case IUI_ANIM_PROP_TX:      return tf.tx;
        case IUI_ANIM_PROP_TY:      return tf.ty;
        case IUI_ANIM_PROP_SX:      return tf.sx;
        case IUI_ANIM_PROP_SY:      return tf.sy;
        case IUI_ANIM_PROP_ROT_RAD: return tf.rot_rad;
        default:                    return 0.0f;
    }
}

static void iui_write_node_prop(iui_ctx_t *ctx, iui_node_t node, iui_anim_prop_t prop, float v) {
    uint32_t nidx = 0u;
    if (!iui_node_resolve(ctx, node, &nidx)) return;
    if (prop == IUI_ANIM_PROP_OPACITY) {
        iui_node_set_opacity(ctx, node, v);
        return;
    }
    const iui_style_ext_t *ext = iui_node_style_ext_ro(ctx, nidx);
    iui_affine2d_t tf = ext ? ext->transform : iui_affine_identity();
    switch (prop) {
        case IUI_ANIM_PROP_TX:      tf.tx = v; break;
        case IUI_ANIM_PROP_TY:      tf.ty = v; break;
        case IUI_ANIM_PROP_SX:      tf.sx = v; break;
        case IUI_ANIM_PROP_SY:      tf.sy = v; break;
        case IUI_ANIM_PROP_ROT_RAD: tf.rot_rad = v; break;
        default:                    return;
    }
    iui_node_set_transform(ctx, node, tf); /* Paint-only: 0 layout work! */
}

static uint32_t iui_anim_find_or_alloc(iui_ctx_t *ctx, iui_node_t node, iui_sig_t sig,
                                       iui_anim_prop_t prop, bool *reused) {
    iui_anims_soa_t *m = &ctx->anims;
    for (uint32_t i = 0; i < m->count; i++) {
        if (!m->alive[i] || m->prop[i] != prop) continue;
        if (!iui_node_is_null(node) && iui_node_eq(m->node[i], node)) { *reused = true; return i; }
        if (!iui_sig_is_null(sig) && iui_sig_eq(m->sig[i], sig))      { *reused = true; return i; }
    }
    *reused = false;
    uint32_t idx;
    if (m->free_count > 0u) {
        idx = m->free_stack[--m->free_count];
    } else {
        if (!iui_anims_grow(ctx, m->count + 1u)) return IUI_INVALID_IDX;
        idx = m->count++;
    }
    m->alive[idx] = 1u;
    m->active_count++;
    return idx;
}

static void iui_sanitize_spring_cfg(iui_spring_cfg_t *c) {
    if (!isfinite(c->mass) || c->mass <= 1e-4f)           c->mass      = 1.0f;
    if (!isfinite(c->stiffness) || c->stiffness <= 1e-4f) c->stiffness = 260.0f;
    if (!isfinite(c->damping) || c->damping <= 1e-4f)     c->damping   = 24.0f;
    if (!isfinite(c->epsilon) || c->epsilon <= 1e-6f)     c->epsilon   = 0.001f;
}

iui_anim_t iui_spring_node(iui_ctx_t *ctx, iui_node_t node, iui_anim_prop_t prop,
                           float target, iui_spring_cfg_t cfg) {
    if (!ctx || !iui_node_is_alive(ctx, node) || !isfinite(target)) return IUI_ANIM_NULL;
    if (ctx->calm_motion) {
        iui_write_node_prop(ctx, node, prop, target);
        return IUI_ANIM_NULL;
    }
    bool reused = false;
    uint32_t idx = iui_anim_find_or_alloc(ctx, node, IUI_SIG_NULL, prop, &reused);
    if (idx == IUI_INVALID_IDX) return IUI_ANIM_NULL;

    iui_anims_soa_t *m = &ctx->anims;
    m->is_spring[idx]  = 1u;
    m->prop[idx]       = prop;
    m->node[idx]       = node;
    m->sig[idx]        = IUI_SIG_NULL;
    if (!reused) {
        float cur = iui_read_node_prop(ctx, node, prop);
        m->val[idx] = isfinite(cur) ? cur : target;
        m->vel[idx] = 0.0f;
    }
    m->target_val[idx] = target;
    m->cfg[idx]        = cfg;
    iui_sanitize_spring_cfg(&m->cfg[idx]);

    iui_anim_t h = { iui_handle_make(idx, m->generation[idx]) };
    return h;
}

iui_anim_t iui_spring_sig_f32(iui_ctx_t *ctx, iui_sig_t sig, float target, iui_spring_cfg_t cfg) {
    if (!ctx || !iui_sig_is_alive(ctx, sig) || !isfinite(target)) return IUI_ANIM_NULL;
    if (ctx->calm_motion) {
        iui_sig_set_f32(ctx, sig, target);
        return IUI_ANIM_NULL;
    }
    bool reused = false;
    uint32_t idx = iui_anim_find_or_alloc(ctx, IUI_NODE_NULL, sig, IUI_ANIM_PROP_SIGNAL_F32, &reused);
    if (idx == IUI_INVALID_IDX) return IUI_ANIM_NULL;

    iui_anims_soa_t *m = &ctx->anims;
    m->is_spring[idx]  = 1u;
    m->prop[idx]       = IUI_ANIM_PROP_SIGNAL_F32;
    m->node[idx]       = IUI_NODE_NULL;
    m->sig[idx]        = sig;
    if (!reused) {
        iui_untrack_begin(ctx);
        float cur = iui_sig_get_f32(ctx, sig);
        iui_untrack_end(ctx);
        m->val[idx] = isfinite(cur) ? cur : target;
        m->vel[idx] = 0.0f;
    }
    m->target_val[idx] = target;
    m->cfg[idx]        = cfg;
    iui_sanitize_spring_cfg(&m->cfg[idx]);

    iui_anim_t h = { iui_handle_make(idx, m->generation[idx]) };
    return h;
}

iui_anim_t iui_transition_node(iui_ctx_t *ctx, iui_node_t node, iui_anim_prop_t prop,
                               float target, float duration_sec, iui_ease_t ease) {
    if (!ctx || !iui_node_is_alive(ctx, node) || !isfinite(target)) return IUI_ANIM_NULL;
    if (ctx->calm_motion || !isfinite(duration_sec) || duration_sec <= 0.001f) {
        iui_write_node_prop(ctx, node, prop, target);
        return IUI_ANIM_NULL;
    }
    bool reused = false;
    uint32_t idx = iui_anim_find_or_alloc(ctx, node, IUI_SIG_NULL, prop, &reused);
    if (idx == IUI_INVALID_IDX) return IUI_ANIM_NULL;

    iui_anims_soa_t *m = &ctx->anims;
    m->is_spring[idx]  = 0u;
    m->prop[idx]       = prop;
    m->node[idx]       = node;
    m->sig[idx]        = IUI_SIG_NULL;
    m->start_val[idx]  = iui_read_node_prop(ctx, node, prop);
    m->val[idx]        = m->start_val[idx];
    m->target_val[idx] = target;
    m->elapsed[idx]    = 0.0f;
    m->duration[idx]   = duration_sec;
    m->ease[idx]       = ease;

    iui_anim_t h = { iui_handle_make(idx, m->generation[idx]) };
    return h;
}

iui_anim_t iui_transition_bg_color(iui_ctx_t *ctx, iui_node_t node, iui_rgba_t target,
                                   float duration_sec, iui_ease_t ease) {
    uint32_t nidx = 0u;
    if (!iui_node_resolve(ctx, node, &nidx)) return IUI_ANIM_NULL;
    if (ctx->calm_motion || duration_sec <= 0.001f) {
        iui_node_set_bg_color(ctx, node, target);
        return IUI_ANIM_NULL;
    }
    bool reused = false;
    uint32_t idx = iui_anim_find_or_alloc(ctx, node, IUI_SIG_NULL, IUI_ANIM_PROP_BG_COLOR, &reused);
    if (idx == IUI_INVALID_IDX) return IUI_ANIM_NULL;

    iui_rgba_t start = ctx->nodes.style_hot[nidx].bg_tok != (uint8_t)IUI_TOK_NONE
                     ? iui_tok_color(&ctx->tokens, (iui_color_tok_t)ctx->nodes.style_hot[nidx].bg_tok)
                     : ctx->nodes.style_hot[nidx].bg_color;

    iui_anims_soa_t *m = &ctx->anims;
    m->is_spring[idx]   = 0u;
    m->prop[idx]        = IUI_ANIM_PROP_BG_COLOR;
    m->node[idx]        = node;
    m->sig[idx]         = IUI_SIG_NULL;
    m->start_rgba[idx]  = start;
    m->target_rgba[idx] = target;
    m->elapsed[idx]     = 0.0f;
    m->duration[idx]    = duration_sec;
    m->ease[idx]        = ease;

    iui_anim_t h = { iui_handle_make(idx, m->generation[idx]) };
    return h;
}

void iui_anim_cancel(iui_ctx_t *ctx, iui_anim_t anim) {
    if (!ctx || anim.raw == 0u) return;
    uint32_t idx = iui_handle_idx(anim.raw);
    if (idx >= ctx->anims.count || !ctx->anims.alive[idx]) return;
    if (ctx->anims.generation[idx] != iui_handle_gen(anim.raw)) return;
    iui_anim_free_idx(ctx, idx);
}

bool iui_anim_is_active(const iui_ctx_t *ctx, iui_anim_t anim) {
    if (!ctx || anim.raw == 0u) return false;
    uint32_t idx = iui_handle_idx(anim.raw);
    return idx < ctx->anims.count && ctx->anims.alive[idx] &&
           ctx->anims.generation[idx] == iui_handle_gen(anim.raw);
}

uint32_t iui_anim_active_count(const iui_ctx_t *ctx) {
    return ctx ? ctx->anims.active_count : 0u;
}

static float iui_eval_ease(iui_ease_t ease, float t) {
    t = iui_clampf(t, 0.0f, 1.0f);
    switch (ease) {
        case IUI_EASE_OUT_CUBIC: {
            float u = 1.0f - t;
            return 1.0f - u * u * u;
        }
        case IUI_EASE_IN_OUT_CUBIC:
            return t < 0.5f ? (4.0f * t * t * t) : (1.0f - powf(-2.0f * t + 2.0f, 3.0f) * 0.5f);
        case IUI_EASE_OUT_EXPO:
            return t >= 1.0f ? 1.0f : (1.0f - powf(2.0f, -10.0f * t));
        case IUI_EASE_LINEAR:
        default:
            return t;
    }
}

bool iui_anim_tick(iui_ctx_t *ctx, float dt_sec) {
    if (!ctx) return false;
    bool scroll_active = iui_scroll_tick_all(ctx, dt_sec);
    bool touch_active  = iui_touch_momentum_tick(ctx, dt_sec);
    if (ctx->anims.active_count == 0u) return scroll_active || touch_active;
    if (dt_sec <= 0.0f) return true;
    if (dt_sec > 0.1f) dt_sec = 0.1f;

    iui_anims_soa_t *m = &ctx->anims;
    IUI_BATCH(ctx) {
        for (uint32_t i = 0; i < m->count; i++) {
            if (!m->alive[i]) continue;
            bool done = false;

            if (ctx->calm_motion) {
                done = true;
                if (m->prop[i] == IUI_ANIM_PROP_BG_COLOR) {
                    iui_node_set_bg_color(ctx, m->node[i], m->target_rgba[i]);
                } else if (m->prop[i] == IUI_ANIM_PROP_SIGNAL_F32) {
                    iui_sig_set_f32(ctx, m->sig[i], m->target_val[i]);
                } else {
                    iui_write_node_prop(ctx, m->node[i], m->prop[i], m->target_val[i]);
                }
            } else if (m->is_spring[i]) {
                /* Sub-stepped semi-implicit Euler at <= 1/240s for rock-solid 144Hz stability */
                float rem = dt_sec;
                const float max_sub = 1.0f / 240.0f;
                iui_spring_cfg_t cfg = m->cfg[i];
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
                if (m->prop[i] == IUI_ANIM_PROP_SIGNAL_F32) {
                    iui_sig_set_f32(ctx, m->sig[i], x);
                } else {
                    iui_write_node_prop(ctx, m->node[i], m->prop[i], x);
                }
            } else {
                m->elapsed[i] += dt_sec;
                float t = m->duration[i] > 0.0f ? (m->elapsed[i] / m->duration[i]) : 1.0f;
                if (t >= 1.0f) { t = 1.0f; done = true; }
                float e = iui_eval_ease(m->ease[i], t);
                if (m->prop[i] == IUI_ANIM_PROP_BG_COLOR) {
                    iui_rgba_t c = iui_rgba_mix(m->start_rgba[i], m->target_rgba[i], e);
                    iui_node_set_bg_color(ctx, m->node[i], c);
                } else {
                    float x = m->start_val[i] + (m->target_val[i] - m->start_val[i]) * e;
                    m->val[i] = x;
                    iui_write_node_prop(ctx, m->node[i], m->prop[i], x);
                }
            }

            if (done) iui_anim_free_idx(ctx, i);
        }
    }
    return m->active_count > 0u || scroll_active || touch_active;
}
