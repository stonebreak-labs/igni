#include "iui_internal.h"

#include <math.h>
#include <string.h>

/* ==================== Fallback Pure-C11 Text Measurer ==================== */

static float iui_weight_width_scale(uint8_t weight, bool monospace) {
    if (monospace || weight == 0u) return 1.0f;
    if (weight == 1u) return 1.03f; /* Medium 500 (H3) */
    if (weight == 2u) return 1.06f; /* SemiBold 600 (H2) */
    return 1.09f;                   /* Bold 700 (H1 / Display) */
}

static iui_vec2_t iui_default_measure_text(const char *text, size_t len, float font_px,
                                           bool monospace, uint8_t weight, bool wrap,
                                           float max_w, void *ud) {
    (void)ud;
    float fpx = font_px > 1.0f ? font_px : 14.0f;
    float line_h = ceilf(fpx * 1.38f);
    if (!text || len == 0u) {
        iui_vec2_t z = { 0.0f, line_h };
        return z;
    }
    float adv = fpx * (monospace ? 0.60f : 0.56f) * iui_weight_width_scale(weight, monospace);
    float cur_w = 0.0f;
    float max_line_w = 0.0f;
    uint32_t pending_spaces = 0u;
    uint32_t lines = 1u;

    size_t i = 0u;
    while (i < len) {
        if (text[i] == '\n') {
            if (cur_w > max_line_w) max_line_w = cur_w;
            cur_w = 0.0f;
            pending_spaces = 0u;
            lines++;
            i++;
            continue;
        }
        if (wrap && max_w > adv * 2.0f) {
            if (text[i] == ' ') {
                if (cur_w > 0.0f) pending_spaces++;
                i++;
                continue;
            }
            /* Measure next word */
            size_t ws = i;
            while (i < len && text[i] != ' ' && text[i] != '\n') i++;
            size_t wlen = i - ws;
            float ww = (float)wlen * adv;
            float need = cur_w + (float)pending_spaces * adv + ww;
            if (cur_w > 0.0f && need > max_w + 0.25f) {
                if (cur_w > max_line_w) max_line_w = cur_w;
                cur_w = ww;
                lines++;
            } else {
                cur_w = need;
            }
            pending_spaces = 0u;
        } else {
            if (((uint8_t)text[i] & 0xC0u) != 0x80u) cur_w += adv;
            i++;
        }
    }
    if (cur_w > max_line_w) max_line_w = cur_w;
    iui_vec2_t out = { ceilf(max_line_w), (float)lines * line_h };
    return out;
}

static uint8_t iui_type_role_weight(iui_type_role_t role) {
    switch (role) {
        case IUI_TYPE_DISPLAY:
        case IUI_TYPE_H1:      return 3u; /* Bold 700 */
        case IUI_TYPE_H2:      return 2u; /* SemiBold 600 */
        case IUI_TYPE_H3:      return 1u; /* Medium 500 */
        default:               return 0u; /* Regular 400 */
    }
}

static const iui_text_span_t *iui_layout_span_at(const iui_text_span_t *spans, uint32_t span_count,
                                                 uint32_t pos, uint32_t limit, uint32_t *out_end) {
    uint32_t next_start = limit;
    for (uint32_t si = 0u; si < span_count; si++) {
        uint32_t s0 = spans[si].start;
        uint32_t s1 = s0 + spans[si].len;
        if (s1 <= s0) continue;
        if (pos >= s0 && pos < s1) {
            *out_end = (s1 < limit) ? s1 : limit;
            return &spans[si];
        }
        if (s0 > pos && s0 < next_start) next_start = s0;
    }
    *out_end = next_start;
    return NULL;
}

static float iui_layout_measure_run_exact(const iui_ctx_t *ctx, const char *s, size_t len,
                                          float fpx, bool mono, uint8_t wt) {
    if (!s || len == 0u) return 0.0f;
    if (wt == 0u || mono) {
        return iui_measure_advance_px(ctx, s, len, fpx, mono);
    }
    if (ctx && ctx->measure_text_w) {
        float w = ctx->measure_text_w(s, len, fpx, mono, wt, false, 1e6f, ctx->measure_text_ud).x;
        return w > 1.0f ? (w - 1.0f) : w;
    }
    return iui_measure_advance_px(ctx, s, len, fpx, mono) * iui_weight_width_scale(wt, mono);
}

static float iui_layout_measure_spanned_range(const iui_ctx_t *ctx, const char *txt,
                                              const iui_text_span_t *spans, uint32_t span_count,
                                              float fpx, bool base_mono, uint8_t base_wt,
                                              uint32_t r0, uint32_t r1) {
    float total = 0.0f;
    uint32_t p = r0;
    while (p < r1) {
        uint32_t run_end = r1;
        const iui_text_span_t *sp = iui_layout_span_at(spans, span_count, p, r1, &run_end);
        bool rmono = base_mono || (sp != NULL && sp->monospace);
        uint8_t rwt = (sp != NULL && sp->bold) ? 3u : base_wt;
        float rfpx = iui_span_font_px(sp, fpx, base_mono);
        iui_span_pill_insets_t ins = iui_span_pill_insets(sp, p, run_end, rfpx);
        total += ins.left_outer + ins.left_inner
               + iui_layout_measure_run_exact(ctx, txt + p, (size_t)(run_end - p), rfpx, rmono, rwt)
               + ins.right_inner + ins.right_outer;
        p = run_end;
    }
    return total;
}

iui_vec2_t iui_layout_measure_text_node(const iui_ctx_t *ctx, uint32_t idx, float max_w) {
    const iui_node_content_t *c = iui_node_content_ro(ctx, idx);
    iui_type_role_t role = c ? c->type_role : IUI_TYPE_BODY;
    bool wrap = c ? c->wrap : false;
    bool mono = c ? (c->monospace || iui_type_role_is_mono(role)) : false;
    const char *txt = (c && c->text) ? c->text : "";
    uint32_t len = c ? c->text_len : 0u;
    float fpx = iui_tok_font_px(&ctx->tokens, role);
    uint8_t wt = iui_type_role_weight(role);

    /* Spanned text (e.g. IUI_PROSE with inline monospace code chips): match Vulkan/WASM/Event
     * line-by-line spanned word wrapping 1:1 so wrapped height & hitboxes never diverge. */
    if (c && c->spans && c->span_count > 0u && len > 0u) {
        float line_h = ceilf(fpx * 1.38f);
        float max_line_w = 0.0f;
        uint32_t lines = 0u;
        uint32_t pos = 0u;
        while (pos < len) {
            if (txt[pos] == '\n') {
                lines++;
                pos++;
                continue;
            }
            float line_w = 0.0f;
            if (!wrap) {
                uint32_t ls = pos;
                while (pos < len && txt[pos] != '\n') pos++;
                uint32_t le = pos;
                if (le > ls && txt[le - 1u] == '\r') le--;
                line_w = iui_layout_measure_spanned_range(ctx, txt, c->spans, c->span_count,
                                                          fpx, mono, wt, ls, le);
            } else {
                while (pos < len && txt[pos] == ' ') pos++;
                float pending_sp_w = 0.0f;
                while (pos < len && txt[pos] != '\n') {
                    if (txt[pos] == ' ') {
                        uint32_t sp0 = pos;
                        while (pos < len && txt[pos] == ' ') pos++;
                        if (line_w > 0.0f) {
                            pending_sp_w += iui_layout_measure_spanned_range(
                                ctx, txt, c->spans, c->span_count, fpx, mono, wt, sp0, pos);
                        }
                        continue;
                    }
                    uint32_t ws = pos;
                    while (pos < len && txt[pos] != ' ' && txt[pos] != '\n') pos++;
                    float ww = iui_layout_measure_spanned_range(ctx, txt, c->spans, c->span_count,
                                                                fpx, mono, wt, ws, pos);
                    float need = line_w + pending_sp_w + ww;
                    if (line_w > 0.0f && max_w > fpx * 1.5f && need > max_w + 0.5f) {
                        pos = ws;
                        break;
                    }
                    line_w = need;
                    pending_sp_w = 0.0f;
                }
            }
            if (line_w > max_line_w) max_line_w = line_w;
            lines++;
            if (pos < len && txt[pos] == '\n') pos++;
        }
        if (lines == 0u) lines = 1u;
        float out_w = wrap ? ceilf(max_line_w) : ceilf(max_line_w + 1.0f);
        iui_vec2_t out = { out_w, (float)lines * line_h };
        return out;
    }

    if (ctx->measure_text_w) {
        return ctx->measure_text_w(txt, len, fpx, mono, wt, wrap, max_w, ctx->measure_text_ud);
    }
    if (ctx->measure_text) {
        float wscale = iui_weight_width_scale(wt, mono);
        if (wscale > 1.001f) {
            float eff_max = (wrap && max_w > fpx * 1.5f) ? (max_w / wscale) : max_w;
            iui_vec2_t r = ctx->measure_text(txt, len, fpx, mono, wrap, eff_max, ctx->measure_text_ud);
            r.x = ceilf(r.x * wscale);
            return r;
        }
        return ctx->measure_text(txt, len, fpx, mono, wrap, max_w, ctx->measure_text_ud);
    }
    return iui_default_measure_text(txt, len, fpx, mono, wt, wrap, max_w, NULL);
}

float iui_measure_str_px_w(const iui_ctx_t *ctx, const char *s, size_t len,
                           float font_px, bool mono, uint8_t weight) {
    if (!s || len == 0u) return 0.0f;
    if (ctx && ctx->measure_text_w) {
        return ctx->measure_text_w(s, len, font_px, mono, weight, false, 1e6f, ctx->measure_text_ud).x;
    }
    if (ctx && ctx->measure_text) {
        float wscale = iui_weight_width_scale(weight, mono);
        float w = ctx->measure_text(s, len, font_px, mono, false, 1e6f, ctx->measure_text_ud).x;
        return wscale > 1.001f ? ceilf(w * wscale) : w;
    }
    return iui_default_measure_text(s, len, font_px, mono, weight, false, 1e6f, NULL).x;
}

float iui_measure_advance_px(const iui_ctx_t *ctx, const char *s, size_t len,
                             float font_px, bool mono) {
    if (!s || len == 0u) return 0.0f;
    if (ctx && ctx->measure_advance) {
        return ctx->measure_advance(s, len, font_px, mono, ctx->measure_text_ud);
    }
    if (ctx && ctx->measure_text_w) {
        float w = ctx->measure_text_w(s, len, font_px, mono, 0u, false, 1e6f, ctx->measure_text_ud).x;
        return w > 1.0f ? (w - 1.0f) : w;
    }
    if (ctx && ctx->measure_text) {
        float w = ctx->measure_text(s, len, font_px, mono, false, 1e6f, ctx->measure_text_ud).x;
        return w > 1.0f ? (w - 1.0f) : w;
    }
    size_t cps = 0u;
    for (size_t i = 0u; i < len; i++) {
        if (((uint8_t)s[i] & 0xC0u) != 0x80u) cps++;
    }
    return (float)cps * font_px * (mono ? 0.60f : 0.56f);
}

bool iui_text_node_is_truncated(const iui_ctx_t *ctx, uint32_t idx) {
    if (!ctx || idx >= ctx->nodes.count || !ctx->nodes.alive[idx]) return false;
    if (ctx->nodes.kind[idx] != IUI_NODE_TEXT) return false;
    const iui_node_content_t *c = iui_node_content_ro(ctx, idx);
    if (!c || c->overflow != IUI_TEXT_ELLIPSIS || c->wrap || !c->text || c->text_len == 0u) return false;
    const iui_layout_hot_t *li = &ctx->nodes.layout_hot[idx];
    const iui_layout_out_t *lo = &ctx->nodes.layout_out[idx];
    if (lo->rect.w <= 0.5f) return false;
    float rem_px = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    float pl = iui_len_resolve(iui_lh_len(li->pad_l, li->pad_l_u), lo->rect.w, rem_px, 0.0f);
    float pr = iui_len_resolve(iui_lh_len(li->pad_r, li->pad_r_u), lo->rect.w, rem_px, 0.0f);
    float box_w = lo->rect.w > (pl + pr) ? (lo->rect.w - pl - pr) : 0.0f;
    if (box_w <= 0.5f) return true;
    uint32_t line_len = 0u;
    while (line_len < c->text_len && c->text[line_len] != '\n') line_len++;
    if (line_len < c->text_len) return true;
    float fpx = iui_tok_font_px(&ctx->tokens, c->type_role);
    bool mono = c->monospace || iui_type_role_is_mono(c->type_role);
    uint8_t wt = iui_type_role_weight(c->type_role);
    float full_w = iui_measure_str_px_w(ctx, c->text, line_len, fpx, mono, wt);
    return full_w > box_w + 0.5f;
}

static iui_vec2_t iui_measure_node_text(const iui_ctx_t *ctx, uint32_t idx, float max_w) {
    return iui_layout_measure_text_node(ctx, idx, max_w);
}

/* ==================== Length & Edge Resolution ==================== */

float iui_len_resolve(iui_len_t len, float avail_px, float rem_px, float fallback_px) {
    switch (len.unit) {
        case IUI_LEN_PX:   return len.val;
        case IUI_LEN_REM:  return len.val * rem_px;
        case IUI_LEN_PCT:  return avail_px * (len.val * 0.01f);
        case IUI_LEN_GROW: return avail_px;
        case IUI_LEN_AUTO:
        case IUI_LEN_FIT:
        case IUI_LEN_FR:
        case IUI_LEN_MINMAX:
        default:           return fallback_px;
    }
}

static inline bool iui_unit_is_definite(uint8_t u) {
    return u == (uint8_t)IUI_LEN_PX || u == (uint8_t)IUI_LEN_REM || u == (uint8_t)IUI_LEN_PCT;
}

static inline float iui_val_resolve(float val, uint8_t unit, float avail_px, float rem_px, float fallback_px) {
    switch ((iui_len_unit_t)unit) {
        case IUI_LEN_PX:   return val;
        case IUI_LEN_REM:  return val * rem_px;
        case IUI_LEN_PCT:  return avail_px * (val * 0.01f);
        case IUI_LEN_GROW: return avail_px;
        default:           return fallback_px;
    }
}

static bool iui_len_is_definite(iui_len_t l) {
    return l.unit == IUI_LEN_PX || l.unit == IUI_LEN_REM || l.unit == IUI_LEN_PCT;
}

static inline void iui_resolve_pad(const iui_layout_hot_t *li, float avail_w, float avail_h, float rem_px,
                                   float *t, float *r, float *b, float *l) {
    *t = iui_val_resolve(li->pad_t, li->pad_t_u, avail_h, rem_px, 0.0f);
    *r = iui_val_resolve(li->pad_r, li->pad_r_u, avail_w, rem_px, 0.0f);
    *b = iui_val_resolve(li->pad_b, li->pad_b_u, avail_h, rem_px, 0.0f);
    *l = iui_val_resolve(li->pad_l, li->pad_l_u, avail_w, rem_px, 0.0f);
}

static void iui_resolve_edges(iui_edges_t e, float avail_w, float avail_h, float rem_px,
                              float *t, float *r, float *b, float *l) {
    *t = iui_len_resolve(e.top,    avail_h, rem_px, 0.0f);
    *r = iui_len_resolve(e.right,  avail_w, rem_px, 0.0f);
    *b = iui_len_resolve(e.bottom, avail_h, rem_px, 0.0f);
    *l = iui_len_resolve(e.left,   avail_w, rem_px, 0.0f);
}

static inline void iui_resolve_margin(const iui_layout_ext_t *lx, float avail_w, float avail_h, float rem_px,
                                      float *t, float *r, float *b, float *l) {
    if (!lx) { *t = 0.0f; *r = 0.0f; *b = 0.0f; *l = 0.0f; return; }
    iui_resolve_edges(lx->margin, avail_w, avail_h, rem_px, t, r, b, l);
}

static float iui_clamp_axis(float v, iui_len_t mn, iui_len_t mx, float avail, float rem_px) {
    if (iui_len_is_definite(mn)) {
        float lo = iui_len_resolve(mn, avail, rem_px, 0.0f);
        if (v < lo) v = lo;
    }
    if (iui_len_is_definite(mx)) {
        float hi = iui_len_resolve(mx, avail, rem_px, v);
        if (v > hi) v = hi;
    }
    return v < 0.0f ? 0.0f : v;
}

static inline float iui_clamp_axis_ext(float v, const iui_layout_ext_t *lx, bool is_w, float avail, float rem_px) {
    if (!lx) return v < 0.0f ? 0.0f : v;
    return is_w ? iui_clamp_axis(v, lx->min_w, lx->max_w, avail, rem_px)
                : iui_clamp_axis(v, lx->min_h, lx->max_h, avail, rem_px);
}

/* ==================== Intrinsic Measurement & Recursive Solver ==================== */

typedef struct {
    iui_ctx_t *ctx;
    float      rem_px;
    float      win_w;
    float      win_h;
    float      cur_bp_w;
    iui_bp_t   cur_bp;
    uint32_t   visits;
    uint32_t   cache_hits;
    uint32_t  *anchored_list;
    uint32_t   anchored_count;
    uint32_t   anchored_cap;
} iui_solve_env_t;

static float iui_env_scope_w(const iui_solve_env_t *env, uint32_t idx) {
    float eff_w = env->cur_bp_w;
    const iui_layout_hot_t *lh = &env->ctx->nodes.layout_hot[idx];
    if ((lh->flags & IUI_LH_BP_SCOPE) != 0u) {
        const iui_layout_ext_t *lx = iui_node_layout_ext_ro(env->ctx, idx);
        if (lx && lx->bp_scope_w > 0.0f && lx->bp_scope_w < eff_w) {
            eff_w = lx->bp_scope_w;
        }
    }
    return eff_w;
}

static bool iui_env_node_hidden(const iui_solve_env_t *env, uint32_t idx) {
    const iui_layout_hot_t *lh = &env->ctx->nodes.layout_hot[idx];
    if (lh->display == (uint8_t)IUI_DISPLAY_NONE) return true;
    if (lh->show_from_bp == 0u && lh->show_until_bp == 0u) return false;
    iui_bp_t eff_bp = env->cur_bp;
    if ((lh->flags & IUI_LH_BP_SCOPE) != 0u) {
        float eff_w = iui_env_scope_w(env, idx);
        if (eff_w != env->cur_bp_w) {
            eff_bp = iui_breakpoint(&env->ctx->tokens, eff_w);
        }
    }
    return iui_node_bp_hidden_at(lh, eff_bp);
}

static void iui_layout_clear_hidden_rect(iui_ctx_t *ctx, uint32_t idx) {
    iui_nodes_soa_t *n = &ctx->nodes;
    iui_layout_out_t *lo = &n->layout_out[idx];
    if (!lo->place_valid && !lo->measure_valid &&
        lo->rect.x == 0.0f && lo->rect.y == 0.0f &&
        lo->rect.w == 0.0f && lo->rect.h == 0.0f &&
        (n->dirty[idx] & (IUI_DIRTY_LAYOUT | IUI_DIRTY_SUBTREE)) == 0u) {
        return;
    }
    lo->rect.x = 0.0f; lo->rect.y = 0.0f;
    lo->rect.w = 0.0f; lo->rect.h = 0.0f;
    lo->place_valid   = false;
    lo->measure_valid = false;
    n->dirty[idx] &= (uint8_t)~(IUI_DIRTY_LAYOUT | IUI_DIRTY_SUBTREE);
    for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
        if (n->alive[c]) iui_layout_clear_hidden_rect(ctx, c);
    }
}

static void iui_env_record_anchored(iui_solve_env_t *env, uint32_t idx) {
    if (env->anchored_count >= env->anchored_cap) {
        uint32_t ncap = env->anchored_cap ? env->anchored_cap * 2u : 16u;
        uint32_t *na = (uint32_t *)iui_mem_realloc(&env->ctx->alloc, env->anchored_list,
                                                   (size_t)ncap * sizeof(uint32_t));
        if (!na) return;
        env->anchored_list = na;
        env->anchored_cap  = ncap;
    }
    env->anchored_list[env->anchored_count++] = idx;
}

static iui_vec2_t iui_measure_node(iui_solve_env_t *env, uint32_t idx, float avail_w, float avail_h);
static void       iui_layout_node(iui_solve_env_t *env, uint32_t idx, float x, float y,
                                  float w, float h, iui_rect_t clip);

/* Translate an already-clean subtree when only its origin shifted */
static void iui_shift_subtree(iui_ctx_t *ctx, uint32_t idx, float dx, float dy, iui_rect_t parent_clip) {
    iui_nodes_soa_t *n = &ctx->nodes;
    iui_layout_out_t *lo = &n->layout_out[idx];
    lo->rect.x += dx;
    lo->rect.y += dy;
    lo->clip_rect = parent_clip;
    iui_rect_t child_clip = parent_clip;
    if (n->layout_hot[idx].flags & (IUI_LH_SCROLL_X | IUI_LH_SCROLL_Y | IUI_LH_CLIP_OVERFLOW)) {
        child_clip = iui_rect_intersect(parent_clip, lo->rect);
    }
    for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
        if (!n->alive[c] || iui_node_is_display_hidden(ctx, c)) continue;
        iui_shift_subtree(ctx, c, dx, dy, child_clip);
    }
}

static float iui_track_min_px(iui_grid_track_t tr, float avail, float rem_px) {
    switch (tr.kind) {
        case IUI_TRACK_PX:     return tr.val;
        case IUI_TRACK_REM:    return tr.val * rem_px;
        case IUI_TRACK_PCT:    return avail * (tr.val * 0.01f);
        case IUI_TRACK_MINMAX: {
            if (tr.min_kind == IUI_TRACK_PX)  return tr.min_val;
            if (tr.min_kind == IUI_TRACK_REM) return tr.min_val * rem_px;
            if (tr.min_kind == IUI_TRACK_PCT) return avail * (tr.min_val * 0.01f);
            return 0.0f;
        }
        case IUI_TRACK_FR:
        case IUI_TRACK_AUTO:
        default:               return 0.0f;
    }
}

static void iui_solve_grid_tracks(const iui_grid_track_t *tracks, uint32_t count,
                                  float avail_inner, float gap, float rem_px,
                                  float *out_sizes) {
    if (count == 0u) return;
    if (count > IUI_GRID_MAX_TRACKS) count = IUI_GRID_MAX_TRACKS;
    float total_gap = count > 1u ? gap * (float)(count - 1u) : 0.0f;
    float space = avail_inner > total_gap ? (avail_inner - total_gap) : 0.0f;

    bool  frozen[IUI_GRID_MAX_TRACKS];
    float flex_w[IUI_GRID_MAX_TRACKS];
    float min_sz[IUI_GRID_MAX_TRACKS];
    float fixed_sum = 0.0f;
    float fr_sum    = 0.0f;

    for (uint32_t i = 0; i < count; i++) {
        iui_grid_track_t tr = tracks[i];
        frozen[i] = true;
        flex_w[i] = 0.0f;
        min_sz[i] = 0.0f;
        switch (tr.kind) {
            case IUI_TRACK_PX:
                out_sizes[i] = tr.val;
                fixed_sum += out_sizes[i];
                break;
            case IUI_TRACK_REM:
                out_sizes[i] = tr.val * rem_px;
                fixed_sum += out_sizes[i];
                break;
            case IUI_TRACK_PCT:
                out_sizes[i] = space * (tr.val * 0.01f);
                fixed_sum += out_sizes[i];
                break;
            case IUI_TRACK_FR:
                frozen[i]    = false;
                flex_w[i]    = tr.val > 0.0f ? tr.val : 1.0f;
                out_sizes[i] = 0.0f;
                fr_sum      += flex_w[i];
                break;
            case IUI_TRACK_MINMAX: {
                float mn = iui_track_min_px(tr, space, rem_px);
                min_sz[i]    = mn;
                out_sizes[i] = mn;
                if (tr.max_kind == IUI_TRACK_FR) {
                    frozen[i] = false;
                    flex_w[i] = tr.max_val > 0.0f ? tr.max_val : 1.0f;
                    fr_sum   += flex_w[i];
                } else {
                    float mx = (tr.max_kind == IUI_TRACK_PX)  ? tr.max_val
                             : (tr.max_kind == IUI_TRACK_REM) ? tr.max_val * rem_px
                             : (tr.max_kind == IUI_TRACK_PCT) ? space * (tr.max_val * 0.01f)
                             : mn;
                    out_sizes[i] = fmaxf(mn, mx);
                    fixed_sum += out_sizes[i];
                }
                break;
            }
            case IUI_TRACK_AUTO:
            default:
                frozen[i]    = false;
                flex_w[i]    = 1.0f;
                out_sizes[i] = 0.0f;
                fr_sum      += 1.0f;
                break;
        }
    }

    /* Iterative track freezing (CSS Grid §12.7): freeze any minmax(min, fr) track whose
     * proportional share < min and re-solve remaining space across remaining flex tracks. */
    for (uint32_t iter = 0; iter < count && fr_sum > 0.0f; iter++) {
        float rem_space = space > fixed_sum ? (space - fixed_sum) : 0.0f;
        float unit = rem_space / fr_sum;
        bool froze_any = false;
        for (uint32_t i = 0; i < count; i++) {
            if (frozen[i]) continue;
            float share = unit * flex_w[i];
            if (share + 1e-4f < min_sz[i]) {
                out_sizes[i] = min_sz[i];
                frozen[i]    = true;
                fixed_sum   += min_sz[i];
                fr_sum      -= flex_w[i];
                froze_any    = true;
            }
        }
        if (!froze_any) break;
    }

    float rem_space = space > fixed_sum ? (space - fixed_sum) : 0.0f;
    float unit = fr_sum > 0.0f ? (rem_space / fr_sum) : 0.0f;
    for (uint32_t i = 0; i < count; i++) {
        if (!frozen[i]) out_sizes[i] = unit * flex_w[i];
    }
}

static iui_vec2_t iui_measure_node(iui_solve_env_t *env, uint32_t idx, float avail_w, float avail_h) {
    iui_ctx_t *ctx = env->ctx;
    iui_nodes_soa_t *n = &ctx->nodes;
    const iui_layout_hot_t *li = &n->layout_hot[idx];
    iui_layout_out_t *lo = &n->layout_out[idx];

    if (iui_env_node_hidden(env, idx)) {
        iui_vec2_t z = { 0.0f, 0.0f };
        return z;
    }

    float    prev_bp_w = env->cur_bp_w;
    iui_bp_t prev_bp   = env->cur_bp;
    env->cur_bp_w = iui_env_scope_w(env, idx);
    env->cur_bp   = (env->cur_bp_w != prev_bp_w)
                  ? iui_breakpoint(&ctx->tokens, env->cur_bp_w)
                  : prev_bp;

    /* O(1) measurement cache hit when clean & inputs match */
    if (lo->measure_valid &&
        !(n->dirty[idx] & (IUI_DIRTY_LAYOUT | IUI_DIRTY_SUBTREE)) &&
        fabsf(lo->cache_avail_w  - avail_w) < 0.25f &&
        fabsf(lo->cache_avail_h  - avail_h) < 0.25f &&
        fabsf(lo->measure_rem_px - env->rem_px) < 0.01f) {
        env->cache_hits++;
        env->cur_bp_w = prev_bp_w;
        env->cur_bp   = prev_bp;
        iui_vec2_t cached = { lo->cache_out_w, lo->cache_out_h };
        return cached;
    }

    const iui_layout_ext_t *lx = iui_node_layout_ext_ro(ctx, idx);
    float pt, pr, pb, pl;
    iui_resolve_pad(li, avail_w, avail_h, env->rem_px, &pt, &pr, &pb, &pl);
    float pad_x = pl + pr;
    float pad_y = pt + pb;

    bool has_w = iui_unit_is_definite(li->width_u);
    bool has_h = iui_unit_is_definite(li->height_u);
    float def_w = has_w ? iui_val_resolve(li->width_val, li->width_u, avail_w, env->rem_px, 0.0f) : avail_w;
    float def_h = has_h ? iui_val_resolve(li->height_val, li->height_u, avail_h, env->rem_px, 0.0f) : avail_h;
    if (lx && iui_len_is_definite(lx->min_w)) {
        float mn = iui_len_resolve(lx->min_w, avail_w, env->rem_px, def_w);
        if (def_w < mn) def_w = mn;
    }
    if (lx && iui_len_is_definite(lx->max_w)) {
        float mw = iui_len_resolve(lx->max_w, avail_w, env->rem_px, def_w);
        if (def_w > mw) def_w = mw;
    }
    float inner_avail_w = def_w > pad_x ? (def_w - pad_x) : 0.0f;
    bool  h_definite    = (has_h || li->height_u == (uint8_t)IUI_LEN_GROW);
    float inner_avail_h = (h_definite && def_h > pad_y) ? (def_h - pad_y) : 0.0f;

    float out_w = 0.0f, out_h = 0.0f;

    if (n->kind[idx] == IUI_NODE_TEXT) {
        const iui_node_content_t *cn = iui_node_content_ro(ctx, idx);
        iui_vec2_t ts = iui_measure_node_text(ctx, idx, inner_avail_w);
        if (cn && cn->overflow == IUI_TEXT_ELLIPSIS && !cn->wrap &&
            inner_avail_w > 0.0f && ts.x > inner_avail_w) {
            ts.x = inner_avail_w;
        }
        out_w = ts.x + pad_x;
        out_h = ts.y + pad_y;
    } else if (n->kind[idx] == IUI_NODE_ICON) {
        const iui_node_content_t *cn = iui_node_content_ro(ctx, idx);
        float sz = ((cn && cn->icon_size_rem > 0.0f) ? cn->icon_size_rem : 1.15f) * env->rem_px;
        out_w = sz + pad_x;
        out_h = sz + pad_y;
    } else if (has_w && has_h) {
        out_w = def_w;
        out_h = def_h;
    } else if (li->display == (uint8_t)IUI_DISPLAY_GRID) {
        const iui_grid_data_t *gd = iui_node_grid_ro(ctx, idx);
        iui_grid_track_t eff_cols[IUI_GRID_MAX_TRACKS];
        uint32_t ncol = 1u;
        float gx = iui_val_resolve(li->gap_x_val, li->gap_x_u, inner_avail_w, env->rem_px, 0.0f);
        float gy = iui_val_resolve(li->gap_y_val, li->gap_y_u, inner_avail_h, env->rem_px, 0.0f);
        if (gd && gd->grid_auto_fit) {
            uint32_t g_items = 0u;
            for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
                if (n->alive[c] && !iui_env_node_hidden(env, c) &&
                    n->layout_hot[c].pos == (uint8_t)IUI_POS_RELATIVE) g_items++;
            }
            float mn = fmaxf(1.0f, iui_track_min_px(gd->grid_auto_fit_track, inner_avail_w, env->rem_px));
            float raw_cols = floorf((inner_avail_w + gx) / fmaxf(1.0f, mn + gx));
            ncol = (isfinite(raw_cols) && raw_cols >= 1.0f) ? (uint32_t)fminf(raw_cols, (float)IUI_GRID_MAX_TRACKS) : 1u;
            if (g_items > 0u && ncol > g_items) ncol = g_items;
            if (ncol < 1u) ncol = 1u;
            if (ncol > IUI_GRID_MAX_TRACKS) ncol = IUI_GRID_MAX_TRACKS;
            if (ncol == 1u && mn > inner_avail_w && inner_avail_w > 0.0f) {
                memset(&eff_cols[0], 0, sizeof(eff_cols[0]));
                eff_cols[0].kind = IUI_TRACK_FR;
                eff_cols[0].val  = 1.0f;
            } else {
                for (uint32_t c = 0; c < ncol; c++) eff_cols[c] = gd->grid_auto_fit_track;
            }
        } else if (gd && gd->grid_col_count > 0u) {
            ncol = gd->grid_col_count;
            memcpy(eff_cols, gd->grid_cols, (size_t)ncol * sizeof(iui_grid_track_t));
        } else {
            eff_cols[0].kind = IUI_TRACK_FR; eff_cols[0].val = 1.0f;
        }
        float col_w[IUI_GRID_MAX_TRACKS];
        iui_solve_grid_tracks(eff_cols, ncol, inner_avail_w, gx, env->rem_px, col_w);

        float row_h = 0.0f, tot_h = 0.0f;
        uint32_t col_i = 0u, rows_n = 0u;
        for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
            if (!n->alive[c] || iui_env_node_hidden(env, c)) continue;
            if (n->layout_hot[c].pos != (uint8_t)IUI_POS_RELATIVE) continue;
            uint32_t span = n->layout_hot[c].grid_col_span > 1u ? n->layout_hot[c].grid_col_span : 1u;
            if (col_i + span > ncol && col_i > 0u) {
                tot_h += row_h + (rows_n > 0u ? gy : 0.0f);
                rows_n++;
                row_h = 0.0f;
                col_i = 0u;
            }
            float cw = 0.0f;
            for (uint32_t s = 0; s < span && (col_i + s) < ncol; s++) {
                cw += col_w[col_i + s] + (s > 0u ? gx : 0.0f);
            }
            iui_vec2_t cs = iui_measure_node(env, c, cw, inner_avail_h);
            if (cs.y > row_h) row_h = cs.y;
            col_i += span;
            if (col_i >= ncol) {
                tot_h += row_h + (rows_n > 0u ? gy : 0.0f);
                rows_n++;
                row_h = 0.0f;
                col_i = 0u;
            }
        }
        if (col_i > 0u) tot_h += row_h + (rows_n > 0u ? gy : 0.0f);
        out_w = inner_avail_w + pad_x;
        out_h = tot_h + pad_y;
    } else {
        /* Flex intrinsic measure */
        uint8_t eff_dir = iui_layout_eff_dir(li, env->cur_bp);
        bool is_row = (eff_dir == (uint8_t)IUI_DIR_ROW || eff_dir == (uint8_t)IUI_DIR_ROW_REV);
        bool wrap   = (li->flags & IUI_LH_WRAP) != 0u;
        float main_gap  = is_row ? iui_val_resolve(li->gap_x_val, li->gap_x_u, inner_avail_w, env->rem_px, 0.0f)
                                 : iui_val_resolve(li->gap_y_val, li->gap_y_u, inner_avail_h, env->rem_px, 0.0f);
        float cross_gap = is_row ? iui_val_resolve(li->gap_y_val, li->gap_y_u, inner_avail_h, env->rem_px, 0.0f)
                                 : iui_val_resolve(li->gap_x_val, li->gap_x_u, inner_avail_w, env->rem_px, 0.0f);
        float line_main = 0.0f, line_cross = 0.0f;
        float max_main  = 0.0f, tot_cross  = 0.0f;
        uint32_t line_items = 0u, lines_n = 0u;
        float main_limit = is_row ? inner_avail_w : inner_avail_h;

        if (is_row && !wrap && inner_avail_w > 0.0f) {
            /* CSS Flexbox §9.4: solve hypothetical main sizes and re-measure cross height
             * when flex-grow or flex-shrink narrows a row child (so wrapped text height is exact). */
            typedef struct {
                uint32_t idx;
                float    base_w;
                float    final_w;
                float    h;
                float    grow;
                float    shrink;
                float    ml, mr, mt, mb;
            } mrow_item_t;

            uint32_t n_flow = 0u;
            for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
                if (n->alive[c] && !iui_env_node_hidden(env, c) &&
                    n->layout_hot[c].pos == (uint8_t)IUI_POS_RELATIVE) n_flow++;
            }
            mrow_item_t stack_m[32];
            mrow_item_t *mit = stack_m;
            if (n_flow > 32u) {
                mit = (mrow_item_t *)iui_mem_realloc(&ctx->alloc, NULL, (size_t)n_flow * sizeof(mrow_item_t));
            }
            if (mit && n_flow > 0u) {
                uint32_t fi = 0u;
                float sum_base = (n_flow > 1u) ? main_gap * (float)(n_flow - 1u) : 0.0f;
                float grow_sum = 0.0f;
                for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
                    if (!n->alive[c] || iui_env_node_hidden(env, c)) continue;
                    if (n->layout_hot[c].pos != (uint8_t)IUI_POS_RELATIVE) continue;
                    const iui_layout_hot_t *cli = &n->layout_hot[c];
                    const iui_layout_ext_t *clx = iui_node_layout_ext_ro(ctx, c);
                    mrow_item_t *it = &mit[fi++];
                    it->idx = c;
                    iui_resolve_margin(clx, inner_avail_w, inner_avail_h, env->rem_px,
                                       &it->mt, &it->mr, &it->mb, &it->ml);
                    iui_vec2_t cs = iui_measure_node(env, c, inner_avail_w, inner_avail_h);
                    float basis = cs.x;
                    if (clx && iui_len_is_definite(clx->flex_basis)) {
                        basis = iui_len_resolve(clx->flex_basis, inner_avail_w, env->rem_px, basis);
                    } else if (cli->width_u == (uint8_t)IUI_LEN_GROW) {
                        basis = 0.0f;
                    }
                    it->base_w  = basis;
                    it->final_w = basis;
                    it->h       = cs.y;
                    it->grow    = cli->flex_grow > 0.0f ? cli->flex_grow
                                : (cli->width_u == (uint8_t)IUI_LEN_GROW ? cli->width_val : 0.0f);
                    it->shrink  = cli->flex_shrink;
                    sum_base   += basis + it->ml + it->mr;
                    grow_sum   += it->grow;
                }
                float free_m = inner_avail_w - sum_base;
                bool width_adjusted = false;
                if (free_m > 0.0f && grow_sum > 0.0f) {
                    for (uint32_t k = 0; k < fi; k++) {
                        if (mit[k].grow > 0.0f) {
                            const iui_layout_ext_t *clx = iui_node_layout_ext_ro(ctx, mit[k].idx);
                            float target = mit[k].base_w + free_m * (mit[k].grow / grow_sum);
                            mit[k].final_w = iui_clamp_axis_ext(target, clx, true, inner_avail_w, env->rem_px);
                            width_adjusted = true;
                        }
                    }
                } else if (free_m < 0.0f && !(li->flags & IUI_LH_SCROLL_X)) {
                    float shrink_sum = 0.0f;
                    for (uint32_t k = 0; k < fi; k++) {
                        shrink_sum += mit[k].shrink * fmaxf(1.0f, mit[k].base_w);
                    }
                    if (shrink_sum > 0.0f) {
                        float deficit = -free_m;
                        for (uint32_t k = 0; k < fi; k++) {
                            const iui_layout_ext_t *clx = iui_node_layout_ext_ro(ctx, mit[k].idx);
                            float w_sh = mit[k].shrink * fmaxf(1.0f, mit[k].base_w);
                            float target = mit[k].base_w - deficit * (w_sh / shrink_sum);
                            mit[k].final_w = iui_clamp_axis_ext(target, clx, true, inner_avail_w, env->rem_px);
                            width_adjusted = true;
                        }
                    }
                }
                float used_w = (fi > 1u) ? main_gap * (float)(fi - 1u) : 0.0f;
                for (uint32_t k = 0; k < fi; k++) {
                    if (width_adjusted && mit[k].final_w > 0.5f &&
                        fabsf(mit[k].final_w - inner_avail_w) > 0.5f &&
                        !iui_unit_is_definite(n->layout_hot[mit[k].idx].height_u)) {
                        iui_vec2_t rm = iui_measure_node(env, mit[k].idx, mit[k].final_w, inner_avail_h);
                        mit[k].h = rm.y;
                    }
                    float cc = mit[k].h + mit[k].mt + mit[k].mb;
                    if (cc > tot_cross) tot_cross = cc;
                    used_w += mit[k].final_w + mit[k].ml + mit[k].mr;
                }
                max_main = used_w;
                if (mit != stack_m) iui_mem_free(&ctx->alloc, mit);
            }
        } else {
            for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
                if (!n->alive[c] || iui_env_node_hidden(env, c)) continue;
                if (n->layout_hot[c].pos != (uint8_t)IUI_POS_RELATIVE) continue;
                float mt, mr, mb, ml;
                iui_resolve_margin(iui_node_layout_ext_ro(ctx, c), inner_avail_w, inner_avail_h, env->rem_px, &mt, &mr, &mb, &ml);
                iui_vec2_t cs = iui_measure_node(env, c, inner_avail_w, inner_avail_h);
                float cm = (is_row ? (cs.x + ml + mr) : (cs.y + mt + mb));
                float cc = (is_row ? (cs.y + mt + mb) : (cs.x + ml + mr));

                if (wrap && line_items > 0u && main_limit > 0.0f &&
                    (line_main + main_gap + cm) > main_limit + 0.01f) {
                    if (line_main > max_main) max_main = line_main;
                    tot_cross += line_cross + (lines_n > 0u ? cross_gap : 0.0f);
                    lines_n++;
                    line_main  = cm;
                    line_cross = cc;
                    line_items = 1u;
                } else {
                    if (line_items > 0u) line_main += main_gap;
                    line_main += cm;
                    if (cc > line_cross) line_cross = cc;
                    line_items++;
                }
            }
            if (line_items > 0u) {
                if (line_main > max_main) max_main = line_main;
                tot_cross += line_cross + (lines_n > 0u ? cross_gap : 0.0f);
            }
        }
        out_w = (is_row ? max_main : tot_cross) + pad_x;
        out_h = (is_row ? tot_cross : max_main) + pad_y;
    }

    if (has_w) out_w = def_w;
    else if (li->width_u == (uint8_t)IUI_LEN_GROW && avail_w > 0.0f) {
        out_w = (li->flags & IUI_LH_SCROLL_X) ? avail_w : fmaxf(out_w, avail_w);
    }
    if (has_h) out_h = def_h;
    else if (li->height_u == (uint8_t)IUI_LEN_GROW && avail_h > 0.0f) {
        out_h = (li->flags & IUI_LH_SCROLL_Y) ? avail_h : fmaxf(out_h, avail_h);
    }

    out_w = iui_clamp_axis_ext(out_w, lx, true,  avail_w, env->rem_px);
    out_h = iui_clamp_axis_ext(out_h, lx, false, avail_h, env->rem_px);

    lo->measure_valid  = true;
    lo->cache_avail_w  = avail_w;
    lo->cache_avail_h  = avail_h;
    lo->measure_rem_px = env->rem_px;
    lo->cache_out_w    = out_w;
    lo->cache_out_h    = out_h;
    env->cur_bp_w = prev_bp_w;
    env->cur_bp   = prev_bp;
    iui_vec2_t res = { out_w, out_h };
    return res;
}

typedef struct {
    uint32_t idx;
    float    base_main;
    float    cross_size;
    float    final_main;
    float    grow;
    float    shrink;
    float    mt, mr, mb, ml;
    uint32_t line_idx;
} iui_flex_item_t;

typedef struct {
    uint32_t start;
    uint32_t count;
    float    main_sum;
    float    cross_size;
} iui_flex_line_t;

static void iui_layout_flex_children(iui_solve_env_t *env, uint32_t idx,
                                     float x, float y, float w, float h,
                                     iui_rect_t child_clip) {
    iui_ctx_t *ctx = env->ctx;
    iui_nodes_soa_t *n = &ctx->nodes;
    const iui_layout_hot_t *li = &n->layout_hot[idx];
    iui_layout_out_t *lo = &n->layout_out[idx];

    float pt, pr, pb, pl;
    iui_resolve_pad(li, w, h, env->rem_px, &pt, &pr, &pb, &pl);
    pr += lo->gutter_r;
    pb += lo->gutter_b;
    float inner_w = w > (pl + pr) ? (w - pl - pr) : 0.0f;
    float inner_h = h > (pt + pb) ? (h - pt - pb) : 0.0f;

    uint8_t eff_dir = iui_layout_eff_dir(li, env->cur_bp);
    bool is_row = (eff_dir == (uint8_t)IUI_DIR_ROW || eff_dir == (uint8_t)IUI_DIR_ROW_REV);
    bool is_rev = (eff_dir == (uint8_t)IUI_DIR_ROW_REV || eff_dir == (uint8_t)IUI_DIR_COL_REV);
    bool wrap   = (li->flags & IUI_LH_WRAP) != 0u;
    bool scr_x  = (li->flags & IUI_LH_SCROLL_X) != 0u;
    bool scr_y  = (li->flags & IUI_LH_SCROLL_Y) != 0u;
    float main_avail  = is_row ? inner_w : inner_h;
    float cross_avail = is_row ? inner_h : inner_w;
    float main_gap  = is_row ? iui_val_resolve(li->gap_x_val, li->gap_x_u, main_avail, env->rem_px, 0.0f)
                             : iui_val_resolve(li->gap_y_val, li->gap_y_u, main_avail, env->rem_px, 0.0f);
    float cross_gap = is_row ? iui_val_resolve(li->gap_y_val, li->gap_y_u, cross_avail, env->rem_px, 0.0f)
                             : iui_val_resolve(li->gap_x_val, li->gap_x_u, cross_avail, env->rem_px, 0.0f);

    /* Collect flow children */
    uint32_t n_flow = 0u;
    for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
        if (!n->alive[c]) continue;
        if (iui_env_node_hidden(env, c)) {
            iui_layout_clear_hidden_rect(ctx, c);
            continue;
        }
        if (n->layout_hot[c].pos == (uint8_t)IUI_POS_RELATIVE) n_flow++;
    }

    iui_flex_item_t stack_items[32];
    iui_flex_item_t *items = stack_items;
    if (n_flow > 32u) {
        items = (iui_flex_item_t *)iui_mem_realloc(&ctx->alloc, NULL, (size_t)n_flow * sizeof(iui_flex_item_t));
        if (!items) return;
    }

    uint32_t fi = 0u;
    uint32_t iter = is_rev ? n->last_child[idx] : n->first_child[idx];
    while (iter != IUI_INVALID_IDX) {
        uint32_t next = is_rev ? n->prev_sib[iter] : n->next_sib[iter];
        if (n->alive[iter] && !iui_env_node_hidden(env, iter) &&
            n->layout_hot[iter].pos == (uint8_t)IUI_POS_RELATIVE) {
            const iui_layout_hot_t *cli = &n->layout_hot[iter];
            const iui_layout_ext_t *clx = iui_node_layout_ext_ro(ctx, iter);
            iui_flex_item_t *it = &items[fi++];
            it->idx = iter;
            iui_resolve_margin(clx, inner_w, inner_h, env->rem_px,
                               &it->mt, &it->mr, &it->mb, &it->ml);
            iui_vec2_t ms = iui_measure_node(env, iter, inner_w, inner_h);

            float basis = is_row ? ms.x : ms.y;
            if (clx && iui_len_is_definite(clx->flex_basis)) {
                basis = iui_len_resolve(clx->flex_basis, main_avail, env->rem_px, basis);
            } else if ((is_row && cli->width_u == (uint8_t)IUI_LEN_GROW) ||
                       (!is_row && cli->height_u == (uint8_t)IUI_LEN_GROW)) {
                basis = 0.0f;
            }
            it->base_main  = basis;
            it->final_main = basis;
            it->cross_size = is_row ? ms.y : ms.x;
            it->grow       = cli->flex_grow;
            if (it->grow <= 0.0f) {
                if (is_row && cli->width_u == (uint8_t)IUI_LEN_GROW)       it->grow = cli->width_val;
                else if (!is_row && cli->height_u == (uint8_t)IUI_LEN_GROW) it->grow = cli->height_val;
            }
            it->shrink     = cli->flex_shrink;
            it->line_idx   = 0u;
        }
        iter = next;
    }

    /* Partition items into flex lines (single line if !wrap, multi-line if wrap) */
    iui_flex_line_t stack_lines[16];
    iui_flex_line_t *lines = stack_lines;
    uint32_t line_cap = 16u, line_count = 0u;

    if (n_flow > 0u) {
        lines[0].start = 0u; lines[0].count = 0u; lines[0].main_sum = 0.0f; lines[0].cross_size = 0.0f;
        line_count = 1u;
        for (uint32_t i = 0; i < n_flow; i++) {
            float m_ext = items[i].base_main + (is_row ? (items[i].ml + items[i].mr) : (items[i].mt + items[i].mb));
            float c_ext = items[i].cross_size + (is_row ? (items[i].mt + items[i].mb) : (items[i].ml + items[i].mr));
            iui_flex_line_t *cur = &lines[line_count - 1u];
            if (wrap && cur->count > 0u && main_avail > 0.0f &&
                (cur->main_sum + main_gap + m_ext) > main_avail + 0.01f) {
                if (line_count >= line_cap) {
                    uint32_t ncap = line_cap * 2u;
                    iui_flex_line_t *nl = (iui_flex_line_t *)iui_mem_realloc(
                        &ctx->alloc, lines == stack_lines ? NULL : lines,
                        (size_t)ncap * sizeof(iui_flex_line_t));
                    if (!nl) break;
                    if (lines == stack_lines) memcpy(nl, stack_lines, sizeof(stack_lines));
                    lines = nl;
                    line_cap = ncap;
                }
                cur = &lines[line_count++];
                cur->start = i; cur->count = 0u; cur->main_sum = 0.0f; cur->cross_size = 0.0f;
            }
            if (cur->count > 0u) cur->main_sum += main_gap;
            cur->main_sum += m_ext;
            if (c_ext > cur->cross_size) cur->cross_size = c_ext;
            items[i].line_idx = line_count - 1u;
            cur->count++;
        }
    }

    /* Resolve grow/shrink per line FIRST, then re-measure cross sizes on rows (CSS Flexbox §9.4) */
    for (uint32_t l = 0; l < line_count; l++) {
        iui_flex_line_t *ln = &lines[l];
        float free_m = main_avail - ln->main_sum;
        bool main_changed = false;

        if (free_m > 0.0f) {
            float grow_sum = 0.0f;
            for (uint32_t k = 0; k < ln->count; k++) grow_sum += items[ln->start + k].grow;
            if (grow_sum > 0.0f) {
                for (uint32_t k = 0; k < ln->count; k++) {
                    iui_flex_item_t *it = &items[ln->start + k];
                    if (it->grow > 0.0f) {
                        const iui_layout_ext_t *clx = iui_node_layout_ext_ro(ctx, it->idx);
                        float target = it->base_main + free_m * (it->grow / grow_sum);
                        it->final_main = iui_clamp_axis_ext(target, clx, is_row, main_avail, env->rem_px);
                        main_changed = true;
                    }
                }
            }
        } else if (free_m < 0.0f && !(is_row ? scr_x : scr_y)) {
            float shrink_sum = 0.0f;
            for (uint32_t k = 0; k < ln->count; k++) {
                shrink_sum += items[ln->start + k].shrink * fmaxf(1.0f, items[ln->start + k].base_main);
            }
            if (shrink_sum > 0.0f) {
                float deficit = -free_m;
                for (uint32_t k = 0; k < ln->count; k++) {
                    iui_flex_item_t *it = &items[ln->start + k];
                    float w_sh = it->shrink * fmaxf(1.0f, it->base_main);
                    float target = it->base_main - deficit * (w_sh / shrink_sum);
                    const iui_layout_ext_t *clx = iui_node_layout_ext_ro(ctx, it->idx);
                    it->final_main = iui_clamp_axis_ext(target, clx, is_row, main_avail, env->rem_px);
                    main_changed = true;
                }
            }
        }

        if (is_row && main_changed) {
            float new_cross = 0.0f;
            for (uint32_t k = 0; k < ln->count; k++) {
                iui_flex_item_t *it = &items[ln->start + k];
                if (it->final_main > 0.5f && fabsf(it->final_main - inner_w) > 0.5f &&
                    !iui_unit_is_definite(n->layout_hot[it->idx].height_u)) {
                    iui_vec2_t rm = iui_measure_node(env, it->idx, it->final_main, inner_h);
                    it->cross_size = rm.y;
                }
                float ce = it->cross_size + it->mt + it->mb;
                if (ce > new_cross) new_cross = ce;
            }
            ln->cross_size = new_cross;
        }
    }

    /* Single-line cross sizing: match cross_avail, and in non-scroll_x columns never inflate above cross_avail */
    if (line_count == 1u && !wrap) {
        bool has_cross = is_row ? (iui_unit_is_definite(li->height_u) || li->height_u == (uint8_t)IUI_LEN_GROW || cross_avail > 0.0f)
                                : (iui_unit_is_definite(li->width_u)  || li->width_u  == (uint8_t)IUI_LEN_GROW || cross_avail > 0.0f);
        if (!is_row && !scr_x && cross_avail > 0.0f) {
            lines[0].cross_size = cross_avail;
        } else if (has_cross && cross_avail > lines[0].cross_size) {
            lines[0].cross_size = cross_avail;
        }
    }

    float tot_lines_cross = 0.0f;
    for (uint32_t l = 0; l < line_count; l++) {
        tot_lines_cross += lines[l].cross_size + (l > 0u ? cross_gap : 0.0f);
    }

    float cross_cursor = 0.0f;
    float line_extra_gap = cross_gap;
    if (line_count > 1u && cross_avail > tot_lines_cross) {
        float free_c = cross_avail - tot_lines_cross;
        switch (li->align_content) {
            case IUI_CENTER:        cross_cursor = free_c * 0.5f; break;
            case IUI_END:           cross_cursor = free_c; break;
            case IUI_SPACE_BETWEEN: line_extra_gap = cross_gap + free_c / (float)(line_count - 1u); break;
            case IUI_SPACE_AROUND:  line_extra_gap = cross_gap + free_c / (float)line_count; cross_cursor = (free_c / (float)line_count) * 0.5f; break;
            case IUI_SPACE_EVENLY:  line_extra_gap = cross_gap + free_c / (float)(line_count + 1u); cross_cursor = free_c / (float)(line_count + 1u); break;
            default: break;
        }
    }

    float max_content_x = pl;
    float max_content_y = pt;

    for (uint32_t l = 0; l < line_count; l++) {
        iui_flex_line_t *ln = &lines[l];
        float used = ln->count > 1u ? main_gap * (float)(ln->count - 1u) : 0.0f;
        for (uint32_t k = 0; k < ln->count; k++) {
            iui_flex_item_t *it = &items[ln->start + k];
            used += it->final_main + (is_row ? (it->ml + it->mr) : (it->mt + it->mb));
        }
        float free_m = main_avail - used;

        float main_cursor = 0.0f;
        float item_gap    = main_gap;
        if (free_m > 0.0f) {
            switch (li->justify) {
                case IUI_CENTER:        main_cursor = free_m * 0.5f; break;
                case IUI_END:           main_cursor = free_m; break;
                case IUI_SPACE_BETWEEN: if (ln->count > 1u) item_gap = main_gap + free_m / (float)(ln->count - 1u); break;
                case IUI_SPACE_AROUND:  if (ln->count > 0u) { float s = free_m / (float)ln->count; item_gap = main_gap + s; main_cursor = s * 0.5f; } break;
                case IUI_SPACE_EVENLY:  if (ln->count > 0u) { float s = free_m / (float)(ln->count + 1u); item_gap = main_gap + s; main_cursor = s; } break;
                default: break;
            }
        }

        for (uint32_t k = 0; k < ln->count; k++) {
            iui_flex_item_t *it = &items[ln->start + k];
            const iui_layout_hot_t *cli = &n->layout_hot[it->idx];
            iui_align_t al = (cli->align_self != (uint8_t)IUI_ALIGN_AUTO)
                           ? (iui_align_t)cli->align_self : (iui_align_t)li->align_items;

            float m_lead  = is_row ? it->ml : it->mt;
            float m_trail = is_row ? it->mr : it->mb;
            float c_lead  = is_row ? it->mt : it->ml;
            float c_trail = is_row ? it->mb : it->mr;

            float c_size = it->cross_size;
            bool cross_def = is_row ? iui_unit_is_definite(cli->height_u) : iui_unit_is_definite(cli->width_u);
            if (al == IUI_STRETCH && !cross_def) {
                float stretch_t = ln->cross_size - c_lead - c_trail;
                if (stretch_t > 0.0f) {
                    const iui_layout_ext_t *clx = iui_node_layout_ext_ro(ctx, it->idx);
                    c_size = iui_clamp_axis_ext(stretch_t, clx, !is_row, ln->cross_size, env->rem_px);
                }
            } else if (!is_row && !scr_x && !cross_def && cross_avail > 0.0f) {
                float max_c = cross_avail > (c_lead + c_trail) ? (cross_avail - c_lead - c_trail) : 0.0f;
                if (c_size > max_c) {
                    const iui_layout_ext_t *clx = iui_node_layout_ext_ro(ctx, it->idx);
                    c_size = iui_clamp_axis_ext(max_c, clx, true, cross_avail, env->rem_px);
                }
            }

            float c_off = c_lead;
            float rem_c = ln->cross_size - (c_size + c_lead + c_trail);
            if (al == IUI_CENTER)   c_off += rem_c * 0.5f;
            else if (al == IUI_END) c_off += rem_c;

            float cx = is_row ? (x + pl + main_cursor + m_lead - lo->scroll_x)
                              : (x + pl + cross_cursor + c_off - lo->scroll_x);
            float cy = is_row ? (y + pt + cross_cursor + c_off - lo->scroll_y)
                              : (y + pt + main_cursor + m_lead - lo->scroll_y);
            float cw = is_row ? it->final_main : c_size;
            float ch = is_row ? c_size : it->final_main;

            iui_layout_node(env, it->idx, cx, cy, cw, ch, child_clip);

            uint8_t cflags = n->layout_hot[it->idx].flags;
            float ext_w = (scr_x && !(cflags & (IUI_LH_SCROLL_X | IUI_LH_CLIP_OVERFLOW)))
                        ? fmaxf(cw, n->layout_out[it->idx].content_w) : cw;
            float ext_h = (scr_y && !(cflags & (IUI_LH_SCROLL_Y | IUI_LH_CLIP_OVERFLOW)))
                        ? fmaxf(ch, n->layout_out[it->idx].content_h) : ch;
            float right_rel  = (cx + lo->scroll_x - x) + ext_w + it->mr;
            float bottom_rel = (cy + lo->scroll_y - y) + ext_h + it->mb;
            if (right_rel  > max_content_x) max_content_x = right_rel;
            if (bottom_rel > max_content_y) max_content_y = bottom_rel;

            main_cursor += m_lead + it->final_main + m_trail + item_gap;
        }
        cross_cursor += ln->cross_size + line_extra_gap;
    }

    lo->content_w = max_content_x + pr;
    lo->content_h = max_content_y + pb;

    if (items != stack_items) iui_mem_free(&ctx->alloc, items);
    if (lines != stack_lines) iui_mem_free(&ctx->alloc, lines);
}

static void iui_layout_grid_children(iui_solve_env_t *env, uint32_t idx,
                                     float x, float y, float w, float h,
                                     iui_rect_t child_clip) {
    iui_ctx_t *ctx = env->ctx;
    iui_nodes_soa_t *n = &ctx->nodes;
    const iui_layout_hot_t *li = &n->layout_hot[idx];
    const iui_grid_data_t  *gd = iui_node_grid_ro(ctx, idx);
    iui_layout_out_t *lo = &n->layout_out[idx];

    float pt, pr, pb, pl;
    iui_resolve_pad(li, w, h, env->rem_px, &pt, &pr, &pb, &pl);
    pr += lo->gutter_r;
    pb += lo->gutter_b;
    float inner_w = w > (pl + pr) ? (w - pl - pr) : 0.0f;
    float inner_h = h > (pt + pb) ? (h - pt - pb) : 0.0f;
    float gx = iui_val_resolve(li->gap_x_val, li->gap_x_u, inner_w, env->rem_px, 0.0f);
    float gy = iui_val_resolve(li->gap_y_val, li->gap_y_u, inner_h, env->rem_px, 0.0f);

    iui_grid_track_t eff_cols[IUI_GRID_MAX_TRACKS];
    uint32_t ncol = 1u;
    if (gd && gd->grid_auto_fit) {
        uint32_t g_items = 0u;
        for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
            if (n->alive[c] && !iui_env_node_hidden(env, c) &&
                n->layout_hot[c].pos == (uint8_t)IUI_POS_RELATIVE) g_items++;
        }
        float mn = fmaxf(1.0f, iui_track_min_px(gd->grid_auto_fit_track, inner_w, env->rem_px));
        float raw_cols = floorf((inner_w + gx) / fmaxf(1.0f, mn + gx));
        ncol = (isfinite(raw_cols) && raw_cols >= 1.0f) ? (uint32_t)fminf(raw_cols, (float)IUI_GRID_MAX_TRACKS) : 1u;
        if (g_items > 0u && ncol > g_items) ncol = g_items;
        if (ncol < 1u) ncol = 1u;
        if (ncol > IUI_GRID_MAX_TRACKS) ncol = IUI_GRID_MAX_TRACKS;
        if (ncol == 1u && mn > inner_w && inner_w > 0.0f) {
            memset(&eff_cols[0], 0, sizeof(eff_cols[0]));
            eff_cols[0].kind = IUI_TRACK_FR;
            eff_cols[0].val  = 1.0f;
        } else {
            for (uint32_t c = 0; c < ncol; c++) eff_cols[c] = gd->grid_auto_fit_track;
        }
    } else if (gd && gd->grid_col_count > 0u) {
        ncol = gd->grid_col_count;
        memcpy(eff_cols, gd->grid_cols, (size_t)ncol * sizeof(iui_grid_track_t));
    } else {
        eff_cols[0].kind = IUI_TRACK_FR; eff_cols[0].val = 1.0f;
    }

    float col_w[IUI_GRID_MAX_TRACKS];
    float col_x[IUI_GRID_MAX_TRACKS];
    iui_solve_grid_tracks(eff_cols, ncol, inner_w, gx, env->rem_px, col_w);
    float cx_acc = 0.0f;
    for (uint32_t c = 0; c < ncol; c++) {
        col_x[c] = cx_acc;
        cx_acc += col_w[c] + gx;
    }

    typedef struct {
        uint32_t idx;
        uint32_t col;
        uint32_t row;
        uint32_t cspan;
        uint32_t rspan;
        float    cell_w;
        float    meas_h;
    } grid_cell_t;

    uint32_t n_flow = 0u;
    for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
        if (!n->alive[c]) continue;
        if (iui_env_node_hidden(env, c)) {
            iui_layout_clear_hidden_rect(ctx, c);
            continue;
        }
        if (n->layout_hot[c].pos == (uint8_t)IUI_POS_RELATIVE) n_flow++;
    }
    if (n_flow == 0u) {
        lo->content_w = pl + pr;
        lo->content_h = pt + pb;
        return;
    }

    grid_cell_t *cells = (grid_cell_t *)iui_mem_calloc(&ctx->alloc, n_flow, sizeof(grid_cell_t));
    if (!cells) return;

    uint32_t cur_col = 0u, cur_row = 0u, max_row = 0u, ci = 0u;
    for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
        if (!n->alive[c] || iui_env_node_hidden(env, c)) continue;
        if (n->layout_hot[c].pos != (uint8_t)IUI_POS_RELATIVE) continue;
        const iui_layout_hot_t *cli = &n->layout_hot[c];
        uint32_t cspan = cli->grid_col_span > 1u ? cli->grid_col_span : 1u;
        uint32_t rspan = cli->grid_row_span > 1u ? cli->grid_row_span : 1u;
        if (cspan > ncol) cspan = ncol;

        uint32_t col = cli->grid_col_start > 0u ? (cli->grid_col_start - 1u) : cur_col;
        uint32_t row = cli->grid_row_start > 0u ? (cli->grid_row_start - 1u) : cur_row;
        if (cli->grid_col_start == 0u && col + cspan > ncol) {
            col = 0u;
            row++;
        }
        if (col + cspan > ncol) col = ncol - cspan;

        float cw = 0.0f;
        for (uint32_t s = 0; s < cspan; s++) cw += col_w[col + s] + (s > 0u ? gx : 0.0f);
        iui_vec2_t ms = iui_measure_node(env, c, cw, inner_h);

        cells[ci].idx    = c;
        cells[ci].col    = col;
        cells[ci].row    = row;
        cells[ci].cspan  = cspan;
        cells[ci].rspan  = rspan;
        cells[ci].cell_w = cw;
        cells[ci].meas_h = ms.y;
        ci++;

        if (row + rspan > max_row) max_row = row + rspan;
        cur_col = col + cspan;
        cur_row = row;
        if (cur_col >= ncol) { cur_col = 0u; cur_row++; }
    }

    uint8_t gr_cnt = gd ? gd->grid_row_count : 0u;
    uint32_t nrow = max_row > gr_cnt ? max_row : gr_cnt;
    if (nrow == 0u) nrow = 1u;
    float *row_h = (float *)iui_mem_calloc(&ctx->alloc, nrow, sizeof(float));
    float *row_y = (float *)iui_mem_calloc(&ctx->alloc, nrow, sizeof(float));
    if (row_h && row_y) {
        if (gd && gr_cnt > 0u) {
            iui_solve_grid_tracks(gd->grid_rows, gr_cnt, inner_h, gy, env->rem_px, row_h);
        }
        for (uint32_t i = 0; i < ci; i++) {
            if (cells[i].rspan == 1u && cells[i].row < nrow) {
                bool explicit_r = (gd && cells[i].row < gr_cnt &&
                                   gd->grid_rows[cells[i].row].kind != IUI_TRACK_AUTO);
                if (!explicit_r && cells[i].meas_h > row_h[cells[i].row]) {
                    row_h[cells[i].row] = cells[i].meas_h;
                }
            }
        }
        float ry_acc = 0.0f;
        for (uint32_t r = 0; r < nrow; r++) {
            row_y[r] = ry_acc;
            ry_acc += row_h[r] + gy;
        }
        for (uint32_t i = 0; i < ci; i++) {
            float ch = 0.0f;
            for (uint32_t s = 0; s < cells[i].rspan && (cells[i].row + s) < nrow; s++) {
                ch += row_h[cells[i].row + s] + (s > 0u ? gy : 0.0f);
            }
            float gx_pos = x + pl + col_x[cells[i].col] - lo->scroll_x;
            float gy_pos = y + pt + row_y[cells[i].row] - lo->scroll_y;
            iui_layout_node(env, cells[i].idx, gx_pos, gy_pos, cells[i].cell_w, ch, child_clip);
        }
        lo->content_w = pl + pr + (cx_acc > gx ? (cx_acc - gx) : 0.0f);
        lo->content_h = pt + pb + (ry_acc > gy ? (ry_acc - gy) : 0.0f);
    }

    iui_mem_free(&ctx->alloc, row_h);
    iui_mem_free(&ctx->alloc, row_y);
    iui_mem_free(&ctx->alloc, cells);
}

static void iui_layout_node(iui_solve_env_t *env, uint32_t idx, float x, float y,
                            float w, float h, iui_rect_t clip) {
    iui_ctx_t *ctx = env->ctx;
    iui_nodes_soa_t *n = &ctx->nodes;
    const iui_layout_hot_t *li = &n->layout_hot[idx];
    iui_layout_out_t *lo = &n->layout_out[idx];

    if (iui_env_node_hidden(env, idx)) {
        iui_layout_clear_hidden_rect(ctx, idx);
        return;
    }

    /* Incremental dirty-subtree skip: if clean & same size & same placement rem_px, skip or shift O(k)! */
    if (!(n->dirty[idx] & (IUI_DIRTY_LAYOUT | IUI_DIRTY_SUBTREE)) &&
        lo->place_valid &&
        fabsf(lo->rect.w - w) < 0.25f &&
        fabsf(lo->rect.h - h) < 0.25f &&
        fabsf(lo->place_rem_px - env->rem_px) < 0.01f) {
        env->cache_hits++;
        float dx = x - lo->rect.x;
        float dy = y - lo->rect.y;
        if (fabsf(dx) > 0.01f || fabsf(dy) > 0.01f ||
            fabsf(lo->clip_rect.x - clip.x) > 0.01f || fabsf(lo->clip_rect.y - clip.y) > 0.01f ||
            fabsf(lo->clip_rect.w - clip.w) > 0.01f || fabsf(lo->clip_rect.h - clip.h) > 0.01f) {
            iui_shift_subtree(ctx, idx, dx, dy, clip);
        }
        return;
    }

    float    prev_bp_w = env->cur_bp_w;
    iui_bp_t prev_bp   = env->cur_bp;
    env->cur_bp_w = iui_env_scope_w(env, idx);
    env->cur_bp   = (env->cur_bp_w != prev_bp_w)
                  ? iui_breakpoint(&ctx->tokens, env->cur_bp_w)
                  : prev_bp;

    env->visits++;
    lo->rect.x    = x;
    lo->rect.y    = y;
    lo->rect.w    = w;
    lo->rect.h    = h;
    lo->clip_rect = clip;

    iui_rect_t child_clip = clip;
    bool scr_x = (li->flags & IUI_LH_SCROLL_X) != 0u;
    bool scr_y = (li->flags & IUI_LH_SCROLL_Y) != 0u;
    if (scr_x || scr_y || (li->flags & IUI_LH_CLIP_OVERFLOW)) {
        child_clip = iui_rect_intersect(clip, lo->rect);
    }

    /* Clamp scroll before positioning children */
    if (!scr_x) lo->scroll_x = 0.0f;
    if (!scr_y) lo->scroll_y = 0.0f;
    lo->gutter_r = 0.0f;
    lo->gutter_b = 0.0f;

    if (n->first_child[idx] != IUI_INVALID_IDX) {
        if (li->display == IUI_DISPLAY_GRID) {
            iui_layout_grid_children(env, idx, x, y, w, h, child_clip);
        } else {
            iui_layout_flex_children(env, idx, x, y, w, h, child_clip);
        }

        /* Automatic scrollbar gutter reservation when overflowing (bounded <= 2 passes) */
        if ((li->flags & IUI_LH_AUTO_GUTTER) && (scr_y || scr_x)) {
            float pt, pr, pb, pl;
            iui_resolve_pad(li, w, h, env->rem_px, &pt, &pr, &pb, &pl);
            float gutter = fmaxf(14.0f, 0.95f * env->rem_px);
            for (int gp = 0; gp < 2; gp++) {
                float want_r = (scr_y && lo->content_h > h + 1.0f && pr < gutter) ? (gutter - pr) : 0.0f;
                float want_b = (scr_x && lo->content_w > w + 1.0f && pb < gutter) ? (gutter - pb) : 0.0f;
                if (want_r <= lo->gutter_r + 0.25f && want_b <= lo->gutter_b + 0.25f) break;
                if (want_r > lo->gutter_r) lo->gutter_r = want_r;
                if (want_b > lo->gutter_b) lo->gutter_b = want_b;
                if (li->display == IUI_DISPLAY_GRID) {
                    iui_layout_grid_children(env, idx, x, y, w, h, child_clip);
                } else {
                    iui_layout_flex_children(env, idx, x, y, w, h, child_clip);
                }
            }
        }

        /* Clamp scroll after content size is known and shift already-placed flow children */
        float max_sx = lo->content_w > w ? (lo->content_w - w) : 0.0f;
        float max_sy = lo->content_h > h ? (lo->content_h - h) : 0.0f;
        float prev_sx = lo->scroll_x;
        float prev_sy = lo->scroll_y;
        if (lo->scroll_x > max_sx) lo->scroll_x = max_sx;
        if (lo->scroll_y > max_sy) lo->scroll_y = max_sy;
        if (lo->scroll_x < 0.0f)   lo->scroll_x = 0.0f;
        if (lo->scroll_y < 0.0f)   lo->scroll_y = 0.0f;
        if (!lo->scroll_anim_active) {
            lo->scroll_target_x = lo->scroll_x;
            lo->scroll_target_y = lo->scroll_y;
        }
        float clamp_dx = prev_sx - lo->scroll_x;
        float clamp_dy = prev_sy - lo->scroll_y;
        if (fabsf(clamp_dx) > 1e-4f || fabsf(clamp_dy) > 1e-4f) {
            for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
                if (!n->alive[c] || iui_env_node_hidden(env, c)) continue;
                if (n->layout_hot[c].pos != (uint8_t)IUI_POS_RELATIVE) continue;
                iui_shift_subtree(ctx, c, clamp_dx, clamp_dy, child_clip);
            }
        }

        /* Position out-of-flow ABSOLUTE children and queue ANCHORED children */
        for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
            if (!n->alive[c]) continue;
            if (iui_env_node_hidden(env, c)) {
                iui_layout_clear_hidden_rect(ctx, c);
                continue;
            }
            if (n->layout_hot[c].pos == (uint8_t)IUI_POS_ABSOLUTE) {
                const iui_layout_hot_t *cli = &n->layout_hot[c];
                const iui_layout_ext_t *clx = iui_node_layout_ext_ro(ctx, c);
                float ix = clx ? iui_len_resolve(clx->inset_x, w, env->rem_px, 0.0f) : 0.0f;
                float iy = clx ? iui_len_resolve(clx->inset_y, h, env->rem_px, 0.0f) : 0.0f;
                iui_vec2_t cs = iui_measure_node(env, c, w, h);
                float cw = iui_unit_is_definite(cli->width_u)
                         ? iui_val_resolve(cli->width_val, cli->width_u, w, env->rem_px, cs.x) : cs.x;
                float ch = iui_unit_is_definite(cli->height_u)
                         ? iui_val_resolve(cli->height_val, cli->height_u, h, env->rem_px, cs.y) : cs.y;
                bool is_portal_root = (li->flags & IUI_LH_PORTAL_ROOT) != 0u;
                iui_rect_t abs_clip = is_portal_root ? iui_rect_intersect(clip, lo->rect) : child_clip;
                float abs_x = is_portal_root ? (x + ix) : (x + ix - lo->scroll_x);
                float abs_y = is_portal_root ? (y + iy) : (y + iy - lo->scroll_y);
                iui_layout_node(env, c, abs_x, abs_y, cw, ch, abs_clip);
                if (!is_portal_root) {
                    float abs_r = ix + fmaxf(cw, n->layout_out[c].content_w);
                    float abs_b = iy + fmaxf(ch, n->layout_out[c].content_h);
                    if (abs_r > lo->content_w) lo->content_w = abs_r;
                    if (abs_b > lo->content_h) lo->content_h = abs_b;
                }
            } else if (n->layout_hot[c].pos == (uint8_t)IUI_POS_ANCHORED) {
                iui_env_record_anchored(env, c);
            }
        }
    } else {
        lo->content_w = w;
        lo->content_h = h;
    }

    if (n->kind[idx] == IUI_NODE_TEXT) {
        iui_node_content_t *cn = iui_node_content_mut_if(ctx, idx);
        if (cn && cn->overflow == IUI_TEXT_ELLIPSIS) {
            cn->is_truncated = iui_text_node_is_truncated(ctx, idx);
        }
    }

    lo->place_valid  = true;
    lo->place_rem_px = env->rem_px;
    n->dirty[idx] &= (uint8_t)~(IUI_DIRTY_LAYOUT | IUI_DIRTY_SUBTREE);
    env->cur_bp_w = prev_bp_w;
    env->cur_bp   = prev_bp;
}

static void iui_layout_solve_anchored(iui_solve_env_t *env) {
    iui_ctx_t *ctx = env->ctx;
    iui_nodes_soa_t *n = &ctx->nodes;
    iui_rect_t vp = { 0.0f, 0.0f, env->win_w, env->win_h };
    float margin = 8.0f;

    for (uint32_t i = 0; i < env->anchored_count; i++) {
        uint32_t idx = env->anchored_list[i];
        if (!n->alive[idx]) continue;
        float    prev_bp_w = env->cur_bp_w;
        iui_bp_t prev_bp   = env->cur_bp;
        if (ctx->bp_scope_count > 0u) {
            env->cur_bp_w = iui_node_bp_width_idx(ctx, idx);
            env->cur_bp   = iui_breakpoint(&ctx->tokens, env->cur_bp_w);
        }
        const iui_layout_hot_t *li = &n->layout_hot[idx];
        const iui_layout_ext_t *lx = iui_node_layout_ext_ro(ctx, idx);
        uint32_t aidx = 0u;
        iui_rect_t arect = { 0, 0, 0, 0 };
        if (lx && iui_node_resolve(ctx, lx->anchor, &aidx)) {
            arect = n->layout_out[aidx].rect;
        }

        iui_rect_t bounds  = vp;
        iui_rect_t clip_vp = vp;
        bool in_portal = false;
        uint32_t par = n->parent[idx];
        if (par != IUI_INVALID_IDX && n->alive[par] &&
            (n->layout_hot[par].flags & IUI_LH_PORTAL_ROOT) != 0u) {
            iui_rect_t pr = n->layout_out[par].rect;
            if (pr.w >= 1.0f && pr.h >= 1.0f) {
                bounds    = pr;
                clip_vp   = iui_rect_intersect(n->layout_out[par].clip_rect, pr);
                in_portal = true;
            }
        }

        float avail_w = fmaxf(1.0f, bounds.w - margin * 2.0f);
        float avail_h = fmaxf(1.0f, bounds.h - margin * 2.0f);
        iui_vec2_t ms = iui_measure_node(env, idx, avail_w, avail_h);
        float w = iui_clamp_axis_ext(ms.x, lx, true,  bounds.w, env->rem_px);
        float h = iui_clamp_axis_ext(ms.y, lx, false, bounds.h, env->rem_px);
        float off = lx ? lx->anchor_offset_px : 0.0f;
        iui_side_t side = lx ? (iui_side_t)lx->anchor_side : IUI_SIDE_BOTTOM;
        uint8_t a_align = lx ? lx->anchor_align : (uint8_t)IUI_START;
        bool flip_clamp = (li->flags & IUI_LH_FLIP_CLAMP) != 0u;
        if (in_portal && flip_clamp) {
            if (w > avail_w) w = avail_w;
            if (h > avail_h) h = avail_h;
        }

        /* Smart portal/viewport flip if requested */
        float bx0 = bounds.x;
        float by0 = bounds.y;
        float bx1 = bounds.x + bounds.w;
        float by1 = bounds.y + bounds.h;
        if (flip_clamp) {
            if (side == IUI_SIDE_BOTTOM && (arect.y + arect.h + off + h > by1 - margin) &&
                (arect.y - off - h >= by0 + margin)) {
                side = IUI_SIDE_TOP;
            } else if (side == IUI_SIDE_TOP && (arect.y - off - h < by0 + margin) &&
                       (arect.y + arect.h + off + h <= by1 - margin)) {
                side = IUI_SIDE_BOTTOM;
            } else if (side == IUI_SIDE_RIGHT && (arect.x + arect.w + off + w > bx1 - margin) &&
                       (arect.x - off - w >= bx0 + margin)) {
                side = IUI_SIDE_LEFT;
            } else if (side == IUI_SIDE_LEFT && (arect.x - off - w < bx0 + margin) &&
                       (arect.x + arect.w + off + w <= bx1 - margin)) {
                side = IUI_SIDE_RIGHT;
            }
        }

        float px = arect.x, py = arect.y;
        switch (side) {
            case IUI_SIDE_BOTTOM: py = arect.y + arect.h + off; break;
            case IUI_SIDE_TOP:    py = arect.y - h - off; break;
            case IUI_SIDE_RIGHT:  px = arect.x + arect.w + off; break;
            case IUI_SIDE_LEFT:   px = arect.x - w - off; break;
        }

        if (side == IUI_SIDE_BOTTOM || side == IUI_SIDE_TOP) {
            if (a_align == (uint8_t)IUI_CENTER)   px = arect.x + (arect.w - w) * 0.5f;
            else if (a_align == (uint8_t)IUI_END) px = arect.x + arect.w - w;
        } else {
            if (a_align == (uint8_t)IUI_CENTER)   py = arect.y + (arect.h - h) * 0.5f;
            else if (a_align == (uint8_t)IUI_END) py = arect.y + arect.h - h;
        }

        if (flip_clamp) {
            float min_x = bx0 + margin;
            float min_y = by0 + margin;
            float max_x = bx1 - w - margin;
            float max_y = by1 - h - margin;
            px = iui_clampf(px, min_x, max_x > min_x ? max_x : min_x);
            py = iui_clampf(py, min_y, max_y > min_y ? max_y : min_y);
        }

        n->dirty[idx] |= IUI_DIRTY_LAYOUT;
        iui_layout_node(env, idx, px, py, w, h, clip_vp);
        env->cur_bp_w = prev_bp_w;
        env->cur_bp   = prev_bp;
    }
}

/* ==================== Scope-Owned Post-Layout Geometry Observers ==================== */

static void iui_layout_obs_release_idx(iui_ctx_t *ctx, uint32_t idx) {
    iui_layout_obs_pool_t *p = &ctx->layout_obs;
    if (idx >= p->count) return;
    iui_layout_obs_rec_t *r = &p->items[idx];
    if (!r->alive) return;

    uint32_t sidx = r->owner_scope;
    if (sidx != IUI_INVALID_IDX && sidx < ctx->scopes.count) {
        uint32_t *pp = &ctx->scopes.first_layout_obs[sidx];
        while (*pp != IUI_INVALID_IDX) {
            if (*pp == idx) {
                *pp = r->scope_next;
                break;
            }
            pp = &p->items[*pp].scope_next;
        }
    }

    r->alive       = false;
    r->generation  = iui_gen_next(r->generation);
    r->owner_scope = IUI_INVALID_IDX;
    r->scope_next  = IUI_INVALID_IDX;
    r->node        = IUI_NODE_NULL;
    r->cb          = NULL;
    r->ud          = NULL;
    r->has_fired   = false;
    if (p->alive_count > 0u) p->alive_count--;

    if (p->free_count >= p->free_cap) {
        uint32_t ncap = p->free_cap ? (p->free_cap * 2u) : 16u;
        uint32_t *nf = (uint32_t *)iui_mem_realloc(
            &ctx->alloc, p->free_stack, (size_t)ncap * sizeof(uint32_t));
        if (nf) { p->free_stack = nf; p->free_cap = ncap; }
    }
    if (p->free_count < p->free_cap) p->free_stack[p->free_count++] = idx;
}

void iui_node_on_layout(iui_ctx_t *ctx, iui_node_t node, iui_layout_cb_t cb, void *ud) {
    if (!ctx || !cb || !iui_node_is_alive(ctx, node)) return;
    uint32_t sidx = IUI_INVALID_IDX;
    if (!iui_scope_resolve(ctx, iui_scope_current(ctx), &sidx)) sidx = IUI_INVALID_IDX;

    iui_layout_obs_pool_t *p = &ctx->layout_obs;
    uint32_t idx = 0u;
    if (p->free_count > 0u) {
        idx = p->free_stack[--p->free_count];
    } else {
        if (p->count >= p->cap) {
            uint32_t ncap = p->cap ? (p->cap * 2u) : 16u;
            if (ncap > IUI_HANDLE_MAX_SLOTS) return;
            iui_layout_obs_rec_t *ni = (iui_layout_obs_rec_t *)iui_mem_realloc(
                &ctx->alloc, p->items, (size_t)ncap * sizeof(iui_layout_obs_rec_t));
            if (!ni) return;
            memset(ni + p->cap, 0, (size_t)(ncap - p->cap) * sizeof(iui_layout_obs_rec_t));
            for (uint32_t k = p->cap; k < ncap; k++) {
                ni[k].generation  = 1u;
                ni[k].owner_scope = IUI_INVALID_IDX;
                ni[k].scope_next  = IUI_INVALID_IDX;
            }
            p->items = ni;
            p->cap   = ncap;
        }
        idx = p->count++;
    }

    iui_layout_obs_rec_t *r = &p->items[idx];
    uint16_t gen = r->generation ? r->generation : 1u;
    r->alive       = true;
    r->generation  = gen;
    r->owner_scope = sidx;
    r->scope_next  = (sidx != IUI_INVALID_IDX) ? ctx->scopes.first_layout_obs[sidx] : IUI_INVALID_IDX;
    r->node        = node;
    r->cb          = cb;
    r->ud          = ud;
    r->last_rect   = (iui_rect_t){ 0.0f, 0.0f, 0.0f, 0.0f };
    r->has_fired   = false;
    if (sidx != IUI_INVALID_IDX) ctx->scopes.first_layout_obs[sidx] = idx;
    p->alive_count++;
}

void iui_layout_cancel_scope_obs(iui_ctx_t *ctx, uint32_t scope_idx) {
    if (!ctx || scope_idx >= ctx->scopes.count) return;
    uint32_t cur = ctx->scopes.first_layout_obs[scope_idx];
    ctx->scopes.first_layout_obs[scope_idx] = IUI_INVALID_IDX;
    while (cur != IUI_INVALID_IDX) {
        uint32_t next = ctx->layout_obs.items[cur].scope_next;
        ctx->layout_obs.items[cur].owner_scope = IUI_INVALID_IDX;
        ctx->layout_obs.items[cur].scope_next  = IUI_INVALID_IDX;
        iui_layout_obs_release_idx(ctx, cur);
        cur = next;
    }
}

void iui_layout_cancel_node_obs(iui_ctx_t *ctx, iui_node_t node) {
    if (!ctx || ctx->layout_obs.alive_count == 0u || iui_node_is_null(node)) return;
    iui_layout_obs_pool_t *p = &ctx->layout_obs;
    for (uint32_t i = 0u; i < p->count; i++) {
        if (p->items[i].alive && iui_node_eq(p->items[i].node, node)) {
            iui_layout_obs_release_idx(ctx, i);
            if (p->alive_count == 0u) break;
        }
    }
}

void iui_layout_shutdown_ctx(iui_ctx_t *ctx) {
    if (!ctx) return;
    iui_mem_free(&ctx->alloc, ctx->layout_obs.items);
    iui_mem_free(&ctx->alloc, ctx->layout_obs.free_stack);
    memset(&ctx->layout_obs, 0, sizeof(ctx->layout_obs));
    ctx->in_layout_obs_notify = false;
}

typedef struct {
    uint32_t idx;
    uint16_t gen;
} iui_layout_obs_snap_t;

static void iui_layout_notify_observers(iui_ctx_t *ctx, uint32_t widx) {
    iui_layout_obs_pool_t *p = &ctx->layout_obs;
    if (p->alive_count == 0u) return;

    iui_layout_obs_snap_t stack_snap[64];
    iui_layout_obs_snap_t *snap = stack_snap;
    uint32_t snap_cnt = 0u, snap_cap = 64u;

    for (uint32_t i = 0u; i < p->count; i++) {
        if (!p->items[i].alive) continue;
        uint32_t nidx = 0u;
        if (!iui_node_resolve(ctx, p->items[i].node, &nidx)) continue;
        if (ctx->nodes.window_idx[nidx] != (uint16_t)widx) continue;
        if (snap_cnt >= snap_cap) {
            uint32_t ncap = snap_cap * 2u;
            iui_layout_obs_snap_t *ns = (iui_layout_obs_snap_t *)iui_mem_realloc(
                &ctx->alloc, snap == stack_snap ? NULL : snap,
                (size_t)ncap * sizeof(iui_layout_obs_snap_t));
            if (!ns) break;
            if (snap == stack_snap) memcpy(ns, stack_snap, sizeof(stack_snap));
            snap     = ns;
            snap_cap = ncap;
        }
        snap[snap_cnt].idx = i;
        snap[snap_cnt].gen = p->items[i].generation;
        snap_cnt++;
    }

    for (uint32_t s = 0u; s < snap_cnt; s++) {
        uint32_t oi = snap[s].idx;
        if (oi >= p->count) continue;
        iui_layout_obs_rec_t *r = &p->items[oi];
        if (!r->alive || r->generation != snap[s].gen || !r->cb) continue;

        uint32_t nidx = 0u;
        if (!iui_node_resolve(ctx, r->node, &nidx)) {
            iui_layout_obs_release_idx(ctx, oi);
            continue;
        }
        if (ctx->nodes.window_idx[nidx] != (uint16_t)widx) continue;

        iui_rect_t cur = ctx->nodes.layout_out[nidx].rect;
        bool fire = false;
        if (!r->has_fired) {
            fire = (cur.w > 0.0f || cur.h > 0.0f);
        } else {
            fire = (fabsf(cur.x - r->last_rect.x) > 0.5f ||
                    fabsf(cur.y - r->last_rect.y) > 0.5f ||
                    fabsf(cur.w - r->last_rect.w) > 0.5f ||
                    fabsf(cur.h - r->last_rect.h) > 0.5f);
        }
        if (!fire) continue;

        r->last_rect = cur;
        r->has_fired = true;
        iui_node_t      nd = r->node;
        iui_layout_cb_t cb = r->cb;
        void           *ud = r->ud;
        cb(ctx, nd, cur, ud);
    }

    if (snap != stack_snap) iui_mem_free(&ctx->alloc, snap);
}

/* ==================== Public Layout API ==================== */

static void iui_layout_invalidate_text_caches(iui_ctx_t *ctx) {
    if (!ctx) return;
    for (uint32_t i = 0u; i < ctx->nodes.count; i++) {
        if (!ctx->nodes.alive[i]) continue;
        ctx->nodes.layout_out[i].measure_valid = false;
        ctx->nodes.layout_out[i].place_valid   = false;
        if (ctx->nodes.kind[i] == IUI_NODE_TEXT) {
            iui_node_mark_dirty(ctx, iui_node_from_idx(ctx, i), IUI_DIRTY_LAYOUT);
        }
    }
}

void iui_layout_set_measurer_w(iui_ctx_t *ctx, iui_measure_text_w_fn fn, void *ud) {
    if (!ctx) return;
    ctx->measure_text_w  = fn;
    ctx->measure_text    = NULL;
    ctx->measure_advance = NULL;
    ctx->measure_text_ud = ud;
    iui_layout_invalidate_text_caches(ctx);
}

void iui_layout_set_measurer(iui_ctx_t *ctx, iui_measure_text_fn fn, void *ud) {
    if (!ctx) return;
    ctx->measure_text    = fn;
    ctx->measure_text_w  = NULL;
    ctx->measure_advance = NULL;
    ctx->measure_text_ud = ud;
    iui_layout_invalidate_text_caches(ctx);
}

bool iui_layout_solve(iui_ctx_t *ctx, iui_win_t win) {
    uint32_t widx = 0u, ridx = 0u;
    if (!iui_win_resolve(ctx, win, &widx)) return false;
    if (!iui_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return false;

    /* ZERO layout work when only paint-dirty (or completely clean)! */
    if (!(ctx->nodes.dirty[ridx] & (IUI_DIRTY_LAYOUT | IUI_DIRTY_SUBTREE))) {
        ctx->layout_stats.layout_node_visits = 0u;
        return false;
    }

    iui_solve_env_t env;
    memset(&env, 0, sizeof(env));
    env.ctx      = ctx;
    env.rem_px   = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    env.win_w    = ctx->wins.w[widx];
    env.win_h    = ctx->wins.h[widx];
    env.cur_bp_w = env.win_w;
    env.cur_bp   = iui_breakpoint(&ctx->tokens, env.win_w);

    iui_rect_t vp = { 0.0f, 0.0f, env.win_w, env.win_h };
    iui_layout_node(&env, ridx, 0.0f, 0.0f, env.win_w, env.win_h, vp);
    if (env.anchored_count > 0u) iui_layout_solve_anchored(&env);

    /* Fire scope-owned post-layout observers whose geometry changed; allow at most
     * ONE bounded convergence re-solve so virtualized editors/lists populate frame 1. */
    if (!ctx->in_layout_obs_notify && ctx->layout_obs.alive_count > 0u) {
        ctx->in_layout_obs_notify = true;
        iui_layout_notify_observers(ctx, widx);
        if (iui_win_resolve(ctx, win, &widx) &&
            iui_node_resolve(ctx, ctx->wins.root[widx], &ridx) &&
            (ctx->nodes.dirty[ridx] & (IUI_DIRTY_LAYOUT | IUI_DIRTY_SUBTREE))) {
            env.anchored_count = 0u;
            iui_layout_node(&env, ridx, 0.0f, 0.0f, env.win_w, env.win_h, vp);
            if (env.anchored_count > 0u) iui_layout_solve_anchored(&env);
            iui_layout_notify_observers(ctx, widx);
        }
        ctx->in_layout_obs_notify = false;
    }

    iui_mem_free(&ctx->alloc, env.anchored_list);

    ctx->layout_stats.layout_pass_count++;
    ctx->layout_stats.layout_node_visits = env.visits;
    ctx->layout_stats.total_node_visits += env.visits;
    ctx->layout_stats.cache_hits        += env.cache_hits;
    if (ctx->trace_enabled) {
        iui_trace_record(ctx, IUI_TRACE_LAYOUT_SOLVE, win.raw,
                         env.visits, env.cache_hits, ctx->layout_stats.layout_pass_count);
    }
    return true;
}

iui_layout_stats_t iui_layout_stats(const iui_ctx_t *ctx) {
    iui_layout_stats_t z = { 0, 0, 0, 0 };
    return ctx ? ctx->layout_stats : z;
}

uint32_t iui_layout_pass_count(const iui_ctx_t *ctx) {
    return ctx ? (uint32_t)ctx->layout_stats.layout_pass_count : 0u;
}

void iui_layout_stats_reset(iui_ctx_t *ctx) {
    if (ctx) memset(&ctx->layout_stats, 0, sizeof(ctx->layout_stats));
}

bool iui_sb_compute_geom(const iui_ctx_t *ctx, uint32_t idx, bool horiz,
                         iui_rect_t *out_track, iui_rect_t *out_thumb) {
    if (!ctx || idx >= ctx->nodes.count || !ctx->nodes.alive[idx]) return false;
    const iui_layout_hot_t *li = &ctx->nodes.layout_hot[idx];
    const iui_layout_out_t *lo = &ctx->nodes.layout_out[idx];
    if (horiz) {
        if (!(li->flags & IUI_LH_SCROLL_X) || lo->content_w <= lo->rect.w + 1.0f || lo->rect.w < 24.0f || lo->rect.h < 16.0f) {
            return false;
        }
        /* Single-line text inputs pan smoothly with the caret/drag instead of overlaying a scrollbar pill */
        if (!(li->flags & IUI_LH_SCROLL_Y) &&
            iui_node_a11y_role(ctx, idx) == IUI_A11Y_ROLE_TEXTBOX) {
            return false;
        }
        bool has_v = (li->flags & IUI_LH_SCROLL_Y) && lo->content_h > lo->rect.h + 1.0f;
        float pad = 3.0f;
        float bar_h = 10.0f;
        float tx = lo->rect.x + pad;
        float tw = lo->rect.w - pad * 2.0f - (has_v ? 10.0f : 0.0f);
        if (tw < 20.0f) return false;
        float ty = lo->rect.y + lo->rect.h - bar_h - 1.0f;
        float ratio = iui_clampf(lo->rect.w / lo->content_w, 0.05f, 1.0f);
        float thumb_w = fmaxf(28.0f, tw * ratio);
        if (thumb_w > tw) thumb_w = tw;
        float max_s = lo->content_w - lo->rect.w;
        float frac  = max_s > 1e-3f ? iui_clampf(lo->scroll_x / max_s, 0.0f, 1.0f) : 0.0f;
        float thumb_x = tx + frac * (tw - thumb_w);
        if (out_track) *out_track = (iui_rect_t){ tx, ty, tw, bar_h };
        if (out_thumb) *out_thumb = (iui_rect_t){ thumb_x, ty, thumb_w, bar_h };
        return true;
    } else {
        if (!(li->flags & IUI_LH_SCROLL_Y) || lo->content_h <= lo->rect.h + 1.0f || lo->rect.h < 24.0f || lo->rect.w < 16.0f) {
            return false;
        }
        bool has_h = (li->flags & IUI_LH_SCROLL_X) && lo->content_w > lo->rect.w + 1.0f;
        float pad = 3.0f;
        float bar_w = 10.0f;
        float ty = lo->rect.y + pad;
        float th = lo->rect.h - pad * 2.0f - (has_h ? 10.0f : 0.0f);
        if (th < 20.0f) return false;
        float tx = lo->rect.x + lo->rect.w - bar_w - 1.0f;
        float ratio = iui_clampf(lo->rect.h / lo->content_h, 0.05f, 1.0f);
        float thumb_h = fmaxf(28.0f, th * ratio);
        if (thumb_h > th) thumb_h = th;
        float max_s = lo->content_h - lo->rect.h;
        float frac  = max_s > 1e-3f ? iui_clampf(lo->scroll_y / max_s, 0.0f, 1.0f) : 0.0f;
        float thumb_y = ty + frac * (th - thumb_h);
        if (out_track) *out_track = (iui_rect_t){ tx, ty, bar_w, th };
        if (out_thumb) *out_thumb = (iui_rect_t){ tx, thumb_y, bar_w, thumb_h };
        return true;
    }
}

bool iui_scroll_apply_offset(iui_ctx_t *ctx, uint32_t idx, float nx, float ny, bool sync_target) {
    if (!ctx || idx >= ctx->nodes.count || !ctx->nodes.alive[idx]) return false;
    const iui_layout_hot_t *li = &ctx->nodes.layout_hot[idx];
    iui_layout_out_t *lo = &ctx->nodes.layout_out[idx];
    float max_x = lo->content_w > lo->rect.w ? (lo->content_w - lo->rect.w) : 0.0f;
    float max_y = lo->content_h > lo->rect.h ? (lo->content_h - lo->rect.h) : 0.0f;
    nx = (li->flags & IUI_LH_SCROLL_X) ? iui_clampf(nx, 0.0f, max_x) : 0.0f;
    ny = (li->flags & IUI_LH_SCROLL_Y) ? iui_clampf(ny, 0.0f, max_y) : 0.0f;
    if (sync_target) {
        lo->scroll_target_x = nx;
        lo->scroll_target_y = ny;
        if (lo->scroll_anim_active) {
            lo->scroll_anim_active = false;
            if (ctx->active_scroll_anims > 0u) ctx->active_scroll_anims--;
        }
    }
    float ddx = lo->scroll_x - nx;
    float ddy = lo->scroll_y - ny;
    if (fabsf(ddx) < 1e-4f && fabsf(ddy) < 1e-4f) return false;

    lo->scroll_x = nx;
    lo->scroll_y = ny;

    /* Zero-layout-cost O(children) translation: shift flow & non-portal absolute children directly! */
    bool is_portal_root = (li->flags & IUI_LH_PORTAL_ROOT) != 0u;
    iui_rect_t child_clip = iui_rect_intersect(lo->clip_rect, lo->rect);
    for (uint32_t c = ctx->nodes.first_child[idx]; c != IUI_INVALID_IDX; c = ctx->nodes.next_sib[c]) {
        if (!ctx->nodes.alive[c] || iui_node_is_display_hidden(ctx, c)) continue;
        uint8_t cpos = ctx->nodes.layout_hot[c].pos;
        if (cpos == (uint8_t)IUI_POS_RELATIVE ||
            (cpos == (uint8_t)IUI_POS_ABSOLUTE && !is_portal_root)) {
            iui_shift_subtree(ctx, c, ddx, ddy, child_clip);
        }
    }

    iui_node_t h = iui_node_from_idx(ctx, idx);
    iui_node_mark_dirty(ctx, h, IUI_DIRTY_PAINT);

    /* Notify attached scroll listeners (virtualized lists, code editors) cleanly */
    if (ctx->nodes.ev_head[idx] != IUI_INVALID_IDX) {
        iui_ev_t sev;
        memset(&sev, 0, sizeof(sev));
        sev.type             = IUI_EV_SCROLL;
        sev.target           = h;
        sev.dx               = -ddx;
        sev.dy               = -ddy;
        iui_event_dispatch(ctx, &sev);
    }
    return true;
}

bool iui_scroll_by(iui_ctx_t *ctx, iui_node_t node, float dx, float dy) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return false;
    const iui_layout_out_t *lo = &ctx->nodes.layout_out[idx];
    return iui_scroll_apply_offset(ctx, idx, lo->scroll_x + dx, lo->scroll_y + dy, true);
}

bool iui_scroll_by_smooth(iui_ctx_t *ctx, iui_node_t node, float dx, float dy) {
    uint32_t idx = 0u;
    if (!iui_node_resolve(ctx, node, &idx)) return false;
    const iui_layout_hot_t *li = &ctx->nodes.layout_hot[idx];
    iui_layout_out_t *lo = &ctx->nodes.layout_out[idx];
    float max_x = lo->content_w > lo->rect.w ? (lo->content_w - lo->rect.w) : 0.0f;
    float max_y = lo->content_h > lo->rect.h ? (lo->content_h - lo->rect.h) : 0.0f;

    float base_x = lo->scroll_anim_active ? lo->scroll_target_x : lo->scroll_x;
    float base_y = lo->scroll_anim_active ? lo->scroll_target_y : lo->scroll_y;
    float tx = (li->flags & IUI_LH_SCROLL_X) ? iui_clampf(base_x + dx, 0.0f, max_x) : 0.0f;
    float ty = (li->flags & IUI_LH_SCROLL_Y) ? iui_clampf(base_y + dy, 0.0f, max_y) : 0.0f;
    if (fabsf(tx - base_x) < 1e-4f && fabsf(ty - base_y) < 1e-4f &&
        fabsf(tx - lo->scroll_x) < 1e-4f && fabsf(ty - lo->scroll_y) < 1e-4f) {
        return false;
    }
    if (ctx->calm_motion) {
        return iui_scroll_apply_offset(ctx, idx, tx, ty, true);
    }
    lo->scroll_target_x = tx;
    lo->scroll_target_y = ty;
    if (!lo->scroll_anim_active) {
        lo->scroll_anim_active = true;
        ctx->active_scroll_anims++;
    }
    /* Immediate crisp first-frame impulse (28% of delta) so scroll feels instant at 144Hz */
    float ix = lo->scroll_x + (tx - lo->scroll_x) * 0.28f;
    float iy = lo->scroll_y + (ty - lo->scroll_y) * 0.28f;
    (void)iui_scroll_apply_offset(ctx, idx, ix, iy, false);
    return true;
}

bool iui_scroll_tick_all(iui_ctx_t *ctx, float dt_sec) {
    if (!ctx || ctx->active_scroll_anims == 0u) return false;
    if (dt_sec <= 0.0f) dt_sec = 1.0f / 144.0f;
    if (dt_sec > 0.05f) dt_sec = 0.05f;
    /* Exponential 144Hz critical damping (tau ~= 55ms -> silky smooth without floaty tail) */
    float alpha = 1.0f - expf(-18.0f * dt_sec);
    uint32_t still_active = 0u;

    for (uint32_t i = 0u; i < ctx->nodes.count; i++) {
        if (!ctx->nodes.alive[i]) continue;
        iui_layout_out_t *lo = &ctx->nodes.layout_out[i];
        if (!lo->scroll_anim_active) continue;
        if (ctx->calm_motion) {
            (void)iui_scroll_apply_offset(ctx, i, lo->scroll_target_x, lo->scroll_target_y, true);
            continue;
        }
        float rem_x = lo->scroll_target_x - lo->scroll_x;
        float rem_y = lo->scroll_target_y - lo->scroll_y;
        if (!isfinite(rem_x) || !isfinite(rem_y) || (fabsf(rem_x) <= 0.35f && fabsf(rem_y) <= 0.35f)) {
            (void)iui_scroll_apply_offset(ctx, i, lo->scroll_target_x, lo->scroll_target_y, true);
        } else {
            float nx = lo->scroll_x + rem_x * alpha;
            float ny = lo->scroll_y + rem_y * alpha;
            (void)iui_scroll_apply_offset(ctx, i, nx, ny, false);
            still_active++;
        }
    }
    ctx->active_scroll_anims = still_active;
    return still_active > 0u;
}

void iui_scroll_into_view(iui_ctx_t *ctx, iui_node_t scroll_node, iui_node_t target_node) {
    uint32_t sidx = 0u, tidx = 0u;
    if (!iui_node_resolve(ctx, scroll_node, &sidx) ||
        !iui_node_resolve(ctx, target_node, &tidx)) return;
    iui_rect_t sr = ctx->nodes.layout_out[sidx].rect;
    iui_rect_t tr = ctx->nodes.layout_out[tidx].rect;
    float dy = 0.0f;
    if (tr.y < sr.y) dy = tr.y - sr.y;
    else if (tr.y + tr.h > sr.y + sr.h) dy = (tr.y + tr.h) - (sr.y + sr.h);
    if (fabsf(dy) > 0.5f) iui_scroll_by(ctx, scroll_node, 0.0f, dy);
}

bool iui_node_scroll_into_view(iui_ctx_t *ctx, iui_node_t target_node, float *out_scroll_y) {
    uint32_t tidx = 0u;
    if (!iui_node_resolve(ctx, target_node, &tidx)) return false;
    float last_sy = 0.0f;
    uint32_t anc = ctx->nodes.parent[tidx];
    int guard = 0;
    while (anc != IUI_INVALID_IDX && guard++ < 128) {
        const iui_layout_hot_t *ali = &ctx->nodes.layout_hot[anc];
        const iui_layout_out_t *alo = &ctx->nodes.layout_out[anc];
        if (ali->flags & (IUI_LH_SCROLL_Y | IUI_LH_SCROLL_X)) {
            iui_rect_t sr = alo->rect;
            iui_rect_t tr = ctx->nodes.layout_out[tidx].rect;
            if (sr.w <= 0.5f || sr.h <= 0.5f || (tr.w <= 0.5f && tr.h <= 0.5f)) {
                anc = ctx->nodes.parent[anc];
                continue;
            }
            float nx = alo->scroll_x;
            float ny = alo->scroll_y;
            if ((ali->flags & IUI_LH_SCROLL_Y) && alo->content_h > sr.h + 0.5f) {
                float margin_top = sr.y + 8.0f;
                float margin_bot = sr.y + sr.h - 8.0f;
                bool spans_vp = (tr.y <= margin_top && (tr.y + tr.h) >= margin_bot);
                if (!spans_vp && (tr.y < margin_top || (tr.y + tr.h) > margin_bot)) {
                    /* Frame target cleanly in the upper-middle (~35% from top of viewport) */
                    float desired_y = sr.y + sr.h * 0.35f - tr.h * 0.5f;
                    if (desired_y < sr.y + 12.0f) desired_y = sr.y + 12.0f;
                    ny = alo->scroll_y + (tr.y - desired_y);
                }
            }
            if ((ali->flags & IUI_LH_SCROLL_X) && alo->content_w > sr.w + 0.5f) {
                bool spans_vp_x = (tr.x <= sr.x + 8.0f && (tr.x + tr.w) >= sr.x + sr.w - 8.0f);
                if (!spans_vp_x && (tr.x < sr.x + 8.0f || (tr.x + tr.w) > sr.x + sr.w - 8.0f)) {
                    float desired_x = sr.x + sr.w * 0.35f - tr.w * 0.5f;
                    if (desired_x < sr.x + 12.0f) desired_x = sr.x + 12.0f;
                    nx = alo->scroll_x + (tr.x - desired_x);
                }
            }
            (void)iui_scroll_apply_offset(ctx, anc, nx, ny, true);
            last_sy = ctx->nodes.layout_out[anc].scroll_y;
        }
        anc = ctx->nodes.parent[anc];
    }
    if (out_scroll_y) *out_scroll_y = last_sy;
    return true;
}

static void iui_find_primary_scroll_rec(const iui_ctx_t *ctx, uint32_t idx,
                                        uint32_t *best_idx, float *best_score) {
    const iui_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || iui_node_is_display_hidden(ctx, idx)) return;
    if (iui_node_a11y_states(ctx, idx) & IUI_A11Y_STATE_HIDDEN) return;
    const iui_layout_hot_t *li = &n->layout_hot[idx];
    const iui_layout_out_t *lo = &n->layout_out[idx];
    if ((li->flags & IUI_LH_SCROLL_Y) && lo->rect.w > 10.0f && lo->rect.h > 10.0f) {
        float max_y = lo->content_h > lo->rect.h ? (lo->content_h - lo->rect.h) : 0.0f;
        if (max_y > 1.0f) {
            float area = lo->rect.w * lo->rect.h;
            if (area > *best_score) {
                *best_score = area;
                *best_idx   = idx;
            }
        }
    }
    for (uint32_t c = n->first_child[idx]; c != IUI_INVALID_IDX; c = n->next_sib[c]) {
        iui_find_primary_scroll_rec(ctx, c, best_idx, best_score);
    }
}

iui_node_t iui_find_primary_scroll_y(const iui_ctx_t *ctx, iui_win_t win) {
    uint32_t widx = 0u, ridx = 0u;
    if (!iui_win_resolve(ctx, win, &widx)) return IUI_NODE_NULL;
    if (!iui_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return IUI_NODE_NULL;
    uint32_t best = IUI_INVALID_IDX;
    float best_score = 0.0f;
    iui_find_primary_scroll_rec(ctx, ridx, &best, &best_score);
    return best == IUI_INVALID_IDX ? IUI_NODE_NULL : iui_node_from_idx(ctx, best);
}
