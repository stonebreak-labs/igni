#ifndef IG_LAYOUT_INTERNAL_H
#define IG_LAYOUT_INTERNAL_H

#include "ig_internal.h"

#include <math.h>
#include <string.h>

static inline bool ig_unit_is_definite(uint8_t u) {
    return u == (uint8_t)IG_LEN_PX || u == (uint8_t)IG_LEN_REM || u == (uint8_t)IG_LEN_PCT;
}

static inline float ig_val_resolve(float val, uint8_t unit, float avail_px, float rem_px, float fallback_px) {
    switch ((ig_len_unit_t)unit) {
        case IG_LEN_PX:   return val;
        case IG_LEN_REM:  return val * rem_px;
        case IG_LEN_PCT:  return avail_px * (val * 0.01f);
        case IG_LEN_GROW: return avail_px;
        default:           return fallback_px;
    }
}

static inline bool ig_len_is_definite(ig_len_t l) {
    ig_len_unit_t u = ig_len_unit(l);
    return u == IG_LEN_PX || u == IG_LEN_REM || u == IG_LEN_PCT;
}

static inline void ig_resolve_pad(const ig_layout_hot_t *li, float avail_w, float avail_h, float rem_px,
                                   float *t, float *r, float *b, float *l) {
    *t = ig_val_resolve(li->pad_t, li->pad_t_u, avail_h, rem_px, 0.0f);
    *r = ig_val_resolve(li->pad_r, li->pad_r_u, avail_w, rem_px, 0.0f);
    *b = ig_val_resolve(li->pad_b, li->pad_b_u, avail_h, rem_px, 0.0f);
    *l = ig_val_resolve(li->pad_l, li->pad_l_u, avail_w, rem_px, 0.0f);
}

static inline void ig_resolve_edges(ig_edges_t e, float avail_w, float avail_h, float rem_px,
                              float *t, float *r, float *b, float *l) {
    *t = ig_len_resolve(e.top,    avail_h, rem_px, 0.0f);
    *r = ig_len_resolve(e.right,  avail_w, rem_px, 0.0f);
    *b = ig_len_resolve(e.bottom, avail_h, rem_px, 0.0f);
    *l = ig_len_resolve(e.left,   avail_w, rem_px, 0.0f);
}

static inline void ig_resolve_margin(const ig_layout_ext_t *lx, float avail_w, float avail_h, float rem_px,
                                      float *t, float *r, float *b, float *l) {
    if (!lx) { *t = 0.0f; *r = 0.0f; *b = 0.0f; *l = 0.0f; return; }
    ig_resolve_edges(lx->margin, avail_w, avail_h, rem_px, t, r, b, l);
}

static inline float ig_clamp_axis(float v, ig_len_t mn, ig_len_t mx, float avail, float rem_px) {
    if (ig_len_is_definite(mn)) {
        float lo = ig_len_resolve(mn, avail, rem_px, 0.0f);
        if (v < lo) v = lo;
    }
    if (ig_len_is_definite(mx)) {
        float hi = ig_len_resolve(mx, avail, rem_px, v);
        if (v > hi) v = hi;
    }
    return v < 0.0f ? 0.0f : v;
}

static inline float ig_clamp_axis_ext(float v, const ig_layout_ext_t *lx, bool is_w, float avail, float rem_px) {
    if (!lx) return v < 0.0f ? 0.0f : v;
    return is_w ? ig_clamp_axis(v, lx->min_w, lx->max_w, avail, rem_px)
                : ig_clamp_axis(v, lx->min_h, lx->max_h, avail, rem_px);
}

/* ==================== Intrinsic Measurement & Recursive Solver ==================== */

static inline bool ig_pos_is_in_flow(uint8_t pos) {
    return pos == (uint8_t)IG_POS_RELATIVE || pos == (uint8_t)IG_POS_STICKY;
}

typedef struct {
    ig_ctx_t *ctx;
    float      rem_px;
    float      win_w;
    float      win_h;
    float      cur_bp_w;
    ig_bp_t   cur_bp;
    uint32_t   visits;
    uint32_t   cache_hits;
    uint32_t  *anchored_list;
    uint32_t   anchored_count;
    uint32_t   anchored_cap;
} ig_solve_env_t;

static inline float ig_env_scope_w(const ig_solve_env_t *env, uint32_t idx) {
    float eff_w = env->cur_bp_w;
    const ig_layout_hot_t *lh = &env->ctx->nodes.layout_hot[idx];
    if ((lh->flags & IG_LH_BP_SCOPE) != 0u) {
        const ig_layout_ext_t *lx = ig_node_layout_ext_ro(env->ctx, idx);
        if (lx && lx->bp_scope_w > 0.0f && lx->bp_scope_w < eff_w) {
            eff_w = lx->bp_scope_w;
        }
    }
    return eff_w;
}

static inline bool ig_env_node_hidden(const ig_solve_env_t *env, uint32_t idx) {
    const ig_layout_hot_t *lh = &env->ctx->nodes.layout_hot[idx];
    if (lh->display == (uint8_t)IG_DISPLAY_NONE) return true;
    if (lh->show_from_bp == 0u && lh->show_until_bp == 0u) return false;
    ig_bp_t eff_bp = env->cur_bp;
    if ((lh->flags & IG_LH_BP_SCOPE) != 0u) {
        float eff_w = ig_env_scope_w(env, idx);
        if (eff_w != env->cur_bp_w) {
            eff_bp = ig_breakpoint(&env->ctx->tokens, eff_w);
        }
    }
    return ig_node_bp_hidden_at(lh, eff_bp);
}

static inline void ig_layout_clear_hidden_rect(ig_ctx_t *ctx, uint32_t idx) {
    ig_nodes_soa_t *n = &ctx->nodes;
    ig_layout_out_t *lo = &n->layout_out[idx];
    if (!lo->place_valid && !lo->measure_valid &&
        lo->rect.x == 0.0f && lo->rect.y == 0.0f &&
        lo->rect.w == 0.0f && lo->rect.h == 0.0f &&
        (n->dirty[idx] & (IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE)) == 0u) {
        return;
    }
    lo->rect.x = 0.0f; lo->rect.y = 0.0f;
    lo->rect.w = 0.0f; lo->rect.h = 0.0f;
    lo->place_valid   = false;
    lo->measure_valid = false;
    n->dirty[idx] &= (uint8_t)~(IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE);
    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        if (n->alive[c]) ig_layout_clear_hidden_rect(ctx, c);
    }
}


typedef struct {
    const ig_ctx_t *ctx;
    float           rem_px;
    float           cur_bp_w;
    ig_bp_t         cur_bp;
} ig_fit_env_t;

static inline bool ig_fit_unit_is_fixed(uint8_t u) {
    return u == (uint8_t)IG_LEN_PX || u == (uint8_t)IG_LEN_REM;
}

static inline bool ig_fit_len_is_fixed(ig_len_t len) {
    return ig_fit_unit_is_fixed((uint8_t)ig_len_unit(len));
}

static inline float ig_fit_scope_w(const ig_fit_env_t *env, uint32_t idx) {
    float eff_w = env->cur_bp_w;
    const ig_layout_hot_t *lh = &env->ctx->nodes.layout_hot[idx];
    if ((lh->flags & IG_LH_BP_SCOPE) != 0u) {
        const ig_layout_ext_t *lx = ig_node_layout_ext_ro(env->ctx, idx);
        if (lx && lx->bp_scope_w > 0.0f && lx->bp_scope_w < eff_w) {
            eff_w = lx->bp_scope_w;
        }
    }
    return eff_w;
}

static inline bool ig_fit_node_hidden(const ig_fit_env_t *env, uint32_t idx) {
    const ig_layout_hot_t *lh = &env->ctx->nodes.layout_hot[idx];
    if (lh->display == (uint8_t)IG_DISPLAY_NONE) return true;
    if (lh->show_from_bp == 0u && lh->show_until_bp == 0u) return false;
    ig_bp_t eff_bp = env->cur_bp;
    if ((lh->flags & IG_LH_BP_SCOPE) != 0u) {
        float eff_w = ig_fit_scope_w(env, idx);
        if (eff_w != env->cur_bp_w) {
            eff_bp = ig_breakpoint(&env->ctx->tokens, eff_w);
        }
    }
    return ig_node_bp_hidden_at(lh, eff_bp);
}

static inline float ig_fit_clamp_axis(float v, const ig_layout_ext_t *lx, bool horiz,
                               float avail, float rem_px, bool shrink) {
    if (!lx) return v;
    ig_len_t mn = horiz ? lx->min_w : lx->min_h;
    ig_len_t mx = horiz ? lx->max_w : lx->max_h;
    if (shrink ? ig_fit_len_is_fixed(mn) : ig_len_is_definite(mn)) {
        float mnv = ig_len_resolve(mn, avail, rem_px, v);
        if (v < mnv) v = mnv;
    }
    if (ig_len_is_definite(mx)) {
        float mxv = ig_len_resolve(mx, avail, rem_px, v);
        if (mxv > 0.0f && v > mxv) v = mxv;
    }
    return v;
}

ig_vec2_t ig_layout_measure_text_node_ex(const ig_ctx_t *ctx, uint32_t idx, float max_w, bool *out_needs_prewrap);
ig_vec2_t ig_measure_node_(ig_solve_env_t *env, uint32_t idx, float avail_w, float avail_h);
void      ig_layout_node_(ig_solve_env_t *env, uint32_t idx, float x, float y, float w, float h, ig_rect_t clip);
void      ig_shift_subtree_(ig_ctx_t *ctx, uint32_t idx, float dx, float dy, ig_rect_t parent_clip);

#endif /* IG_LAYOUT_INTERNAL_H */
