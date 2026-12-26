#include "ig_internal.h"

#include <math.h>
#include <string.h>

uint32_t g_ig_baseline_hooks_registered = 0u;
uint32_t g_ig_typo_ext_registered       = 0u;

/* ==================== Fallback Pure-C11 Text Measurer ==================== */

static float ig_weight_width_scale(uint8_t weight, bool monospace) {
    if (monospace || weight == 0u) return 1.0f;
    if (weight == 1u) return 1.03f; /* Medium 500 (H3) */
    if (weight == 2u) return 1.06f; /* SemiBold 600 (H2) */
    return 1.09f;                   /* Bold 700 (H1 / Display) */
}

static size_t ig_utf8_count_cps(const char *s, size_t len) {
    size_t cps = 0u;
    for (size_t i = 0u; i < len; i++) {
        if (((uint8_t)s[i] & 0xC0u) != 0x80u) cps++;
    }
    return cps;
}

static ig_vec2_t ig_default_measure_text_ex(const char *text, size_t len, float font_px,
                                            bool monospace, uint8_t weight,
                                            uint8_t flags, float ls_em) {
    ls_em = g_ig_typo_ext_registered ? ig_clamp_letter_spacing_em(ls_em) : 0.0f;
    float fpx = font_px > 1.0f ? font_px : 14.0f;
    float line_h = ceilf(fpx * 1.38f);
    if (!text || len == 0u) {
        ig_vec2_t z = { 0.0f, line_h };
        return z;
    }
    /* Uniform digit/glyph advance guarantees tabular_nums digits '0'..'9' measure identically */
    float adv = fpx * (monospace ? 0.60f : 0.56f) * ig_weight_width_scale(weight, monospace);
    float cur_w = 0.0f;
    float max_line_w = 0.0f;
    uint32_t line_cps = 0u;
    uint32_t lines = 1u;
    for (size_t i = 0u; i < len; i++) {
        if (text[i] == '\n') {
            if (line_cps > 1u && ls_em != 0.0f) {
                cur_w = fmaxf(0.0f, cur_w + (float)(line_cps - 1u) * ls_em * fpx);
            }
            if (cur_w > max_line_w) max_line_w = cur_w;
            cur_w = 0.0f;
            line_cps = 0u;
            lines++;
        } else if (((uint8_t)text[i] & 0xC0u) != 0x80u) {
            cur_w += adv;
            line_cps++;
        }
    }
    if (line_cps > 1u && ls_em != 0.0f) {
        cur_w = fmaxf(0.0f, cur_w + (float)(line_cps - 1u) * ls_em * fpx);
    }
    if (cur_w > max_line_w) max_line_w = cur_w;
    bool exact_adv = (flags & IG_TEXT_MEAS_EXACT_ADVANCE) != 0u;
    ig_vec2_t out = { exact_adv ? max_line_w : ceilf(max_line_w), (float)lines * line_h };
    return out;
}

uint8_t ig_type_role_weight(ig_type_role_t role) {
    switch (role) {
        case IG_TYPE_DISPLAY:
        case IG_TYPE_H1:      return 3u; /* Bold 700 */
        case IG_TYPE_H2:      return 2u; /* SemiBold 600 */
        case IG_TYPE_H3:      return 1u; /* Medium 500 */
        default:               return 0u; /* Regular 400 */
    }
}

const ig_text_span_t *ig_layout_span_at(const ig_text_span_t *spans, uint32_t span_count,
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

float ig_layout_measure_run_exact_ex(const ig_ctx_t *ctx, const char *s, size_t len,
                                     float fpx, bool mono, uint8_t wt,
                                     uint8_t flags, float ls_em) {
    if (!s || len == 0u) return 0.0f;
    ls_em = g_ig_typo_ext_registered ? ig_clamp_letter_spacing_em(ls_em) : 0.0f;
    if (!g_ig_typo_ext_registered) flags = 0u;
    if (g_ig_typo_ext_registered && ctx && ctx->measure_text_ex && (flags != 0u || ls_em != 0.0f || wt != 0u)) {
        ig_text_meas_opts_t opts = {
            .weight = wt,
            .flags = (uint8_t)(flags | IG_TEXT_MEAS_EXACT_ADVANCE),
            .letter_spacing_em = ls_em,
            .monospace = mono,
            .wrap = false,
        };
        return ctx->measure_text_ex(s, len, fpx, &opts, 1e6f, ctx->measure_text_ud).x;
    }
    float base_w = 0.0f;
    if (wt == 0u || mono) {
        base_w = ig_measure_advance_px(ctx, s, len, fpx, mono);
    } else if (ctx && ctx->measure_text_w) {
        float w = ctx->measure_text_w(s, len, fpx, mono, wt, false, 1e6f, ctx->measure_text_ud).x;
        base_w = w > 1.0f ? (w - 1.0f) : w;
    } else {
        base_w = ig_measure_advance_px(ctx, s, len, fpx, mono) * ig_weight_width_scale(wt, mono);
    }
    if (ls_em != 0.0f) {
        size_t cps = ig_utf8_count_cps(s, len);
        if (cps > 1u) {
            base_w = fmaxf(0.0f, base_w + (float)(cps - 1u) * ig_text_track_step_px(ctx, fpx, ls_em));
        }
    }
    return base_w;
}

static float ig_layout_measure_spanned_range_ex(const ig_ctx_t *ctx, const char *txt,
                                                const ig_text_span_t *spans, uint32_t span_count,
                                                float fpx, bool base_mono, uint8_t base_wt,
                                                uint8_t flags, float ls_em,
                                                uint32_t r0, uint32_t r1) {
    ls_em = g_ig_typo_ext_registered ? ig_clamp_letter_spacing_em(ls_em) : 0.0f;
    if (!g_ig_typo_ext_registered) flags = 0u;
    float base_track = ig_text_track_step_px(ctx, fpx, ls_em);
    float total = 0.0f;
    uint32_t p = r0;
    bool prev_non_empty = false;
    while (p < r1) {
        uint32_t run_end = r1;
        const ig_text_span_t *sp = ig_layout_span_at(spans, span_count, p, r1, &run_end);
        bool rmono = base_mono || (sp != NULL && sp->monospace);
        uint8_t rwt = (sp != NULL && sp->bold) ? 3u : base_wt;
        float rfpx = ig_span_font_px(sp, fpx, base_mono);
        ig_span_pill_insets_t ins = ig_span_pill_insets(sp, p, run_end, rfpx);
        if (prev_non_empty && base_track != 0.0f) total += base_track;
        total += ins.left_outer + ins.left_inner
               + ig_layout_measure_run_exact_ex(ctx, txt + p, (size_t)(run_end - p),
                                                rfpx, rmono, rwt, flags, ls_em)
               + ins.right_inner + ins.right_outer;
        prev_non_empty = true;
        p = run_end;
    }
    return fmaxf(0.0f, total);
}

float ig_layout_measure_range_exact_ex(const ig_ctx_t *ctx, const char *txt,
                                       const ig_text_span_t *spans, uint32_t span_count,
                                       float fpx, bool mono, uint8_t wt,
                                       uint8_t flags, float ls_em,
                                       uint32_t r0, uint32_t r1) {
    if (r1 <= r0) return 0.0f;
    if (spans && span_count > 0u) {
        return ig_layout_measure_spanned_range_ex(ctx, txt, spans, span_count, fpx, mono, wt,
                                                  flags, ls_em, r0, r1);
    }
    return ig_layout_measure_run_exact_ex(ctx, txt + r0, (size_t)(r1 - r0), fpx, mono, wt,
                                          flags, ls_em);
}

void ig_text_measure_highlight_x(const ig_ctx_t *ctx, const ig_node_content_t *cn,
                                 float fpx, bool mono, uint8_t wt,
                                 uint32_t line_start, uint32_t r0, uint32_t r1,
                                 float *out_x0, float *out_x1) {
    uint8_t flags = g_ig_typo_ext_registered ? ig_text_meas_flags(cn) : 0u;
    float ls_em   = (g_ig_typo_ext_registered && cn) ? ig_clamp_letter_spacing_em(cn->letter_spacing_em) : 0.0f;
    float x0 = (r0 > line_start)
        ? ig_layout_measure_range_exact_ex(ctx, cn->text, cn->spans, cn->span_count,
                                           fpx, mono, wt, flags, ls_em, line_start, r0)
        : 0.0f;
    float x1 = (r1 > line_start)
        ? ig_layout_measure_range_exact_ex(ctx, cn->text, cn->spans, cn->span_count,
                                           fpx, mono, wt, flags, ls_em, line_start, r1)
        : 0.0f;
    /* Mid-line range starts at the rendered left edge of glyph r0, which sits one
     * tracking step past the end of prefix [line_start..r0). */
    if (r0 > line_start && r0 < r1 && ls_em != 0.0f) {
        float step_fpx = fpx;
        if (cn && cn->spans && cn->span_count > 0u) {
            uint32_t d_prev = r0, d_cur = r1;
            const ig_text_span_t *sp_prev = ig_layout_span_at(cn->spans, cn->span_count, r0 - 1u, r0, &d_prev);
            const ig_text_span_t *sp_cur  = ig_layout_span_at(cn->spans, cn->span_count, r0, r1, &d_cur);
            if (sp_prev == sp_cur) {
                step_fpx = ig_span_font_px(sp_cur, fpx, mono);
            }
        }
        x0 += ig_text_track_step_px(ctx, step_fpx, ls_em);
        if (x0 < 0.0f) x0 = 0.0f;
        if (x0 > x1)   x0 = x1;
    }
    if (cn->spans && cn->span_count > 0u && r1 > r0) {
        uint32_t d0 = r1;
        const ig_text_span_t *sp0 = ig_layout_span_at(cn->spans, cn->span_count, r0, r1, &d0);
        if (sp0 && ig_span_has_pill(sp0) && r0 == sp0->start) {
            float rfpx0 = ig_span_font_px(sp0, fpx, mono);
            ig_span_pill_insets_t ins0 = ig_span_pill_insets(sp0, sp0->start, sp0->start + sp0->len, rfpx0);
            x0 += ins0.left_outer + ins0.left_inner;
        }
        uint32_t d1 = r1;
        const ig_text_span_t *sp1 = ig_layout_span_at(cn->spans, cn->span_count, r1 - 1u, r1, &d1);
        if (sp1 && ig_span_has_pill(sp1) && r1 == sp1->start + sp1->len) {
            float rfpx1 = ig_span_font_px(sp1, fpx, mono);
            ig_span_pill_insets_t ins1 = ig_span_pill_insets(sp1, sp1->start, sp1->start + sp1->len, rfpx1);
            x1 -= ins1.right_inner + ins1.right_outer;
        }
    }
    if (out_x0) *out_x0 = x0;
    if (out_x1) *out_x1 = x1;
}

static uint32_t ig_utf8_next_cp_(const char *s, uint32_t pos, uint32_t end) {
    if (pos >= end) return end;
    pos++;
    while (pos < end && (((uint8_t)s[pos] & 0xC0u) == 0x80u)) pos++;
    return pos;
}

uint32_t ig_text_fit_utf8_prefix_ex(const ig_ctx_t *ctx, const char *txt,
                                    const ig_text_span_t *spans, uint32_t span_count,
                                    float fpx, bool mono, uint8_t wt, uint8_t flags, float ls_em,
                                    uint32_t start, uint32_t end, float max_w,
                                    bool allow_empty, float *out_w) {
    if (out_w) *out_w = 0.0f;
    if (!txt || start >= end) return start;
    uint32_t min_end = allow_empty ? start : ig_utf8_next_cp_(txt, start, end);
    float best_w = (min_end > start)
                 ? ig_layout_measure_range_exact_ex(ctx, txt, spans, span_count,
                                                    fpx, mono, wt, flags, ls_em, start, min_end)
                 : 0.0f;
    uint32_t best = min_end;
    if (!allow_empty && best_w > max_w) {
        if (out_w) *out_w = best_w;
        return min_end;
    }
    uint32_t lo = allow_empty ? ig_utf8_next_cp_(txt, start, end) : min_end;
    uint32_t hi = end;
    while (lo <= hi && lo <= end) {
        uint32_t mid = lo + (hi - lo) / 2u;
        uint32_t aligned = mid;
        while (aligned > start && aligned < end && (((uint8_t)txt[aligned] & 0xC0u) == 0x80u)) {
            aligned--;
        }
        if (aligned < lo) {
            aligned = ig_utf8_next_cp_(txt, aligned, end);
            if (aligned > hi) break;
        }
        float mw = ig_layout_measure_range_exact_ex(ctx, txt, spans, span_count,
                                                    fpx, mono, wt, flags, ls_em, start, aligned);
        if (mw <= max_w) {
            best = aligned;
            best_w = mw;
            if (aligned >= end) break;
            lo = ig_utf8_next_cp_(txt, aligned, end);
        } else {
            if (aligned <= lo) break;
            uint32_t prev = aligned - 1u;
            while (prev > start && (((uint8_t)txt[prev] & 0xC0u) == 0x80u)) prev--;
            if (prev < lo) break;
            hi = prev;
        }
    }
    if (out_w) *out_w = best_w;
    return best;
}

bool ig_text_next_line_ex(const ig_ctx_t *ctx, const char *txt, uint32_t len,
                          const ig_text_span_t *spans, uint32_t span_count,
                          float fpx, bool mono, uint8_t wt, uint8_t flags, float ls_em,
                          bool wrap, float max_w, uint32_t pos, ig_text_line_t *out) {
    if (!txt || pos >= len || !out) return false;
    ls_em = g_ig_typo_ext_registered ? ig_clamp_letter_spacing_em(ls_em) : 0.0f;
    if (!g_ig_typo_ext_registered) flags = 0u;
    out->start          = pos;
    out->end            = pos;
    out->next_pos       = pos;
    out->width          = 0.0f;
    out->hard_break     = false;
    out->mid_word_break = false;

    if (txt[pos] == '\n') {
        out->next_pos   = pos + 1u;
        out->hard_break = true;
        return true;
    }

    if (!wrap) {
        uint32_t ls = pos;
        while (pos < len && txt[pos] != '\n') pos++;
        uint32_t le = pos;
        if (le > ls && txt[le - 1u] == '\r') le--;
        out->start = ls;
        out->end   = le;
        out->width = ig_layout_measure_range_exact_ex(ctx, txt, spans, span_count,
                                                      fpx, mono, wt, flags, ls_em, ls, le);
        if (pos < len && txt[pos] == '\n') {
            out->next_pos   = pos + 1u;
            out->hard_break = true;
        } else {
            out->next_pos = pos;
        }
        return true;
    }

    while (pos < len && txt[pos] == ' ') pos++;
    uint32_t ls = pos;
    uint32_t le = pos;
    float line_w = 0.0f;
    float pending_sp_w = 0.0f;
    bool has_pending_sp = false;
    bool can_wrap = (max_w > fpx * 1.25f);
    float eps = (spans && span_count > 0u) ? 0.5f : 0.25f;

    while (pos < len && txt[pos] != '\n') {
        if (txt[pos] == ' ') {
            uint32_t sp0 = pos;
            while (pos < len && txt[pos] == ' ') pos++;
            if (line_w > 0.0f) {
                pending_sp_w += ig_layout_measure_range_exact_ex(ctx, txt, spans, span_count,
                                                                 fpx, mono, wt, flags, ls_em, sp0, pos);
                has_pending_sp = true;
            }
            continue;
        }
        uint32_t ws = pos;
        while (pos < len && txt[pos] != ' ' && txt[pos] != '\n') pos++;
        uint32_t we = pos;
        uint32_t w_vis_end = we;
        if (w_vis_end > ws && txt[w_vis_end - 1u] == '\r' && (we == len || txt[we] == '\n')) {
            w_vis_end--;
        }
        float ww = ig_layout_measure_range_exact_ex(ctx, txt, spans, span_count,
                                                    fpx, mono, wt, flags, ls_em, ws, w_vis_end);
        float ls_join = (line_w > 0.0f && has_pending_sp && ls_em != 0.0f)
                      ? (2.0f * ig_text_track_step_px(ctx, fpx, ls_em)) : 0.0f;
        float need = fmaxf(0.0f, line_w + pending_sp_w + ls_join + ww);
        if (can_wrap && need > max_w + eps) {
            if (line_w > 0.0f) {
                pos = ws;
                break;
            }
            /* overflow-wrap: break-word — single unbroken token exceeds max_w;
             * break cleanly on the largest UTF-8 codepoint boundary that fits. */
            uint32_t split = ig_text_fit_utf8_prefix_ex(ctx, txt, spans, span_count,
                                                        fpx, mono, wt, flags, ls_em, ws, w_vis_end,
                                                        max_w + eps, false, &line_w);
            le  = split;
            pos = split;
            out->mid_word_break = (split < w_vis_end);
            break;
        }
        line_w = need;
        le     = w_vis_end;
        pending_sp_w = 0.0f;
        has_pending_sp = false;
    }

    out->start = ls;
    out->end   = le;
    out->width = line_w;
    if (pos < len && txt[pos] == '\n') {
        out->next_pos   = pos + 1u;
        out->hard_break = true;
    } else {
        out->next_pos = pos;
    }
    return true;
}

ig_vec2_t ig_layout_measure_text_node_ex(const ig_ctx_t *ctx, uint32_t idx, float max_w,
                                         bool *out_needs_prewrap) {
    if (out_needs_prewrap) *out_needs_prewrap = false;
    const ig_node_content_t *c = ig_node_content_ro(ctx, idx);
    ig_type_role_t role = c ? c->type_role : IG_TYPE_BODY;
    bool wrap = c ? c->wrap : false;
    bool mono = c ? (c->monospace || ig_type_role_is_mono(role)) : false;
    const char *txt = (c && c->text) ? c->text : "";
    uint32_t len = c ? c->text_len : 0u;
    float fpx = ig_tok_font_px(&ctx->tokens, role);
    uint8_t wt    = g_ig_typo_ext_registered ? ig_text_effective_weight(c, role) : ig_type_role_weight(role);
    uint8_t flags = g_ig_typo_ext_registered ? ig_text_meas_flags(c) : 0u;
    float   ls_em = (g_ig_typo_ext_registered && c) ? ig_clamp_letter_spacing_em(c->letter_spacing_em) : 0.0f;
    uint16_t max_lines = (c && wrap) ? c->max_lines : 0u;
    const ig_text_span_t *spans = (c && c->spans && c->span_count > 0u) ? c->spans : NULL;
    uint32_t span_count = spans ? c->span_count : 0u;

    /* Fast single-call path for unwrapped plain text */
    if (!wrap && span_count == 0u) {
        if (g_ig_typo_ext_registered && ctx->measure_text_ex) {
            ig_text_meas_opts_t opts = {
                .weight = wt,
                .flags = flags,
                .letter_spacing_em = ls_em,
                .monospace = mono,
                .wrap = false,
            };
            return ctx->measure_text_ex(txt, len, fpx, &opts, max_w, ctx->measure_text_ud);
        }
        if (flags == 0u && ls_em == 0.0f) {
            if (ctx->measure_text_w) {
                return ctx->measure_text_w(txt, len, fpx, mono, wt, false, max_w, ctx->measure_text_ud);
            }
            if (ctx->measure_text) {
                float wscale = ig_weight_width_scale(wt, mono);
                if (wscale > 1.001f) {
                    ig_vec2_t r = ctx->measure_text(txt, len, fpx, mono, false, max_w, ctx->measure_text_ud);
                    r.x = ceilf(r.x * wscale);
                    return r;
                }
                return ctx->measure_text(txt, len, fpx, mono, false, max_w, ctx->measure_text_ud);
            }
        }
        if (!ctx->measure_text_w && !ctx->measure_text) {
            return ig_default_measure_text_ex(txt, len, fpx, mono, wt, flags, ls_em);
        }
    }

    float line_h = ceilf(fpx * 1.38f);
    if (len == 0u) {
        ig_vec2_t z = { 0.0f, line_h };
        return z;
    }

    float max_line_w = 0.0f;
    uint32_t lines = 0u;
    uint32_t pos = 0u;
    bool needs_prewrap = false;
    ig_text_line_t ln;
    while (ig_text_next_line_ex(ctx, txt, len, spans, span_count, fpx, mono, wt, flags, ls_em,
                                wrap, max_w, pos, &ln)) {
        if (ln.mid_word_break) needs_prewrap = true;
        if (ln.width > max_line_w) max_line_w = ln.width;
        lines++;
        pos = ln.next_pos;
        if (max_lines > 0u && lines >= (uint32_t)max_lines) {
            uint32_t rem = pos;
            while (rem < len && (txt[rem] == ' ' || txt[rem] == '\r')) rem++;
            if (rem < len) needs_prewrap = true;
            break;
        }
        if (ln.hard_break && pos >= len) {
            lines++;
            break;
        }
    }
    if (out_needs_prewrap) *out_needs_prewrap = wrap && needs_prewrap;
    if (lines == 0u) lines = 1u;
    float out_w = wrap ? ceilf(max_line_w) : ceilf(max_line_w + 1.0f);
    ig_vec2_t out = { out_w, (float)lines * line_h };
    return out;
}

ig_vec2_t ig_layout_measure_text_node(const ig_ctx_t *ctx, uint32_t idx, float max_w) {
    return ig_layout_measure_text_node_ex(ctx, idx, max_w, NULL);
}

float ig_measure_str_px_ex(const ig_ctx_t *ctx, const char *s, size_t len,
                           float font_px, bool mono, uint8_t weight,
                           uint8_t flags, float ls_em) {
    if (!s || len == 0u) return 0.0f;
    ls_em = g_ig_typo_ext_registered ? ig_clamp_letter_spacing_em(ls_em) : 0.0f;
    if (!g_ig_typo_ext_registered) flags = 0u;
    if (g_ig_typo_ext_registered && ctx && ctx->measure_text_ex) {
        ig_text_meas_opts_t opts = {
            .weight = weight,
            .flags = flags,
            .letter_spacing_em = ls_em,
            .monospace = mono,
            .wrap = false,
        };
        return ctx->measure_text_ex(s, len, font_px, &opts, 1e6f, ctx->measure_text_ud).x;
    }
    float w = 0.0f;
    if (ctx && ctx->measure_text_w) {
        w = ctx->measure_text_w(s, len, font_px, mono, weight, false, 1e6f, ctx->measure_text_ud).x;
    } else if (ctx && ctx->measure_text) {
        float wscale = ig_weight_width_scale(weight, mono);
        float rw = ctx->measure_text(s, len, font_px, mono, false, 1e6f, ctx->measure_text_ud).x;
        w = wscale > 1.001f ? ceilf(rw * wscale) : rw;
    } else {
        return ig_default_measure_text_ex(s, len, font_px, mono, weight, flags, ls_em).x;
    }
    if (ls_em != 0.0f) {
        size_t cps = ig_utf8_count_cps(s, len);
        if (cps > 1u) w = ceilf(fmaxf(0.0f, w + (float)(cps - 1u) * ig_text_track_step_px(ctx, font_px, ls_em)));
    }
    return w;
}

float ig_measure_advance_px(const ig_ctx_t *ctx, const char *s, size_t len,
                             float font_px, bool mono) {
    if (!s || len == 0u) return 0.0f;
    if (ctx && ctx->measure_advance) {
        return ctx->measure_advance(s, len, font_px, mono, ctx->measure_text_ud);
    }
    if (g_ig_typo_ext_registered && ctx && ctx->measure_text_ex) {
        ig_text_meas_opts_t opts = {
            .weight = 0u,
            .flags = (uint8_t)IG_TEXT_MEAS_EXACT_ADVANCE,
            .letter_spacing_em = 0.0f,
            .monospace = mono,
            .wrap = false,
        };
        return ctx->measure_text_ex(s, len, font_px, &opts, 1e6f, ctx->measure_text_ud).x;
    }
    if (ctx && ctx->measure_text_w) {
        float w = ctx->measure_text_w(s, len, font_px, mono, 0u, false, 1e6f, ctx->measure_text_ud).x;
        return w > 1.0f ? (w - 1.0f) : w;
    }
    if (ctx && ctx->measure_text) {
        float w = ctx->measure_text(s, len, font_px, mono, false, 1e6f, ctx->measure_text_ud).x;
        return w > 1.0f ? (w - 1.0f) : w;
    }
    size_t cps = ig_utf8_count_cps(s, len);
    return (float)cps * font_px * (mono ? 0.60f : 0.56f);
}

bool ig_text_node_is_truncated(const ig_ctx_t *ctx, uint32_t idx) {
    if (!ctx || idx >= ctx->nodes.count || !ctx->nodes.alive[idx]) return false;
    if (ctx->nodes.kind[idx] != IG_NODE_TEXT) return false;
    const ig_node_content_t *c = ig_node_content_ro(ctx, idx);
    if (!c || !c->text || c->text_len == 0u) return false;
    bool multi_clamp = (c->wrap && c->max_lines > 0u);
    bool single_el   = (c->overflow == IG_TEXT_ELLIPSIS && !c->wrap);
    if (!multi_clamp && !single_el) return false;
    const ig_layout_hot_t *li = &ctx->nodes.layout_hot[idx];
    const ig_layout_out_t *lo = &ctx->nodes.layout_out[idx];
    if (lo->rect.w <= 0.5f) return false;
    float rem_px = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    float pl = ig_len_resolve(ig_lh_len(li->pad_l, li->pad_l_u), lo->rect.w, rem_px, 0.0f);
    float pr = ig_len_resolve(ig_lh_len(li->pad_r, li->pad_r_u), lo->rect.w, rem_px, 0.0f);
    float box_w = lo->rect.w > (pl + pr) ? (lo->rect.w - pl - pr) : 0.0f;
    if (box_w <= 0.5f) return true;
    float fpx = ig_tok_font_px(&ctx->tokens, c->type_role);
    bool mono = c->monospace || ig_type_role_is_mono(c->type_role);
    uint8_t wt    = g_ig_typo_ext_registered ? ig_text_effective_weight(c, c->type_role) : ig_type_role_weight(c->type_role);
    uint8_t flags = g_ig_typo_ext_registered ? ig_text_meas_flags(c) : 0u;
    float   ls_em = g_ig_typo_ext_registered ? ig_clamp_letter_spacing_em(c->letter_spacing_em) : 0.0f;
    if (multi_clamp) {
        const ig_text_span_t *spans = (c->spans && c->span_count > 0u) ? c->spans : NULL;
        uint32_t span_count = spans ? c->span_count : 0u;
        uint32_t pos = 0u;
        uint32_t lines = 0u;
        ig_text_line_t ln;
        while (lines < (uint32_t)c->max_lines &&
               ig_text_next_line_ex(ctx, c->text, c->text_len, spans, span_count,
                                    fpx, mono, wt, flags, ls_em, true, box_w, pos, &ln)) {
            pos = ln.next_pos;
            lines++;
        }
        while (pos < c->text_len && (c->text[pos] == ' ' || c->text[pos] == '\r')) pos++;
        return pos < c->text_len;
    }
    uint32_t line_len = 0u;
    while (line_len < c->text_len && c->text[line_len] != '\n') line_len++;
    if (line_len < c->text_len) return true;
    float full_w = ig_measure_str_px_ex(ctx, c->text, line_len, fpx, mono, wt, flags, ls_em);
    return full_w > box_w + 0.5f;
}

/* ==================== Length & Edge Resolution ==================== */

float ig_len_resolve(ig_len_t len, float avail_px, float rem_px, float fallback_px) {
    switch (ig_len_unit(len)) {
        case IG_LEN_PX:         return ig_len_val(len);
        case IG_LEN_REM:        return ig_len_val(len) * rem_px;
        case IG_LEN_PCT:        return avail_px * (ig_len_val(len) * 0.01f);
        case IG_LEN_GROW:       return avail_px;
        case IG_LEN_AUTO:
        case IG_LEN_FIT:
        case IG_LEN_FR:
        case IG_LEN_MINMAX_PX:
        case IG_LEN_MINMAX_REM:
        default:                return fallback_px;
    }
}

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

static bool ig_len_is_definite(ig_len_t l) {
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

static void ig_resolve_edges(ig_edges_t e, float avail_w, float avail_h, float rem_px,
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

static float ig_clamp_axis(float v, ig_len_t mn, ig_len_t mx, float avail, float rem_px) {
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

static float ig_env_scope_w(const ig_solve_env_t *env, uint32_t idx) {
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

static bool ig_env_node_hidden(const ig_solve_env_t *env, uint32_t idx) {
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

static void ig_layout_clear_hidden_rect(ig_ctx_t *ctx, uint32_t idx) {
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

static void ig_env_record_anchored(ig_solve_env_t *env, uint32_t idx) {
    if (env->anchored_count >= env->anchored_cap) {
        uint32_t ncap = env->anchored_cap ? env->anchored_cap * 2u : 16u;
        uint32_t *na = (uint32_t *)ig_mem_realloc(&env->ctx->alloc, env->anchored_list,
                                                   (size_t)ncap * sizeof(uint32_t));
        if (!na) return;
        env->anchored_list = na;
        env->anchored_cap  = ncap;
    }
    env->anchored_list[env->anchored_count++] = idx;
}

static ig_vec2_t ig_measure_node(ig_solve_env_t *env, uint32_t idx, float avail_w, float avail_h);
static void       ig_layout_node(ig_solve_env_t *env, uint32_t idx, float x, float y,
                                  float w, float h, ig_rect_t clip);

/* Translate an already-clean subtree when only its origin shifted */
static void ig_shift_subtree(ig_ctx_t *ctx, uint32_t idx, float dx, float dy, ig_rect_t parent_clip) {
    ig_nodes_soa_t *n = &ctx->nodes;
    ig_layout_out_t *lo = &n->layout_out[idx];
    lo->rect.x += dx;
    lo->rect.y += dy;
    lo->clip_rect = parent_clip;
    ig_rect_t child_clip = parent_clip;
    if (n->layout_hot[idx].flags & (IG_LH_SCROLL_X | IG_LH_SCROLL_Y | IG_LH_CLIP_OVERFLOW)) {
        child_clip = ig_rect_intersect(parent_clip, lo->rect);
    }
    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        if (!n->alive[c] || ig_node_is_display_hidden(ctx, c)) continue;
        ig_shift_subtree(ctx, c, dx, dy, child_clip);
    }
}

static float ig_track_min_px(ig_grid_track_t tr, float avail, float rem_px) {
    switch (tr.kind) {
        case IG_TRACK_PX:     return tr.val;
        case IG_TRACK_REM:    return tr.val * rem_px;
        case IG_TRACK_PCT:    return avail * (tr.val * 0.01f);
        case IG_TRACK_MINMAX: {
            if (tr.min_kind == IG_TRACK_PX)  return tr.min_val;
            if (tr.min_kind == IG_TRACK_REM) return tr.min_val * rem_px;
            if (tr.min_kind == IG_TRACK_PCT) return avail * (tr.min_val * 0.01f);
            return 0.0f;
        }
        case IG_TRACK_FR:
        case IG_TRACK_AUTO:
        default:               return 0.0f;
    }
}

static void ig_solve_grid_tracks(const ig_grid_track_t *tracks, uint32_t count,
                                  float avail_inner, float gap, float rem_px,
                                  float *out_sizes) {
    if (count == 0u) return;
    if (count > IG_GRID_MAX_TRACKS) count = IG_GRID_MAX_TRACKS;
    float total_gap = count > 1u ? gap * (float)(count - 1u) : 0.0f;
    float space = avail_inner > total_gap ? (avail_inner - total_gap) : 0.0f;

    bool  frozen[IG_GRID_MAX_TRACKS];
    float flex_w[IG_GRID_MAX_TRACKS];
    float min_sz[IG_GRID_MAX_TRACKS];
    float fixed_sum = 0.0f;
    float fr_sum    = 0.0f;

    for (uint32_t i = 0; i < count; i++) {
        ig_grid_track_t tr = tracks[i];
        frozen[i] = true;
        flex_w[i] = 0.0f;
        min_sz[i] = 0.0f;
        switch (tr.kind) {
            case IG_TRACK_PX:
                out_sizes[i] = tr.val;
                fixed_sum += out_sizes[i];
                break;
            case IG_TRACK_REM:
                out_sizes[i] = tr.val * rem_px;
                fixed_sum += out_sizes[i];
                break;
            case IG_TRACK_PCT:
                out_sizes[i] = space * (tr.val * 0.01f);
                fixed_sum += out_sizes[i];
                break;
            case IG_TRACK_FR:
                frozen[i]    = false;
                flex_w[i]    = tr.val > 0.0f ? tr.val : 1.0f;
                out_sizes[i] = 0.0f;
                fr_sum      += flex_w[i];
                break;
            case IG_TRACK_MINMAX: {
                float mn = ig_track_min_px(tr, space, rem_px);
                min_sz[i]    = mn;
                out_sizes[i] = mn;
                if (tr.max_kind == IG_TRACK_FR) {
                    frozen[i] = false;
                    flex_w[i] = tr.max_val > 0.0f ? tr.max_val : 1.0f;
                    fr_sum   += flex_w[i];
                } else {
                    float mx = (tr.max_kind == IG_TRACK_PX)  ? tr.max_val
                             : (tr.max_kind == IG_TRACK_REM) ? tr.max_val * rem_px
                             : (tr.max_kind == IG_TRACK_PCT) ? space * (tr.max_val * 0.01f)
                             : mn;
                    out_sizes[i] = fmaxf(mn, mx);
                    fixed_sum += out_sizes[i];
                }
                break;
            }
            case IG_TRACK_AUTO:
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

static ig_vec2_t ig_measure_node(ig_solve_env_t *env, uint32_t idx, float avail_w, float avail_h);

#include "ig_layout_baseline.h"

static float ig_node_baseline_y_cb_(void *env_ptr, uint32_t idx, float box_w, float box_h) {
    return ig_node_baseline_y((ig_solve_env_t *)env_ptr, idx, box_w, box_h);
}

void ig_baseline_register_(ig_ctx_t *ctx) {
    g_ig_baseline_hooks_registered = 1u;
    if (ctx && !ctx->baseline_y_fn) ctx->baseline_y_fn = ig_node_baseline_y_cb_;
}

static ig_vec2_t ig_measure_node(ig_solve_env_t *env, uint32_t idx, float avail_w, float avail_h) {
    ig_ctx_t *ctx = env->ctx;
    ig_nodes_soa_t *n = &ctx->nodes;
    const ig_layout_hot_t *li = &n->layout_hot[idx];
    ig_layout_out_t *lo = &n->layout_out[idx];

    if (ig_env_node_hidden(env, idx)) {
        ig_vec2_t z = { 0.0f, 0.0f };
        return z;
    }

    float    prev_bp_w = env->cur_bp_w;
    ig_bp_t prev_bp   = env->cur_bp;
    env->cur_bp_w = ig_env_scope_w(env, idx);
    env->cur_bp   = (env->cur_bp_w != prev_bp_w)
                  ? ig_breakpoint(&ctx->tokens, env->cur_bp_w)
                  : prev_bp;

    /* O(1) measurement cache hit when clean & inputs match */
    if (lo->measure_valid &&
        !(n->dirty[idx] & (IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE)) &&
        fabsf(lo->cache_avail_w  - avail_w) < 0.25f &&
        fabsf(lo->cache_avail_h  - avail_h) < 0.25f &&
        fabsf(lo->measure_rem_px - env->rem_px) < 0.01f) {
        env->cache_hits++;
        env->cur_bp_w = prev_bp_w;
        env->cur_bp   = prev_bp;
        ig_vec2_t cached = { lo->cache_out_w, lo->cache_out_h };
        return cached;
    }

    const ig_layout_ext_t *lx = ig_node_layout_ext_ro(ctx, idx);
    float pt, pr, pb, pl;
    ig_resolve_pad(li, avail_w, avail_h, env->rem_px, &pt, &pr, &pb, &pl);
    float pad_x = pl + pr;
    float pad_y = pt + pb;

    bool has_w = ig_unit_is_definite(li->width_u);
    bool has_h = ig_unit_is_definite(li->height_u);
    float def_w = has_w ? ig_val_resolve(li->width_val, li->width_u, avail_w, env->rem_px, 0.0f) : avail_w;
    float def_h = has_h ? ig_val_resolve(li->height_val, li->height_u, avail_h, env->rem_px, 0.0f) : avail_h;
    if (lx && ig_len_is_definite(lx->min_w)) {
        float mn = ig_len_resolve(lx->min_w, avail_w, env->rem_px, def_w);
        if (def_w < mn) def_w = mn;
    }
    if (lx && ig_len_is_definite(lx->max_w)) {
        float mw = ig_len_resolve(lx->max_w, avail_w, env->rem_px, def_w);
        if (def_w > mw) def_w = mw;
    }
    float inner_avail_w = def_w > pad_x ? (def_w - pad_x) : 0.0f;
    bool  h_definite    = (has_h || li->height_u == (uint8_t)IG_LEN_GROW);
    float inner_avail_h = (h_definite && def_h > pad_y) ? (def_h - pad_y) : 0.0f;

    float out_w = 0.0f, out_h = 0.0f;

    if (n->kind[idx] == IG_NODE_TEXT) {
        ig_node_content_t *cn = ig_node_content_mut_if(ctx, idx);
        bool needs_prewrap = false;
        ig_vec2_t ts = ig_layout_measure_text_node_ex(ctx, idx, inner_avail_w, &needs_prewrap);
        if (cn) {
            cn->needs_prewrap      = needs_prewrap;
            cn->prewrap_valid      = true;
            cn->prewrap_measured_w = inner_avail_w;
            cn->prewrap_rem_px     = env->rem_px;
        }
        if (cn && cn->overflow == IG_TEXT_ELLIPSIS && !cn->wrap &&
            avail_w >= 0.0f && ts.x > inner_avail_w) {
            ts.x = inner_avail_w;
        }
        out_w = ts.x + pad_x;
        out_h = ts.y + pad_y;
    } else if (n->kind[idx] == IG_NODE_ICON) {
        const ig_node_content_t *cn = ig_node_content_ro(ctx, idx);
        float sz = ((cn && cn->icon_size_rem > 0.0f) ? cn->icon_size_rem : 1.15f) * env->rem_px;
        out_w = sz + pad_x;
        out_h = sz + pad_y;
    } else if (has_w && has_h) {
        out_w = def_w;
        out_h = def_h;
    } else if (li->display == (uint8_t)IG_DISPLAY_GRID) {
        const ig_grid_data_t *gd = ig_node_grid_ro(ctx, idx);
        ig_grid_track_t eff_cols[IG_GRID_MAX_TRACKS];
        uint32_t ncol = 1u;
        float gx = ig_val_resolve(li->gap_x_val, li->gap_x_u, inner_avail_w, env->rem_px, 0.0f);
        float gy = ig_val_resolve(li->gap_y_val, li->gap_y_u, inner_avail_h, env->rem_px, 0.0f);
        if (gd && gd->grid_auto_fit) {
            uint32_t g_items = 0u;
            for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
                if (n->alive[c] && !ig_env_node_hidden(env, c) &&
                    ig_pos_is_in_flow(n->layout_hot[c].pos)) g_items++;
            }
            float mn = fmaxf(1.0f, ig_track_min_px(gd->grid_auto_fit_track, inner_avail_w, env->rem_px));
            float raw_cols = floorf((inner_avail_w + gx) / fmaxf(1.0f, mn + gx));
            ncol = (isfinite(raw_cols) && raw_cols >= 1.0f) ? (uint32_t)fminf(raw_cols, (float)IG_GRID_MAX_TRACKS) : 1u;
            if (g_items > 0u && ncol > g_items) ncol = g_items;
            if (ncol < 1u) ncol = 1u;
            if (ncol > IG_GRID_MAX_TRACKS) ncol = IG_GRID_MAX_TRACKS;
            if (ncol == 1u && mn > inner_avail_w && inner_avail_w > 0.0f) {
                memset(&eff_cols[0], 0, sizeof(eff_cols[0]));
                eff_cols[0].kind = IG_TRACK_FR;
                eff_cols[0].val  = 1.0f;
            } else {
                for (uint32_t c = 0; c < ncol; c++) eff_cols[c] = gd->grid_auto_fit_track;
            }
        } else if (gd && gd->grid_col_count > 0u) {
            ncol = gd->grid_col_count;
            memcpy(eff_cols, gd->grid_cols, (size_t)ncol * sizeof(ig_grid_track_t));
        } else {
            eff_cols[0].kind = IG_TRACK_FR; eff_cols[0].val = 1.0f;
        }
        float col_w[IG_GRID_MAX_TRACKS];
        ig_solve_grid_tracks(eff_cols, ncol, inner_avail_w, gx, env->rem_px, col_w);

        float row_h = 0.0f, tot_h = 0.0f;
        uint32_t col_i = 0u, rows_n = 0u;
        for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
            if (!n->alive[c] || ig_env_node_hidden(env, c)) continue;
            if (!ig_pos_is_in_flow(n->layout_hot[c].pos)) continue;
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
            ig_vec2_t cs = ig_measure_node(env, c, cw, inner_avail_h);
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
        uint8_t eff_dir = ig_layout_eff_dir(li, env->cur_bp);
        bool is_row = (eff_dir == (uint8_t)IG_DIR_ROW || eff_dir == (uint8_t)IG_DIR_ROW_REV);
        bool wrap   = (li->flags & IG_LH_WRAP) != 0u;
        float main_gap  = is_row ? ig_val_resolve(li->gap_x_val, li->gap_x_u, inner_avail_w, env->rem_px, 0.0f)
                                 : ig_val_resolve(li->gap_y_val, li->gap_y_u, inner_avail_h, env->rem_px, 0.0f);
        float cross_gap = is_row ? ig_val_resolve(li->gap_y_val, li->gap_y_u, inner_avail_h, env->rem_px, 0.0f)
                                 : ig_val_resolve(li->gap_x_val, li->gap_x_u, inner_avail_w, env->rem_px, 0.0f);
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
            for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
                if (n->alive[c] && !ig_env_node_hidden(env, c) &&
                    ig_pos_is_in_flow(n->layout_hot[c].pos)) n_flow++;
            }
            mrow_item_t stack_m[32];
            mrow_item_t *mit = stack_m;
            if (n_flow > 32u) {
                mit = (mrow_item_t *)ig_mem_realloc(&ctx->alloc, NULL, (size_t)n_flow * sizeof(mrow_item_t));
            }
            if (mit && n_flow > 0u) {
                uint32_t fi = 0u;
                float sum_base = (n_flow > 1u) ? main_gap * (float)(n_flow - 1u) : 0.0f;
                float grow_sum = 0.0f;
                for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
                    if (!n->alive[c] || ig_env_node_hidden(env, c)) continue;
                    if (!ig_pos_is_in_flow(n->layout_hot[c].pos)) continue;
                    const ig_layout_hot_t *cli = &n->layout_hot[c];
                    const ig_layout_ext_t *clx = ig_node_layout_ext_ro(ctx, c);
                    mrow_item_t *it = &mit[fi++];
                    it->idx = c;
                    ig_resolve_margin(clx, inner_avail_w, inner_avail_h, env->rem_px,
                                       &it->mt, &it->mr, &it->mb, &it->ml);
                    ig_vec2_t cs = ig_measure_node(env, c, inner_avail_w, inner_avail_h);
                    float basis = cs.x;
                    if (clx && ig_len_is_definite(clx->flex_basis)) {
                        basis = ig_len_resolve(clx->flex_basis, inner_avail_w, env->rem_px, basis);
                    } else if (cli->width_u == (uint8_t)IG_LEN_GROW) {
                        basis = 0.0f;
                    }
                    it->base_w  = basis;
                    it->final_w = basis;
                    it->h       = cs.y;
                    it->grow    = cli->flex_grow > 0.0f ? cli->flex_grow
                                : (cli->width_u == (uint8_t)IG_LEN_GROW ? cli->width_val : 0.0f);
                    it->shrink  = cli->flex_shrink;
                    sum_base   += basis + it->ml + it->mr;
                    grow_sum   += it->grow;
                }
                float free_m = inner_avail_w - sum_base;
                bool width_adjusted = false;
                if (free_m > 0.0f && grow_sum > 0.0f) {
                    for (uint32_t k = 0; k < fi; k++) {
                        if (mit[k].grow > 0.0f) {
                            const ig_layout_ext_t *clx = ig_node_layout_ext_ro(ctx, mit[k].idx);
                            float target = mit[k].base_w + free_m * (mit[k].grow / grow_sum);
                            mit[k].final_w = ig_clamp_axis_ext(target, clx, true, inner_avail_w, env->rem_px);
                            width_adjusted = true;
                        }
                    }
                } else if (free_m < 0.0f && !(li->flags & IG_LH_SCROLL_X)) {
                    float shrink_sum = 0.0f;
                    for (uint32_t k = 0; k < fi; k++) {
                        shrink_sum += mit[k].shrink * fmaxf(1.0f, mit[k].base_w);
                    }
                    if (shrink_sum > 0.0f) {
                        float deficit = -free_m;
                        for (uint32_t k = 0; k < fi; k++) {
                            const ig_layout_ext_t *clx = ig_node_layout_ext_ro(ctx, mit[k].idx);
                            float w_sh = mit[k].shrink * fmaxf(1.0f, mit[k].base_w);
                            float target = mit[k].base_w - deficit * (w_sh / shrink_sum);
                            mit[k].final_w = ig_clamp_axis_ext(target, clx, true, inner_avail_w, env->rem_px);
                            width_adjusted = true;
                        }
                    }
                }
                float used_w = (fi > 1u) ? main_gap * (float)(fi - 1u) : 0.0f;
                float bl_max_asc = 0.0f, bl_max_desc = 0.0f;
                bool  bl_any = false;
                for (uint32_t k = 0; k < fi; k++) {
                    if (width_adjusted && mit[k].final_w > 0.5f &&
                        fabsf(mit[k].final_w - inner_avail_w) > 0.5f &&
                        !ig_unit_is_definite(n->layout_hot[mit[k].idx].height_u)) {
                        ig_vec2_t rm = ig_measure_node(env, mit[k].idx, mit[k].final_w, inner_avail_h);
                        mit[k].h = rm.y;
                    }
                    if (g_ig_baseline_hooks_registered && ctx->baseline_y_fn) {
                        const ig_layout_hot_t *cli = &n->layout_hot[mit[k].idx];
                        ig_align_t al = (cli->align_self != (uint8_t)IG_ALIGN_AUTO)
                                      ? (ig_align_t)cli->align_self : (ig_align_t)li->align_items;
                        if (al == IG_ALIGN_BASELINE) {
                            float bly  = ctx->baseline_y_fn(env, mit[k].idx, mit[k].final_w, mit[k].h);
                            float asc  = mit[k].mt + bly;
                            float desc = mit[k].h + mit[k].mb - bly;
                            if (!bl_any || asc  > bl_max_asc)  bl_max_asc  = asc;
                            if (!bl_any || desc > bl_max_desc) bl_max_desc = desc;
                            bl_any = true;
                        }
                    }
                    float cc = mit[k].h + mit[k].mt + mit[k].mb;
                    if (cc > tot_cross) tot_cross = cc;
                    used_w += mit[k].final_w + mit[k].ml + mit[k].mr;
                }
                if (g_ig_baseline_hooks_registered && bl_any && (bl_max_asc + bl_max_desc) > tot_cross) {
                    tot_cross = bl_max_asc + bl_max_desc;
                }
                max_main = used_w;
                if (mit != stack_m) ig_mem_free(&ctx->alloc, mit);
            }
        } else {
            float bl_max_asc = 0.0f, bl_max_desc = 0.0f;
            bool  bl_any = false;
            for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
                if (!n->alive[c] || ig_env_node_hidden(env, c)) continue;
                if (!ig_pos_is_in_flow(n->layout_hot[c].pos)) continue;
                float mt, mr, mb, ml;
                ig_resolve_margin(ig_node_layout_ext_ro(ctx, c), inner_avail_w, inner_avail_h, env->rem_px, &mt, &mr, &mb, &ml);
                ig_vec2_t cs = ig_measure_node(env, c, inner_avail_w, inner_avail_h);
                float cm = (is_row ? (cs.x + ml + mr) : (cs.y + mt + mb));
                float cc = (is_row ? (cs.y + mt + mb) : (cs.x + ml + mr));
                const ig_layout_hot_t *cli = &n->layout_hot[c];
                ig_align_t al = (cli->align_self != (uint8_t)IG_ALIGN_AUTO)
                              ? (ig_align_t)cli->align_self : (ig_align_t)li->align_items;

                if (wrap && line_items > 0u && main_limit > 0.0f &&
                    (line_main + main_gap + cm) > main_limit + 0.01f) {
                    if (g_ig_baseline_hooks_registered && is_row && bl_any && (bl_max_asc + bl_max_desc) > line_cross) {
                        line_cross = bl_max_asc + bl_max_desc;
                    }
                    if (line_main > max_main) max_main = line_main;
                    tot_cross += line_cross + (lines_n > 0u ? cross_gap : 0.0f);
                    lines_n++;
                    line_main  = cm;
                    line_cross = cc;
                    line_items = 1u;
                    bl_any = false; bl_max_asc = 0.0f; bl_max_desc = 0.0f;
                    if (g_ig_baseline_hooks_registered && is_row && ctx->baseline_y_fn && al == IG_ALIGN_BASELINE) {
                        float bly = ctx->baseline_y_fn(env, c, cs.x, cs.y);
                        bl_max_asc = mt + bly;
                        bl_max_desc = cs.y + mb - bly;
                        bl_any = true;
                    }
                } else {
                    if (line_items > 0u) line_main += main_gap;
                    line_main += cm;
                    if (cc > line_cross) line_cross = cc;
                    if (g_ig_baseline_hooks_registered && is_row && ctx->baseline_y_fn && al == IG_ALIGN_BASELINE) {
                        float bly  = ctx->baseline_y_fn(env, c, cs.x, cs.y);
                        float asc  = mt + bly;
                        float desc = cs.y + mb - bly;
                        if (!bl_any || asc  > bl_max_asc)  bl_max_asc  = asc;
                        if (!bl_any || desc > bl_max_desc) bl_max_desc = desc;
                        bl_any = true;
                    }
                    line_items++;
                }
            }
            if (line_items > 0u) {
                if (g_ig_baseline_hooks_registered && is_row && bl_any && (bl_max_asc + bl_max_desc) > line_cross) {
                    line_cross = bl_max_asc + bl_max_desc;
                }
                if (line_main > max_main) max_main = line_main;
                tot_cross += line_cross + (lines_n > 0u ? cross_gap : 0.0f);
            }
        }
        out_w = (is_row ? max_main : tot_cross) + pad_x;
        out_h = (is_row ? tot_cross : max_main) + pad_y;
    }

    if (has_w) out_w = def_w;
    else if (li->width_u == (uint8_t)IG_LEN_GROW && avail_w > 0.0f) {
        out_w = (li->flags & IG_LH_SCROLL_X) ? avail_w : fmaxf(out_w, avail_w);
    }
    if (has_h) out_h = def_h;
    else if (li->height_u == (uint8_t)IG_LEN_GROW && avail_h > 0.0f) {
        out_h = (li->flags & IG_LH_SCROLL_Y) ? avail_h : fmaxf(out_h, avail_h);
    }

    if (lx && isfinite(lx->aspect_ratio) && lx->aspect_ratio > 0.001f) {
        bool w_known = has_w || (li->width_u == (uint8_t)IG_LEN_GROW && avail_w > 0.0f);
        bool h_known = has_h || (li->height_u == (uint8_t)IG_LEN_GROW && avail_h > 0.0f);
        if (w_known && !h_known) {
            out_w = ig_clamp_axis_ext(out_w, lx, true, avail_w, env->rem_px);
            out_h = out_w / lx->aspect_ratio;
        } else if (h_known && !w_known) {
            out_h = ig_clamp_axis_ext(out_h, lx, false, avail_h, env->rem_px);
            out_w = out_h * lx->aspect_ratio;
        } else if (!w_known && !h_known) {
            if (out_w > 0.5f && out_h <= 0.5f)      out_h = out_w / lx->aspect_ratio;
            else if (out_h > 0.5f && out_w <= 0.5f) out_w = out_h * lx->aspect_ratio;
            else if (avail_w > 0.5f && out_w <= 0.5f && out_h <= 0.5f) {
                out_w = avail_w;
                out_h = out_w / lx->aspect_ratio;
            }
        }
    }

    out_w = ig_clamp_axis_ext(out_w, lx, true,  avail_w, env->rem_px);
    out_h = ig_clamp_axis_ext(out_h, lx, false, avail_h, env->rem_px);

    lo->measure_valid  = true;
    lo->cache_avail_w  = avail_w;
    lo->cache_avail_h  = avail_h;
    lo->measure_rem_px = env->rem_px;
    lo->cache_out_w    = out_w;
    lo->cache_out_h    = out_h;
    env->cur_bp_w = prev_bp_w;
    env->cur_bp   = prev_bp;
    ig_vec2_t res = { out_w, out_h };
    return res;
}

typedef struct {
    uint32_t idx;
    float    base_main;
    float    cross_size;
    float    final_main;
    float    baseline_y;
    float    grow;
    float    shrink;
    float    mt, mr, mb, ml;
    uint32_t line_idx;
} ig_flex_item_t;

typedef struct {
    uint32_t start;
    uint32_t count;
    float    main_sum;
    float    cross_size;
    float    baseline_ascent;
} ig_flex_line_t;

static void ig_layout_flex_children(ig_solve_env_t *env, uint32_t idx,
                                     float x, float y, float w, float h,
                                     ig_rect_t child_clip) {
    ig_ctx_t *ctx = env->ctx;
    ig_nodes_soa_t *n = &ctx->nodes;
    const ig_layout_hot_t *li = &n->layout_hot[idx];
    ig_layout_out_t *lo = &n->layout_out[idx];

    float pt, pr, pb, pl;
    ig_resolve_pad(li, w, h, env->rem_px, &pt, &pr, &pb, &pl);
    pr += lo->gutter_r;
    pb += lo->gutter_b;
    float inner_w = w > (pl + pr) ? (w - pl - pr) : 0.0f;
    float inner_h = h > (pt + pb) ? (h - pt - pb) : 0.0f;

    uint8_t eff_dir = ig_layout_eff_dir(li, env->cur_bp);
    bool is_row = (eff_dir == (uint8_t)IG_DIR_ROW || eff_dir == (uint8_t)IG_DIR_ROW_REV);
    bool is_rev = (eff_dir == (uint8_t)IG_DIR_ROW_REV || eff_dir == (uint8_t)IG_DIR_COL_REV);
    bool wrap   = (li->flags & IG_LH_WRAP) != 0u;
    bool scr_x  = (li->flags & IG_LH_SCROLL_X) != 0u;
    bool scr_y  = (li->flags & IG_LH_SCROLL_Y) != 0u;
    float main_avail  = is_row ? inner_w : inner_h;
    float cross_avail = is_row ? inner_h : inner_w;
    float main_gap  = is_row ? ig_val_resolve(li->gap_x_val, li->gap_x_u, main_avail, env->rem_px, 0.0f)
                             : ig_val_resolve(li->gap_y_val, li->gap_y_u, main_avail, env->rem_px, 0.0f);
    float cross_gap = is_row ? ig_val_resolve(li->gap_y_val, li->gap_y_u, cross_avail, env->rem_px, 0.0f)
                             : ig_val_resolve(li->gap_x_val, li->gap_x_u, cross_avail, env->rem_px, 0.0f);

    /* Collect flow children */
    uint32_t n_flow = 0u;
    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        if (!n->alive[c]) continue;
        if (ig_env_node_hidden(env, c)) {
            ig_layout_clear_hidden_rect(ctx, c);
            continue;
        }
        if (ig_pos_is_in_flow(n->layout_hot[c].pos)) n_flow++;
    }

    ig_flex_item_t stack_items[32];
    ig_flex_item_t *items = stack_items;
    if (n_flow > 32u) {
        items = (ig_flex_item_t *)ig_mem_realloc(&ctx->alloc, NULL, (size_t)n_flow * sizeof(ig_flex_item_t));
        if (!items) return;
    }

    uint32_t fi = 0u;
    uint32_t iter = is_rev ? n->last_child[idx] : n->first_child[idx];
    while (iter != IG_INVALID_IDX) {
        uint32_t next = is_rev ? n->prev_sib[iter] : n->next_sib[iter];
        if (n->alive[iter] && !ig_env_node_hidden(env, iter) &&
            ig_pos_is_in_flow(n->layout_hot[iter].pos)) {
            const ig_layout_hot_t *cli = &n->layout_hot[iter];
            const ig_layout_ext_t *clx = ig_node_layout_ext_ro(ctx, iter);
            ig_flex_item_t *it = &items[fi++];
            it->idx = iter;
            ig_resolve_margin(clx, inner_w, inner_h, env->rem_px,
                               &it->mt, &it->mr, &it->mb, &it->ml);
            ig_vec2_t ms = ig_measure_node(env, iter, inner_w, inner_h);

            float basis = is_row ? ms.x : ms.y;
            if (clx && ig_len_is_definite(clx->flex_basis)) {
                basis = ig_len_resolve(clx->flex_basis, main_avail, env->rem_px, basis);
            } else if ((is_row && cli->width_u == (uint8_t)IG_LEN_GROW) ||
                       (!is_row && cli->height_u == (uint8_t)IG_LEN_GROW)) {
                basis = 0.0f;
            }
            it->base_main  = basis;
            it->final_main = basis;
            it->cross_size = is_row ? ms.y : ms.x;
            it->grow       = cli->flex_grow;
            if (it->grow <= 0.0f) {
                if (is_row && cli->width_u == (uint8_t)IG_LEN_GROW)       it->grow = cli->width_val;
                else if (!is_row && cli->height_u == (uint8_t)IG_LEN_GROW) it->grow = cli->height_val;
            }
            it->shrink     = cli->flex_shrink;
            it->line_idx   = 0u;
        }
        iter = next;
    }

    /* Partition items into flex lines (single line if !wrap, multi-line if wrap) */
    ig_flex_line_t stack_lines[16];
    ig_flex_line_t *lines = stack_lines;
    uint32_t line_cap = 16u, line_count = 0u;

    if (n_flow > 0u) {
        lines[0].start = 0u; lines[0].count = 0u; lines[0].main_sum = 0.0f; lines[0].cross_size = 0.0f;
        line_count = 1u;
        for (uint32_t i = 0; i < n_flow; i++) {
            float m_ext = items[i].base_main + (is_row ? (items[i].ml + items[i].mr) : (items[i].mt + items[i].mb));
            float c_ext = items[i].cross_size + (is_row ? (items[i].mt + items[i].mb) : (items[i].ml + items[i].mr));
            ig_flex_line_t *cur = &lines[line_count - 1u];
            if (wrap && cur->count > 0u && main_avail > 0.0f &&
                (cur->main_sum + main_gap + m_ext) > main_avail + 0.01f) {
                if (line_count >= line_cap) {
                    uint32_t ncap = line_cap * 2u;
                    ig_flex_line_t *nl = (ig_flex_line_t *)ig_mem_realloc(
                        &ctx->alloc, lines == stack_lines ? NULL : lines,
                        (size_t)ncap * sizeof(ig_flex_line_t));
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
        ig_flex_line_t *ln = &lines[l];
        float free_m = main_avail - ln->main_sum;
        bool main_changed = false;

        if (free_m > 0.0f) {
            float grow_sum = 0.0f;
            for (uint32_t k = 0; k < ln->count; k++) grow_sum += items[ln->start + k].grow;
            if (grow_sum > 0.0f) {
                for (uint32_t k = 0; k < ln->count; k++) {
                    ig_flex_item_t *it = &items[ln->start + k];
                    if (it->grow > 0.0f) {
                        const ig_layout_ext_t *clx = ig_node_layout_ext_ro(ctx, it->idx);
                        float target = it->base_main + free_m * (it->grow / grow_sum);
                        it->final_main = ig_clamp_axis_ext(target, clx, is_row, main_avail, env->rem_px);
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
                    ig_flex_item_t *it = &items[ln->start + k];
                    float w_sh = it->shrink * fmaxf(1.0f, it->base_main);
                    float target = it->base_main - deficit * (w_sh / shrink_sum);
                    const ig_layout_ext_t *clx = ig_node_layout_ext_ro(ctx, it->idx);
                    it->final_main = ig_clamp_axis_ext(target, clx, is_row, main_avail, env->rem_px);
                    main_changed = true;
                }
            }
        }

        if (is_row && main_changed) {
            float new_cross = 0.0f;
            for (uint32_t k = 0; k < ln->count; k++) {
                ig_flex_item_t *it = &items[ln->start + k];
                if (it->final_main > 0.5f && fabsf(it->final_main - inner_w) > 0.5f &&
                    !ig_unit_is_definite(n->layout_hot[it->idx].height_u)) {
                    ig_vec2_t rm = ig_measure_node(env, it->idx, it->final_main, inner_h);
                    it->cross_size = rm.y;
                }
                float ce = it->cross_size + it->mt + it->mb;
                if (ce > new_cross) new_cross = ce;
            }
            ln->cross_size = new_cross;
        }

        ln->baseline_ascent = 0.0f;
        if (g_ig_baseline_hooks_registered && is_row && ctx->baseline_y_fn) {
            float max_asc = 0.0f, max_desc = 0.0f;
            bool any_bl = false;
            for (uint32_t k = 0; k < ln->count; k++) {
                ig_flex_item_t *it = &items[ln->start + k];
                const ig_layout_hot_t *cli = &n->layout_hot[it->idx];
                ig_align_t al = (cli->align_self != (uint8_t)IG_ALIGN_AUTO)
                              ? (ig_align_t)cli->align_self : (ig_align_t)li->align_items;
                if (al == IG_ALIGN_BASELINE) {
                    it->baseline_y = ctx->baseline_y_fn(env, it->idx, it->final_main, it->cross_size);
                    float asc  = it->mt + it->baseline_y;
                    float desc = it->cross_size + it->mb - it->baseline_y;
                    if (!any_bl || asc  > max_asc)  max_asc  = asc;
                    if (!any_bl || desc > max_desc) max_desc = desc;
                    any_bl = true;
                }
            }
            if (any_bl) {
                ln->baseline_ascent = max_asc;
                if (max_asc + max_desc > ln->cross_size) {
                    ln->cross_size = max_asc + max_desc;
                }
            }
        }
    }

    /* Single-line cross sizing: match cross_avail, and in non-scroll_x columns never inflate above cross_avail */
    if (line_count == 1u && !wrap) {
        bool has_cross = is_row ? (ig_unit_is_definite(li->height_u) || li->height_u == (uint8_t)IG_LEN_GROW || cross_avail > 0.0f)
                                : (ig_unit_is_definite(li->width_u)  || li->width_u  == (uint8_t)IG_LEN_GROW || cross_avail > 0.0f);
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
            case IG_CENTER:        cross_cursor = free_c * 0.5f; break;
            case IG_END:           cross_cursor = free_c; break;
            case IG_SPACE_BETWEEN: line_extra_gap = cross_gap + free_c / (float)(line_count - 1u); break;
            case IG_SPACE_AROUND:  line_extra_gap = cross_gap + free_c / (float)line_count; cross_cursor = (free_c / (float)line_count) * 0.5f; break;
            case IG_SPACE_EVENLY:  line_extra_gap = cross_gap + free_c / (float)(line_count + 1u); cross_cursor = free_c / (float)(line_count + 1u); break;
            default: break;
        }
    }

    float max_content_x = pl;
    float max_content_y = pt;

    for (uint32_t l = 0; l < line_count; l++) {
        ig_flex_line_t *ln = &lines[l];
        float used = ln->count > 1u ? main_gap * (float)(ln->count - 1u) : 0.0f;
        for (uint32_t k = 0; k < ln->count; k++) {
            ig_flex_item_t *it = &items[ln->start + k];
            used += it->final_main + (is_row ? (it->ml + it->mr) : (it->mt + it->mb));
        }
        float free_m = main_avail - used;

        float main_cursor = 0.0f;
        float item_gap    = main_gap;
        if (free_m > 0.0f) {
            switch (li->justify) {
                case IG_CENTER:        main_cursor = free_m * 0.5f; break;
                case IG_END:           main_cursor = free_m; break;
                case IG_SPACE_BETWEEN: if (ln->count > 1u) item_gap = main_gap + free_m / (float)(ln->count - 1u); break;
                case IG_SPACE_AROUND:  if (ln->count > 0u) { float s = free_m / (float)ln->count; item_gap = main_gap + s; main_cursor = s * 0.5f; } break;
                case IG_SPACE_EVENLY:  if (ln->count > 0u) { float s = free_m / (float)(ln->count + 1u); item_gap = main_gap + s; main_cursor = s; } break;
                default: break;
            }
        }

        for (uint32_t k = 0; k < ln->count; k++) {
            ig_flex_item_t *it = &items[ln->start + k];
            const ig_layout_hot_t *cli = &n->layout_hot[it->idx];
            ig_align_t al = (cli->align_self != (uint8_t)IG_ALIGN_AUTO)
                           ? (ig_align_t)cli->align_self : (ig_align_t)li->align_items;

            float m_lead  = is_row ? it->ml : it->mt;
            float m_trail = is_row ? it->mr : it->mb;
            float c_lead  = is_row ? it->mt : it->ml;
            float c_trail = is_row ? it->mb : it->mr;

            float c_size = it->cross_size;
            const ig_layout_ext_t *clx_ar = ig_node_layout_ext_ro(ctx, it->idx);
            bool has_ar = (clx_ar && isfinite(clx_ar->aspect_ratio) && clx_ar->aspect_ratio > 0.001f);
            bool cross_def = is_row
                           ? (ig_unit_is_definite(cli->height_u) || (has_ar && ig_unit_is_definite(cli->width_u)))
                           : (ig_unit_is_definite(cli->width_u)  || (has_ar && ig_unit_is_definite(cli->height_u)));
            if (al == IG_STRETCH && !cross_def) {
                float stretch_t = ln->cross_size - c_lead - c_trail;
                if (stretch_t > 0.0f) {
                    const ig_layout_ext_t *clx = ig_node_layout_ext_ro(ctx, it->idx);
                    c_size = ig_clamp_axis_ext(stretch_t, clx, !is_row, ln->cross_size, env->rem_px);
                }
            } else if (!is_row && !scr_x && !cross_def && cross_avail > 0.0f) {
                float max_c = cross_avail > (c_lead + c_trail) ? (cross_avail - c_lead - c_trail) : 0.0f;
                if (c_size > max_c) {
                    const ig_layout_ext_t *clx = ig_node_layout_ext_ro(ctx, it->idx);
                    c_size = ig_clamp_axis_ext(max_c, clx, true, cross_avail, env->rem_px);
                }
            }

            float c_off = c_lead;
            float rem_c = ln->cross_size - (c_size + c_lead + c_trail);
            if (g_ig_baseline_hooks_registered && is_row && ctx->baseline_y_fn && al == IG_ALIGN_BASELINE) c_off = ln->baseline_ascent - it->baseline_y;
            else if (al == IG_CENTER)                                    c_off += rem_c * 0.5f;
            else if (al == IG_END)                                       c_off += rem_c;

            float cx = is_row ? (x + pl + main_cursor + m_lead - lo->scroll_x)
                              : (x + pl + cross_cursor + c_off - lo->scroll_x);
            float cy = is_row ? (y + pt + cross_cursor + c_off - lo->scroll_y)
                              : (y + pt + main_cursor + m_lead - lo->scroll_y);
            float cw = is_row ? it->final_main : c_size;
            float ch = is_row ? c_size : it->final_main;

            ig_layout_node(env, it->idx, cx, cy, cw, ch, child_clip);

            uint8_t cflags = n->layout_hot[it->idx].flags;
            float ext_w = (scr_x && !(cflags & (IG_LH_SCROLL_X | IG_LH_CLIP_OVERFLOW)))
                        ? fmaxf(cw, n->layout_out[it->idx].content_w) : cw;
            float ext_h = (scr_y && !(cflags & (IG_LH_SCROLL_Y | IG_LH_CLIP_OVERFLOW)))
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

    if (items != stack_items) ig_mem_free(&ctx->alloc, items);
    if (lines != stack_lines) ig_mem_free(&ctx->alloc, lines);
}

static void ig_layout_grid_children(ig_solve_env_t *env, uint32_t idx,
                                     float x, float y, float w, float h,
                                     ig_rect_t child_clip) {
    ig_ctx_t *ctx = env->ctx;
    ig_nodes_soa_t *n = &ctx->nodes;
    const ig_layout_hot_t *li = &n->layout_hot[idx];
    const ig_grid_data_t  *gd = ig_node_grid_ro(ctx, idx);
    ig_layout_out_t *lo = &n->layout_out[idx];

    float pt, pr, pb, pl;
    ig_resolve_pad(li, w, h, env->rem_px, &pt, &pr, &pb, &pl);
    pr += lo->gutter_r;
    pb += lo->gutter_b;
    float inner_w = w > (pl + pr) ? (w - pl - pr) : 0.0f;
    float inner_h = h > (pt + pb) ? (h - pt - pb) : 0.0f;
    float gx = ig_val_resolve(li->gap_x_val, li->gap_x_u, inner_w, env->rem_px, 0.0f);
    float gy = ig_val_resolve(li->gap_y_val, li->gap_y_u, inner_h, env->rem_px, 0.0f);

    ig_grid_track_t eff_cols[IG_GRID_MAX_TRACKS];
    uint32_t ncol = 1u;
    if (gd && gd->grid_auto_fit) {
        uint32_t g_items = 0u;
        for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
            if (n->alive[c] && !ig_env_node_hidden(env, c) &&
                ig_pos_is_in_flow(n->layout_hot[c].pos)) g_items++;
        }
        float mn = fmaxf(1.0f, ig_track_min_px(gd->grid_auto_fit_track, inner_w, env->rem_px));
        float raw_cols = floorf((inner_w + gx) / fmaxf(1.0f, mn + gx));
        ncol = (isfinite(raw_cols) && raw_cols >= 1.0f) ? (uint32_t)fminf(raw_cols, (float)IG_GRID_MAX_TRACKS) : 1u;
        if (g_items > 0u && ncol > g_items) ncol = g_items;
        if (ncol < 1u) ncol = 1u;
        if (ncol > IG_GRID_MAX_TRACKS) ncol = IG_GRID_MAX_TRACKS;
        if (ncol == 1u && mn > inner_w && inner_w > 0.0f) {
            memset(&eff_cols[0], 0, sizeof(eff_cols[0]));
            eff_cols[0].kind = IG_TRACK_FR;
            eff_cols[0].val  = 1.0f;
        } else {
            for (uint32_t c = 0; c < ncol; c++) eff_cols[c] = gd->grid_auto_fit_track;
        }
    } else if (gd && gd->grid_col_count > 0u) {
        ncol = gd->grid_col_count;
        memcpy(eff_cols, gd->grid_cols, (size_t)ncol * sizeof(ig_grid_track_t));
    } else {
        eff_cols[0].kind = IG_TRACK_FR; eff_cols[0].val = 1.0f;
    }

    float col_w[IG_GRID_MAX_TRACKS];
    float col_x[IG_GRID_MAX_TRACKS];
    ig_solve_grid_tracks(eff_cols, ncol, inner_w, gx, env->rem_px, col_w);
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
    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        if (!n->alive[c]) continue;
        if (ig_env_node_hidden(env, c)) {
            ig_layout_clear_hidden_rect(ctx, c);
            continue;
        }
        if (ig_pos_is_in_flow(n->layout_hot[c].pos)) n_flow++;
    }
    if (n_flow == 0u) {
        lo->content_w = pl + pr;
        lo->content_h = pt + pb;
        return;
    }

    grid_cell_t *cells = (grid_cell_t *)ig_mem_calloc(&ctx->alloc, n_flow, sizeof(grid_cell_t));
    if (!cells) return;

    uint32_t cur_col = 0u, cur_row = 0u, max_row = 0u, ci = 0u;
    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        if (!n->alive[c] || ig_env_node_hidden(env, c)) continue;
        if (!ig_pos_is_in_flow(n->layout_hot[c].pos)) continue;
        const ig_layout_hot_t *cli = &n->layout_hot[c];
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
        ig_vec2_t ms = ig_measure_node(env, c, cw, inner_h);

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
    float *row_h = (float *)ig_mem_calloc(&ctx->alloc, nrow, sizeof(float));
    float *row_y = (float *)ig_mem_calloc(&ctx->alloc, nrow, sizeof(float));
    if (row_h && row_y) {
        if (gd && gr_cnt > 0u) {
            ig_solve_grid_tracks(gd->grid_rows, gr_cnt, inner_h, gy, env->rem_px, row_h);
        }
        for (uint32_t i = 0; i < ci; i++) {
            if (cells[i].rspan == 1u && cells[i].row < nrow) {
                bool explicit_r = (gd && cells[i].row < gr_cnt &&
                                   gd->grid_rows[cells[i].row].kind != IG_TRACK_AUTO);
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
            ig_layout_node(env, cells[i].idx, gx_pos, gy_pos, cells[i].cell_w, ch, child_clip);
        }
        lo->content_w = pl + pr + (cx_acc > gx ? (cx_acc - gx) : 0.0f);
        lo->content_h = pt + pb + (ry_acc > gy ? (ry_acc - gy) : 0.0f);
    }

    ig_mem_free(&ctx->alloc, row_h);
    ig_mem_free(&ctx->alloc, row_y);
    ig_mem_free(&ctx->alloc, cells);
}

static void ig_layout_node(ig_solve_env_t *env, uint32_t idx, float x, float y,
                            float w, float h, ig_rect_t clip);

static void ig_abs_axis_measure(ig_len_t a, ig_len_t b, uint8_t u, float parent_sz, float rem_px,
                                float *out_a, float *out_b, bool *out_has_a, bool *out_has_b,
                                bool *out_stretch, float *out_avail) {
    bool ha = (ig_len_unit(a) != IG_LEN_AUTO);
    bool hb = (ig_len_unit(b) != IG_LEN_AUTO);
    float ap = ha ? ig_len_resolve(a, parent_sz, rem_px, 0.0f) : 0.0f;
    float bp = hb ? ig_len_resolve(b, parent_sz, rem_px, 0.0f) : 0.0f;
    bool st = (ha && hb && !ig_unit_is_definite(u));
    *out_a = ap; *out_b = bp; *out_has_a = ha; *out_has_b = hb; *out_stretch = st;
    *out_avail = st ? fmaxf(0.0f, parent_sz - ap - bp) : parent_sz;
}

static float ig_abs_axis_size(bool stretch, float meas_avail, float val, uint8_t u,
                              float meas_sz, float parent_sz, const ig_layout_ext_t *clx,
                              bool is_x, float rem_px) {
    if (stretch) return ig_clamp_axis_ext(meas_avail, clx, is_x, parent_sz, rem_px);
    return ig_unit_is_definite(u) ? ig_val_resolve(val, u, parent_sz, rem_px, meas_sz) : meas_sz;
}

static void ig_layout_abs_child(ig_solve_env_t *env, uint32_t idx, uint32_t c,
                                float x, float y, float w, float h,
                                ig_rect_t clip, ig_rect_t child_clip) {
    ig_ctx_t *ctx = env->ctx;
    ig_nodes_soa_t *n = &ctx->nodes;
    const ig_layout_hot_t *li  = &n->layout_hot[idx];
    ig_layout_out_t       *lo  = &n->layout_out[idx];
    const ig_layout_hot_t *cli = &n->layout_hot[c];
    const ig_layout_ext_t *clx = ig_node_layout_ext_ro(ctx, c);
    ig_len_t l_in = clx ? clx->inset.left   : ig_auto();
    ig_len_t r_in = clx ? clx->inset.right  : ig_auto();
    ig_len_t t_in = clx ? clx->inset.top    : ig_auto();
    ig_len_t b_in = clx ? clx->inset.bottom : ig_auto();
    float l_px, r_px, t_px, b_px, meas_aw, meas_ah;
    bool has_l, has_r, has_t, has_b, stretch_w, stretch_h;
    ig_abs_axis_measure(l_in, r_in, cli->width_u,  w, env->rem_px, &l_px, &r_px, &has_l, &has_r, &stretch_w, &meas_aw);
    ig_abs_axis_measure(t_in, b_in, cli->height_u, h, env->rem_px, &t_px, &b_px, &has_t, &has_b, &stretch_h, &meas_ah);
    ig_vec2_t cs = ig_measure_node(env, c, meas_aw, meas_ah);
    float cw = ig_abs_axis_size(stretch_w, meas_aw, cli->width_val,  cli->width_u,  cs.x, w, clx, true,  env->rem_px);
    float ch = ig_abs_axis_size(stretch_h, meas_ah, cli->height_val, cli->height_u, cs.y, h, clx, false, env->rem_px);
    if (clx && isfinite(clx->aspect_ratio) && clx->aspect_ratio > 0.001f) {
        if (stretch_w && !stretch_h && !ig_unit_is_definite(cli->height_u)) {
            ch = ig_clamp_axis_ext(cw / clx->aspect_ratio, clx, false, h, env->rem_px);
        } else if (stretch_h && !stretch_w && !ig_unit_is_definite(cli->width_u)) {
            cw = ig_clamp_axis_ext(ch * clx->aspect_ratio, clx, true, w, env->rem_px);
        }
    }
    float ix = has_l ? l_px : (has_r ? (w - r_px - cw) : (clx ? ig_len_resolve(clx->inset_x, w, env->rem_px, 0.0f) : 0.0f));
    float iy = has_t ? t_px : (has_b ? (h - b_px - ch) : (clx ? ig_len_resolve(clx->inset_y, h, env->rem_px, 0.0f) : 0.0f));
    bool is_portal_root = (li->flags & IG_LH_PORTAL_ROOT) != 0u;
    ig_rect_t abs_clip = is_portal_root ? ig_rect_intersect(clip, lo->rect) : child_clip;
    float abs_x = is_portal_root ? (x + ix) : (x + ix - lo->scroll_x);
    float abs_y = is_portal_root ? (y + iy) : (y + iy - lo->scroll_y);
    ig_layout_node(env, c, abs_x, abs_y, cw, ch, abs_clip);
    if (!is_portal_root) {
        float abs_r = ix + fmaxf(cw, n->layout_out[c].content_w);
        float abs_b = iy + fmaxf(ch, n->layout_out[c].content_h);
        if (abs_r > lo->content_w) lo->content_w = abs_r;
        if (abs_b > lo->content_h) lo->content_h = abs_b;
    }
}

static void ig_layout_node(ig_solve_env_t *env, uint32_t idx, float x, float y,
                            float w, float h, ig_rect_t clip) {
    ig_ctx_t *ctx = env->ctx;
    ig_nodes_soa_t *n = &ctx->nodes;
    const ig_layout_hot_t *li = &n->layout_hot[idx];
    ig_layout_out_t *lo = &n->layout_out[idx];

    if (ig_env_node_hidden(env, idx)) {
        ig_layout_clear_hidden_rect(ctx, idx);
        return;
    }

    /* Incremental dirty-subtree skip: if clean & same size & same placement rem_px, skip or shift O(k)! */
    if (!(n->dirty[idx] & (IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE)) &&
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
            ig_shift_subtree(ctx, idx, dx, dy, clip);
        }
        return;
    }

    float    prev_bp_w = env->cur_bp_w;
    ig_bp_t prev_bp   = env->cur_bp;
    env->cur_bp_w = ig_env_scope_w(env, idx);
    env->cur_bp   = (env->cur_bp_w != prev_bp_w)
                  ? ig_breakpoint(&ctx->tokens, env->cur_bp_w)
                  : prev_bp;

    env->visits++;
    lo->rect.x    = x;
    lo->rect.y    = y;
    lo->rect.w    = w;
    lo->rect.h    = h;
    lo->clip_rect = clip;

    ig_rect_t child_clip = clip;
    bool scr_x = (li->flags & IG_LH_SCROLL_X) != 0u;
    bool scr_y = (li->flags & IG_LH_SCROLL_Y) != 0u;
    if (scr_x || scr_y || (li->flags & IG_LH_CLIP_OVERFLOW)) {
        child_clip = ig_rect_intersect(clip, lo->rect);
    }

    /* Clamp scroll before positioning children */
    if (!scr_x) lo->scroll_x = 0.0f;
    if (!scr_y) lo->scroll_y = 0.0f;
    lo->gutter_r = 0.0f;
    lo->gutter_b = 0.0f;

    if (n->first_child[idx] != IG_INVALID_IDX) {
        if (li->display == IG_DISPLAY_GRID) {
            ig_layout_grid_children(env, idx, x, y, w, h, child_clip);
        } else {
            ig_layout_flex_children(env, idx, x, y, w, h, child_clip);
        }

        /* Automatic scrollbar gutter reservation when overflowing (bounded <= 2 passes) */
        if ((li->flags & IG_LH_AUTO_GUTTER) && (scr_y || scr_x)) {
            float pt, pr, pb, pl;
            ig_resolve_pad(li, w, h, env->rem_px, &pt, &pr, &pb, &pl);
            float gutter = fmaxf(14.0f, 0.95f * env->rem_px);
            for (int gp = 0; gp < 2; gp++) {
                float want_r = (scr_y && lo->content_h > h + 1.0f && pr < gutter) ? (gutter - pr) : 0.0f;
                float want_b = (scr_x && lo->content_w > w + 1.0f && pb < gutter) ? (gutter - pb) : 0.0f;
                if (want_r <= lo->gutter_r + 0.25f && want_b <= lo->gutter_b + 0.25f) break;
                if (want_r > lo->gutter_r) lo->gutter_r = want_r;
                if (want_b > lo->gutter_b) lo->gutter_b = want_b;
                if (li->display == IG_DISPLAY_GRID) {
                    ig_layout_grid_children(env, idx, x, y, w, h, child_clip);
                } else {
                    ig_layout_flex_children(env, idx, x, y, w, h, child_clip);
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
            for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
                if (!n->alive[c] || ig_env_node_hidden(env, c)) continue;
                if (!ig_pos_is_in_flow(n->layout_hot[c].pos)) continue;
                ig_shift_subtree(ctx, c, clamp_dx, clamp_dy, child_clip);
            }
        }

        /* Position out-of-flow ABSOLUTE children and queue ANCHORED children */
        for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
            if (!n->alive[c]) continue;
            if (ig_env_node_hidden(env, c)) {
                ig_layout_clear_hidden_rect(ctx, c);
                continue;
            }
            if (n->layout_hot[c].pos == (uint8_t)IG_POS_ABSOLUTE) {
                ig_layout_abs_child(env, idx, c, x, y, w, h, clip, child_clip);
            } else if (n->layout_hot[c].pos == (uint8_t)IG_POS_ANCHORED) {
                ig_env_record_anchored(env, c);
            }
        }
    } else {
        lo->content_w = w;
        lo->content_h = h;
    }

    if (n->kind[idx] == IG_NODE_TEXT) {
        ig_node_content_t *cn = ig_node_content_mut_if(ctx, idx);
        if (cn) {
            if (cn->overflow == IG_TEXT_ELLIPSIS) {
                cn->is_truncated = ig_text_node_is_truncated(ctx, idx);
            }
            if (cn->wrap) {
                float pt, pr, pb, pl;
                ig_resolve_pad(li, w, h, env->rem_px, &pt, &pr, &pb, &pl);
                float box_w = w > (pl + pr) ? (w - pl - pr) : 0.0f;
                if (box_w <= 0.5f) {
                    cn->needs_prewrap      = false;
                    cn->prewrap_valid      = true;
                    cn->prewrap_measured_w = box_w;
                    cn->prewrap_rem_px     = env->rem_px;
                } else if (!cn->prewrap_valid ||
                           fabsf(cn->prewrap_measured_w - box_w) > 0.25f ||
                           fabsf(cn->prewrap_rem_px - env->rem_px) >= 0.01f) {
                    bool needs_prewrap = false;
                    (void)ig_layout_measure_text_node_ex(ctx, idx, box_w, &needs_prewrap);
                    cn->needs_prewrap      = needs_prewrap;
                    cn->prewrap_valid      = true;
                    cn->prewrap_measured_w = box_w;
                    cn->prewrap_rem_px     = env->rem_px;
                }
            } else {
                cn->needs_prewrap      = false;
                cn->prewrap_valid      = true;
                cn->prewrap_measured_w = w;
                cn->prewrap_rem_px     = env->rem_px;
            }
        }
    }

    lo->place_valid  = true;
    lo->place_rem_px = env->rem_px;
    n->dirty[idx] &= (uint8_t)~(IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE);
    env->cur_bp_w = prev_bp_w;
    env->cur_bp   = prev_bp;
}

static void ig_layout_solve_anchored(ig_solve_env_t *env) {
    ig_ctx_t *ctx = env->ctx;
    ig_nodes_soa_t *n = &ctx->nodes;
    ig_rect_t vp = { 0.0f, 0.0f, env->win_w, env->win_h };
    float margin = 8.0f;

    for (uint32_t i = 0; i < env->anchored_count; i++) {
        uint32_t idx = env->anchored_list[i];
        if (!n->alive[idx]) continue;
        float    prev_bp_w = env->cur_bp_w;
        ig_bp_t prev_bp   = env->cur_bp;
        if (ctx->bp_scope_count > 0u) {
            env->cur_bp_w = ig_node_bp_width_idx(ctx, idx);
            env->cur_bp   = ig_breakpoint(&ctx->tokens, env->cur_bp_w);
        }
        const ig_layout_hot_t *li = &n->layout_hot[idx];
        ig_layout_ext_t *lx = ig_node_layout_ext_mut_if(ctx, idx);
        uint32_t aidx = 0u;
        ig_rect_t arect = { 0, 0, 0, 0 };
        if (lx) {
            if (ig_node_resolve(ctx, lx->anchor, &aidx)) {
                ig_rect_t ar = n->layout_out[aidx].rect;
                if (ar.w > 0.0f || ar.h > 0.0f) {
                    arect                    = ar;
                    lx->last_anchor_rect     = ar;
                    lx->has_last_anchor_rect = true;
                } else if (lx->has_last_anchor_rect) {
                    arect = lx->last_anchor_rect;
                } else {
                    arect = ar;
                }
            } else if (lx->has_last_anchor_rect) {
                arect = lx->last_anchor_rect;
            }
        }

        ig_rect_t bounds  = vp;
        ig_rect_t clip_vp = vp;
        bool in_portal = false;
        uint32_t par = n->parent[idx];
        if (par != IG_INVALID_IDX && n->alive[par] &&
            (n->layout_hot[par].flags & IG_LH_PORTAL_ROOT) != 0u) {
            ig_rect_t pr = n->layout_out[par].rect;
            if (pr.w >= 1.0f && pr.h >= 1.0f) {
                bounds    = pr;
                clip_vp   = ig_rect_intersect(n->layout_out[par].clip_rect, pr);
                in_portal = true;
            }
        }

        float avail_w = fmaxf(1.0f, bounds.w - margin * 2.0f);
        float avail_h = fmaxf(1.0f, bounds.h - margin * 2.0f);
        ig_vec2_t ms = ig_measure_node(env, idx, avail_w, avail_h);
        float w = ig_clamp_axis_ext(ms.x, lx, true,  bounds.w, env->rem_px);
        float h = ig_clamp_axis_ext(ms.y, lx, false, bounds.h, env->rem_px);
        float off = lx ? lx->anchor_offset_px : 0.0f;
        ig_side_t side = lx ? (ig_side_t)lx->anchor_side : IG_SIDE_BOTTOM;
        uint8_t a_align = lx ? lx->anchor_align : (uint8_t)IG_START;
        bool flip_clamp = (li->flags & IG_LH_FLIP_CLAMP) != 0u;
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
            if (side == IG_SIDE_BOTTOM && (arect.y + arect.h + off + h > by1 - margin) &&
                (arect.y - off - h >= by0 + margin)) {
                side = IG_SIDE_TOP;
            } else if (side == IG_SIDE_TOP && (arect.y - off - h < by0 + margin) &&
                       (arect.y + arect.h + off + h <= by1 - margin)) {
                side = IG_SIDE_BOTTOM;
            } else if (side == IG_SIDE_RIGHT && (arect.x + arect.w + off + w > bx1 - margin) &&
                       (arect.x - off - w >= bx0 + margin)) {
                side = IG_SIDE_LEFT;
            } else if (side == IG_SIDE_LEFT && (arect.x - off - w < bx0 + margin) &&
                       (arect.x + arect.w + off + w <= bx1 - margin)) {
                side = IG_SIDE_RIGHT;
            }
        }

        float px = arect.x, py = arect.y;
        switch (side) {
            case IG_SIDE_BOTTOM: py = arect.y + arect.h + off; break;
            case IG_SIDE_TOP:    py = arect.y - h - off; break;
            case IG_SIDE_RIGHT:  px = arect.x + arect.w + off; break;
            case IG_SIDE_LEFT:   px = arect.x - w - off; break;
        }

        if (side == IG_SIDE_BOTTOM || side == IG_SIDE_TOP) {
            if (a_align == (uint8_t)IG_CENTER)   px = arect.x + (arect.w - w) * 0.5f;
            else if (a_align == (uint8_t)IG_END) px = arect.x + arect.w - w;
        } else {
            if (a_align == (uint8_t)IG_CENTER)   py = arect.y + (arect.h - h) * 0.5f;
            else if (a_align == (uint8_t)IG_END) py = arect.y + arect.h - h;
        }

        if (flip_clamp) {
            float min_x = bx0 + margin;
            float min_y = by0 + margin;
            float max_x = bx1 - w - margin;
            float max_y = by1 - h - margin;
            px = ig_clampf(px, min_x, max_x > min_x ? max_x : min_x);
            py = ig_clampf(py, min_y, max_y > min_y ? max_y : min_y);
        }

        n->dirty[idx] |= IG_DIRTY_LAYOUT;
        ig_layout_node(env, idx, px, py, w, h, clip_vp);
        env->cur_bp_w = prev_bp_w;
        env->cur_bp   = prev_bp;
    }
}

/* ==================== Scope-Owned Post-Layout Geometry Observers ==================== */

static void ig_layout_obs_release_idx(ig_ctx_t *ctx, uint32_t idx) {
    ig_layout_obs_pool_t *p = &ctx->layout_obs;
    if (idx >= p->count) return;
    ig_layout_obs_rec_t *r = &p->items[idx];
    if (!r->alive) return;

    uint32_t sidx = r->owner_scope;
    if (sidx != IG_INVALID_IDX && sidx < ctx->scopes.count) {
        uint32_t *pp = &ctx->scopes.first_layout_obs[sidx];
        while (*pp != IG_INVALID_IDX) {
            if (*pp == idx) {
                *pp = r->scope_next;
                break;
            }
            pp = &p->items[*pp].scope_next;
        }
    }

    r->alive       = false;
    r->generation  = ig_gen_next(r->generation);
    r->owner_scope = IG_INVALID_IDX;
    r->scope_next  = IG_INVALID_IDX;
    r->node        = IG_NODE_NULL;
    r->cb          = NULL;
    r->ud          = NULL;
    r->has_fired   = false;
    if (p->alive_count > 0u) p->alive_count--;

    if (p->free_count >= p->free_cap) {
        uint32_t ncap = p->free_cap ? (p->free_cap * 2u) : 16u;
        uint32_t *nf = (uint32_t *)ig_mem_realloc(
            &ctx->alloc, p->free_stack, (size_t)ncap * sizeof(uint32_t));
        if (nf) { p->free_stack = nf; p->free_cap = ncap; }
    }
    if (p->free_count < p->free_cap) p->free_stack[p->free_count++] = idx;
}

void ig_node_on_layout(ig_ctx_t *ctx, ig_node_t node, ig_layout_cb_t cb, void *ud) {
    if (!ctx || !cb || !ig_node_is_alive(ctx, node)) return;
    uint32_t sidx = IG_INVALID_IDX;
    if (!ig_scope_resolve(ctx, ig_scope_current(ctx), &sidx)) sidx = IG_INVALID_IDX;

    ig_layout_obs_pool_t *p = &ctx->layout_obs;
    uint32_t idx = 0u;
    if (p->free_count > 0u) {
        idx = p->free_stack[--p->free_count];
    } else {
        if (p->count >= p->cap) {
            uint32_t ncap = p->cap ? (p->cap * 2u) : 16u;
            if (ncap > IG_HANDLE_MAX_SLOTS) return;
            ig_layout_obs_rec_t *ni = (ig_layout_obs_rec_t *)ig_mem_realloc(
                &ctx->alloc, p->items, (size_t)ncap * sizeof(ig_layout_obs_rec_t));
            if (!ni) return;
            memset(ni + p->cap, 0, (size_t)(ncap - p->cap) * sizeof(ig_layout_obs_rec_t));
            for (uint32_t k = p->cap; k < ncap; k++) {
                ni[k].generation  = 1u;
                ni[k].owner_scope = IG_INVALID_IDX;
                ni[k].scope_next  = IG_INVALID_IDX;
            }
            p->items = ni;
            p->cap   = ncap;
        }
        idx = p->count++;
    }

    ig_layout_obs_rec_t *r = &p->items[idx];
    uint16_t gen = r->generation ? r->generation : 1u;
    r->alive       = true;
    r->generation  = gen;
    r->owner_scope = sidx;
    r->scope_next  = (sidx != IG_INVALID_IDX) ? ctx->scopes.first_layout_obs[sidx] : IG_INVALID_IDX;
    r->node        = node;
    r->cb          = cb;
    r->ud          = ud;
    r->last_rect   = (ig_rect_t){ 0.0f, 0.0f, 0.0f, 0.0f };
    r->has_fired   = false;
    if (sidx != IG_INVALID_IDX) ctx->scopes.first_layout_obs[sidx] = idx;
    p->alive_count++;
}

void ig_layout_cancel_scope_obs(ig_ctx_t *ctx, uint32_t scope_idx) {
    if (!ctx || scope_idx >= ctx->scopes.count) return;
    uint32_t cur = ctx->scopes.first_layout_obs[scope_idx];
    ctx->scopes.first_layout_obs[scope_idx] = IG_INVALID_IDX;
    while (cur != IG_INVALID_IDX) {
        uint32_t next = ctx->layout_obs.items[cur].scope_next;
        ctx->layout_obs.items[cur].owner_scope = IG_INVALID_IDX;
        ctx->layout_obs.items[cur].scope_next  = IG_INVALID_IDX;
        ig_layout_obs_release_idx(ctx, cur);
        cur = next;
    }
}

void ig_layout_cancel_node_obs(ig_ctx_t *ctx, ig_node_t node) {
    if (!ctx || ctx->layout_obs.alive_count == 0u || ig_node_is_null(node)) return;
    ig_layout_obs_pool_t *p = &ctx->layout_obs;
    for (uint32_t i = 0u; i < p->count; i++) {
        if (p->items[i].alive && ig_node_eq(p->items[i].node, node)) {
            ig_layout_obs_release_idx(ctx, i);
            if (p->alive_count == 0u) break;
        }
    }
}

void ig_layout_shutdown_ctx(ig_ctx_t *ctx) {
    if (!ctx) return;
    ig_mem_free(&ctx->alloc, ctx->layout_obs.items);
    ig_mem_free(&ctx->alloc, ctx->layout_obs.free_stack);
    memset(&ctx->layout_obs, 0, sizeof(ctx->layout_obs));
    ctx->in_layout_obs_notify = false;
}

typedef struct {
    uint32_t idx;
    uint16_t gen;
} ig_layout_obs_snap_t;

static void ig_layout_notify_observers(ig_ctx_t *ctx, uint32_t widx) {
    ig_layout_obs_pool_t *p = &ctx->layout_obs;
    if (p->alive_count == 0u) return;

    ig_layout_obs_snap_t stack_snap[64];
    ig_layout_obs_snap_t *snap = stack_snap;
    uint32_t snap_cnt = 0u, snap_cap = 64u;

    for (uint32_t i = 0u; i < p->count; i++) {
        if (!p->items[i].alive) continue;
        uint32_t nidx = 0u;
        if (!ig_node_resolve(ctx, p->items[i].node, &nidx)) continue;
        if (ctx->nodes.window_idx[nidx] != (uint16_t)widx) continue;
        if (snap_cnt >= snap_cap) {
            uint32_t ncap = snap_cap * 2u;
            ig_layout_obs_snap_t *ns = (ig_layout_obs_snap_t *)ig_mem_realloc(
                &ctx->alloc, snap == stack_snap ? NULL : snap,
                (size_t)ncap * sizeof(ig_layout_obs_snap_t));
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
        ig_layout_obs_rec_t *r = &p->items[oi];
        if (!r->alive || r->generation != snap[s].gen || !r->cb) continue;

        uint32_t nidx = 0u;
        if (!ig_node_resolve(ctx, r->node, &nidx)) {
            ig_layout_obs_release_idx(ctx, oi);
            continue;
        }
        if (ctx->nodes.window_idx[nidx] != (uint16_t)widx) continue;

        ig_rect_t cur = ctx->nodes.layout_out[nidx].rect;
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
        ig_node_t      nd = r->node;
        ig_layout_cb_t cb = r->cb;
        void           *ud = r->ud;
        cb(ctx, nd, cur, ud);
    }

    if (snap != stack_snap) ig_mem_free(&ctx->alloc, snap);
}

/* ==================== Public Layout API ==================== */

static void ig_layout_invalidate_text_caches(ig_ctx_t *ctx) {
    if (!ctx) return;
    for (uint32_t i = 0u; i < ctx->nodes.count; i++) {
        if (!ctx->nodes.alive[i]) continue;
        ctx->nodes.layout_out[i].measure_valid = false;
        ctx->nodes.layout_out[i].place_valid   = false;
        if (ctx->nodes.kind[i] == IG_NODE_TEXT) {
            ig_node_content_t *cn = ig_node_content_mut_if(ctx, i);
            if (cn) cn->prewrap_valid = false;
            ig_node_mark_dirty(ctx, ig_node_from_idx(ctx, i), IG_DIRTY_LAYOUT);
        }
    }
}

void ig_layout_set_measurer_ex(ig_ctx_t *ctx, ig_measure_text_ex_fn fn, void *ud) {
    if (!ctx) return;
    ctx->measure_text_ex = fn;
    ctx->measure_text_w  = NULL;
    ctx->measure_text    = NULL;
    ctx->measure_advance = NULL;
    ctx->measure_text_ud = ud;
    if (fn) g_ig_typo_ext_registered = 1u;
    ig_layout_invalidate_text_caches(ctx);
}

void ig_layout_set_font_metrics(ig_ctx_t *ctx, float sans_ascent_em, float sans_descent_em,
                                float mono_ascent_em, float mono_descent_em) {
    if (!ctx) return;
    ctx->sans_ascent_em  = (isfinite(sans_ascent_em)  && sans_ascent_em  > 0.1f)  ? sans_ascent_em  : 0.0f;
    ctx->sans_descent_em = (isfinite(sans_descent_em) && sans_descent_em >= 0.0f) ? sans_descent_em : 0.0f;
    ctx->mono_ascent_em  = (isfinite(mono_ascent_em)  && mono_ascent_em  > 0.1f)  ? mono_ascent_em  : 0.0f;
    ctx->mono_descent_em = (isfinite(mono_descent_em) && mono_descent_em >= 0.0f) ? mono_descent_em : 0.0f;
    ig_layout_invalidate_text_caches(ctx);
}

void ig_layout_set_measurer_w(ig_ctx_t *ctx, ig_measure_text_w_fn fn, void *ud) {
    if (!ctx) return;
    ctx->measure_text_w  = fn;
    ctx->measure_text_ex = NULL;
    ctx->measure_text    = NULL;
    ctx->measure_advance = NULL;
    ctx->measure_text_ud = ud;
    ig_layout_invalidate_text_caches(ctx);
}

void ig_layout_set_measurer(ig_ctx_t *ctx, ig_measure_text_fn fn, void *ud) {
    if (!ctx) return;
    ctx->measure_text    = fn;
    ctx->measure_text_ex = NULL;
    ctx->measure_text_w  = NULL;
    ctx->measure_advance = NULL;
    ctx->measure_text_ud = ud;
    ig_layout_invalidate_text_caches(ctx);
}

bool ig_layout_solve(ig_ctx_t *ctx, ig_win_t win) {
    uint32_t widx = 0u, ridx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return false;
    if (!ig_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return false;

    /* ZERO layout work when only paint-dirty (or completely clean)! */
    if (!(ctx->nodes.dirty[ridx] & (IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE))) {
        ctx->layout_stats.layout_node_visits = 0u;
        return false;
    }

    ig_solve_env_t env;
    memset(&env, 0, sizeof(env));
    ctx->active_dpi_scale = ctx->wins.dpi_scale[widx] >= 0.25f ? ctx->wins.dpi_scale[widx] : 1.0f;
    env.ctx      = ctx;
    env.rem_px   = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
    env.win_w    = ctx->wins.w[widx];
    env.win_h    = ctx->wins.h[widx];
    env.cur_bp_w = env.win_w;
    env.cur_bp   = ig_breakpoint(&ctx->tokens, env.win_w);

    ig_rect_t vp = { 0.0f, 0.0f, env.win_w, env.win_h };
    ig_layout_node(&env, ridx, 0.0f, 0.0f, env.win_w, env.win_h, vp);
    if (env.anchored_count > 0u) ig_layout_solve_anchored(&env);

    /* Fire scope-owned post-layout observers whose geometry changed; allow at most
     * ONE bounded convergence re-solve so virtualized editors/lists populate frame 1. */
    if (!ctx->in_layout_obs_notify && ctx->layout_obs.alive_count > 0u) {
        ctx->in_layout_obs_notify = true;
        ig_layout_notify_observers(ctx, widx);
        if (ig_win_resolve(ctx, win, &widx) &&
            ig_node_resolve(ctx, ctx->wins.root[widx], &ridx) &&
            (ctx->nodes.dirty[ridx] & (IG_DIRTY_LAYOUT | IG_DIRTY_SUBTREE))) {
            env.anchored_count = 0u;
            ig_layout_node(&env, ridx, 0.0f, 0.0f, env.win_w, env.win_h, vp);
            if (env.anchored_count > 0u) ig_layout_solve_anchored(&env);
            ig_layout_notify_observers(ctx, widx);
        }
        ctx->in_layout_obs_notify = false;
    }

    ig_mem_free(&ctx->alloc, env.anchored_list);

    ctx->layout_stats.layout_pass_count++;
    ctx->layout_stats.layout_node_visits = env.visits;
    ctx->layout_stats.total_node_visits += env.visits;
    ctx->layout_stats.cache_hits        += env.cache_hits;
    if (ctx->trace_enabled) {
        ig_trace_record(ctx, IG_TRACE_LAYOUT_SOLVE, win.raw,
                         env.visits, env.cache_hits, ctx->layout_stats.layout_pass_count);
    }
    if (ctx->router_post_layout) {
        ctx->router_post_layout(ctx);
    }
    if (ctx->flip_flush) {
        ctx->flip_flush(ctx, win);
    }
    return true;
}

#include "ig_layout_fit.h"

static float ig_sticky_clamp_axis(const ig_ctx_t *ctx, uint32_t idx, uint32_t pidx,
                                  uint32_t sidx, float top_px, float trail_pad, bool horiz) {
    const ig_nodes_soa_t  *n   = &ctx->nodes;
    const ig_layout_out_t *lo  = &n->layout_out[idx];
    const ig_layout_out_t *slo = &n->layout_out[sidx];
    const ig_layout_out_t *plo = &n->layout_out[pidx];
    float cur    = horiz ? lo->rect.x  : lo->rect.y;
    float size   = horiz ? lo->rect.w  : lo->rect.h;
    float s_pos  = horiz ? slo->rect.x : slo->rect.y;
    float s_size = horiz ? slo->rect.w : slo->rect.h;
    float s_cont = horiz ? slo->content_w : slo->content_h;
    float s_scr  = horiz ? slo->scroll_x  : slo->scroll_y;
    float p_pos  = horiz ? plo->rect.x : plo->rect.y;
    float p_size = horiz ? plo->rect.w : plo->rect.h;
    float target = s_pos + top_px;
    if (cur >= target) return 0.0f;

    float parent_end = (pidx == sidx)
        ? (s_pos + fmaxf(s_size, s_cont) - s_scr - trail_pad)
        : (p_pos + p_size - trail_pad);
    float max_p = parent_end - size;
    for (uint32_t sib = n->next_sib[idx]; sib != IG_INVALID_IDX; sib = n->next_sib[sib]) {
        if (!n->alive[sib] || ig_node_is_display_hidden(ctx, sib)) continue;
        if (n->layout_hot[sib].pos == (uint8_t)IG_POS_STICKY) {
            float sib_pos = horiz ? n->layout_out[sib].rect.x : n->layout_out[sib].rect.y;
            if (sib_pos - size < max_p) max_p = sib_pos - size;
            break;
        }
    }
    float vis = target < max_p ? target : max_p;
    return vis > cur ? (vis - cur) : 0.0f;
}

static void ig_node_sticky_single_(const ig_ctx_t *ctx, uint32_t idx, float *out_dx, float *out_dy) {
    float dx = 0.0f, dy = 0.0f;
    if (ctx && idx < ctx->nodes.count && ctx->nodes.alive[idx] &&
        ctx->nodes.layout_hot[idx].pos == (uint8_t)IG_POS_STICKY) {
        const ig_nodes_soa_t *n = &ctx->nodes;
        uint32_t pidx = n->parent[idx];
        uint32_t sidx = IG_INVALID_IDX;
        for (uint32_t anc = pidx, g = 0u; anc != IG_INVALID_IDX && g < 64u && n->alive[anc];
             anc = n->parent[anc], g++) {
            if (n->layout_hot[anc].flags & (IG_LH_SCROLL_Y | IG_LH_SCROLL_X)) { sidx = anc; break; }
        }
        if (sidx != IG_INVALID_IDX && pidx != IG_INVALID_IDX && n->alive[pidx]) {
            const ig_layout_out_t *slo = &n->layout_out[sidx];
            const ig_layout_hot_t *sli = &n->layout_hot[sidx];
            const ig_layout_out_t *plo = &n->layout_out[pidx];
            const ig_layout_ext_t *lx  = ig_node_layout_ext_ro(ctx, idx);
            float rem_px = ctx->tokens.rem_px > 1.0f ? ctx->tokens.rem_px : 14.0f;
            float pt, pr, pb, pl;
            ig_resolve_pad(&n->layout_hot[pidx], plo->rect.w, plo->rect.h, rem_px, &pt, &pr, &pb, &pl);
            if ((sli->flags & IG_LH_SCROLL_Y) &&
                (!lx || ig_len_unit(lx->inset.top) != IG_LEN_AUTO || ig_len_unit(lx->inset_y) != IG_LEN_AUTO ||
                 (ig_len_unit(lx->inset.bottom) == IG_LEN_AUTO && ig_len_unit(lx->inset.left) == IG_LEN_AUTO &&
                  ig_len_unit(lx->inset.right) == IG_LEN_AUTO))) {
                ig_len_t ty_len = (lx && ig_len_unit(lx->inset.top) != IG_LEN_AUTO) ? lx->inset.top
                                : ((lx && ig_len_unit(lx->inset_y) != IG_LEN_AUTO) ? lx->inset_y : ig_px(0.0f));
                dy = ig_sticky_clamp_axis(ctx, idx, pidx, sidx,
                                          ig_len_resolve(ty_len, slo->rect.h, rem_px, 0.0f), pb, false);
            }
            if ((sli->flags & IG_LH_SCROLL_X) && lx && ig_len_unit(lx->inset.left) != IG_LEN_AUTO) {
                dx = ig_sticky_clamp_axis(ctx, idx, pidx, sidx,
                                          ig_len_resolve(lx->inset.left, slo->rect.w, rem_px, 0.0f), pr, true);
            }
        }
    }
    if (out_dx) *out_dx = dx;
    if (out_dy) *out_dy = dy;
}

static void ig_node_sticky_eval_(const ig_ctx_t *ctx, uint32_t idx, bool include_ancestors,
                                 float *out_dx, float *out_dy) {
    if (!include_ancestors) {
        ig_node_sticky_single_(ctx, idx, out_dx, out_dy);
        return;
    }
    float tx = 0.0f, ty = 0.0f;
    if (ctx) {
        const ig_nodes_soa_t *n = &ctx->nodes;
        uint32_t cur = idx;
        int guard = 0;
        while (cur != IG_INVALID_IDX && cur < n->count && n->alive[cur] && guard++ < 128) {
            if (n->layout_hot[cur].pos == (uint8_t)IG_POS_STICKY) {
                float sx = 0.0f, sy = 0.0f;
                ig_node_sticky_single_(ctx, cur, &sx, &sy);
                tx += sx;
                ty += sy;
            }
            cur = n->parent[cur];
        }
    }
    if (out_dx) *out_dx = tx;
    if (out_dy) *out_dy = ty;
}

void ig_sticky_register_(ig_ctx_t *ctx) {
    if (ctx && !ctx->sticky_offset_fn) ctx->sticky_offset_fn = ig_node_sticky_eval_;
}

ig_layout_stats_t ig_layout_stats(const ig_ctx_t *ctx) {
    ig_layout_stats_t z = { 0, 0, 0, 0 };
    return ctx ? ctx->layout_stats : z;
}

uint32_t ig_layout_pass_count(const ig_ctx_t *ctx) {
    return ctx ? (uint32_t)ctx->layout_stats.layout_pass_count : 0u;
}

void ig_layout_stats_reset(ig_ctx_t *ctx) {
    if (ctx) memset(&ctx->layout_stats, 0, sizeof(ctx->layout_stats));
}

bool ig_sb_compute_geom(const ig_ctx_t *ctx, uint32_t idx, bool horiz,
                         ig_rect_t *out_track, ig_rect_t *out_thumb) {
    if (!ctx || idx >= ctx->nodes.count || !ctx->nodes.alive[idx]) return false;
    const ig_layout_hot_t *li = &ctx->nodes.layout_hot[idx];
    const ig_layout_out_t *lo = &ctx->nodes.layout_out[idx];
    if (horiz) {
        if (!(li->flags & IG_LH_SCROLL_X) || lo->content_w <= lo->rect.w + 1.0f || lo->rect.w < 24.0f || lo->rect.h < 16.0f) {
            return false;
        }
        /* Single-line text inputs pan smoothly with the caret/drag instead of overlaying a scrollbar pill */
        if (!(li->flags & IG_LH_SCROLL_Y) &&
            ig_node_a11y_role(ctx, idx) == IG_A11Y_ROLE_TEXTBOX) {
            return false;
        }
        bool has_v = (li->flags & IG_LH_SCROLL_Y) && lo->content_h > lo->rect.h + 1.0f;
        float pad = 3.0f;
        float bar_h = 10.0f;
        float tx = lo->rect.x + pad;
        float tw = lo->rect.w - pad * 2.0f - (has_v ? 10.0f : 0.0f);
        if (tw < 20.0f) return false;
        float ty = lo->rect.y + lo->rect.h - bar_h - 1.0f;
        float ratio = ig_clampf(lo->rect.w / lo->content_w, 0.05f, 1.0f);
        float thumb_w = fmaxf(28.0f, tw * ratio);
        if (thumb_w > tw) thumb_w = tw;
        float max_s = lo->content_w - lo->rect.w;
        float frac  = max_s > 1e-3f ? ig_clampf(lo->scroll_x / max_s, 0.0f, 1.0f) : 0.0f;
        float thumb_x = tx + frac * (tw - thumb_w);
        if (out_track) *out_track = (ig_rect_t){ tx, ty, tw, bar_h };
        if (out_thumb) *out_thumb = (ig_rect_t){ thumb_x, ty, thumb_w, bar_h };
        return true;
    } else {
        if (!(li->flags & IG_LH_SCROLL_Y) || lo->content_h <= lo->rect.h + 1.0f || lo->rect.h < 24.0f || lo->rect.w < 16.0f) {
            return false;
        }
        bool has_h = (li->flags & IG_LH_SCROLL_X) && lo->content_w > lo->rect.w + 1.0f;
        float pad = 3.0f;
        float bar_w = 10.0f;
        float ty = lo->rect.y + pad;
        float th = lo->rect.h - pad * 2.0f - (has_h ? 10.0f : 0.0f);
        if (th < 20.0f) return false;
        float tx = lo->rect.x + lo->rect.w - bar_w - 1.0f;
        float ratio = ig_clampf(lo->rect.h / lo->content_h, 0.05f, 1.0f);
        float thumb_h = fmaxf(28.0f, th * ratio);
        if (thumb_h > th) thumb_h = th;
        float max_s = lo->content_h - lo->rect.h;
        float frac  = max_s > 1e-3f ? ig_clampf(lo->scroll_y / max_s, 0.0f, 1.0f) : 0.0f;
        float thumb_y = ty + frac * (th - thumb_h);
        if (out_track) *out_track = (ig_rect_t){ tx, ty, bar_w, th };
        if (out_thumb) *out_thumb = (ig_rect_t){ tx, thumb_y, bar_w, thumb_h };
        return true;
    }
}

bool ig_scroll_apply_offset(ig_ctx_t *ctx, uint32_t idx, float nx, float ny, bool sync_target) {
    if (!ctx || idx >= ctx->nodes.count || !ctx->nodes.alive[idx]) return false;
    const ig_layout_hot_t *li = &ctx->nodes.layout_hot[idx];
    ig_layout_out_t *lo = &ctx->nodes.layout_out[idx];
    float max_x = lo->content_w > lo->rect.w ? (lo->content_w - lo->rect.w) : 0.0f;
    float max_y = lo->content_h > lo->rect.h ? (lo->content_h - lo->rect.h) : 0.0f;
    nx = (li->flags & IG_LH_SCROLL_X) ? ig_clampf(nx, 0.0f, max_x) : 0.0f;
    ny = (li->flags & IG_LH_SCROLL_Y) ? ig_clampf(ny, 0.0f, max_y) : 0.0f;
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
    bool is_portal_root = (li->flags & IG_LH_PORTAL_ROOT) != 0u;
    ig_rect_t child_clip = ig_rect_intersect(lo->clip_rect, lo->rect);
    for (uint32_t c = ctx->nodes.first_child[idx]; c != IG_INVALID_IDX; c = ctx->nodes.next_sib[c]) {
        if (!ctx->nodes.alive[c] || ig_node_is_display_hidden(ctx, c)) continue;
        uint8_t cpos = ctx->nodes.layout_hot[c].pos;
        if (ig_pos_is_in_flow(cpos) ||
            (cpos == (uint8_t)IG_POS_ABSOLUTE && !is_portal_root)) {
            ig_shift_subtree(ctx, c, ddx, ddy, child_clip);
        }
    }

    ig_node_t h = ig_node_from_idx(ctx, idx);
    ig_node_mark_dirty(ctx, h, IG_DIRTY_PAINT);

    /* Notify attached scroll listeners (virtualized lists, code editors) cleanly */
    if (ctx->nodes.ev_head[idx] != IG_INVALID_IDX) {
        ig_ev_t sev;
        memset(&sev, 0, sizeof(sev));
        sev.type             = IG_EV_SCROLL;
        sev.target           = h;
        sev.dx               = -ddx;
        sev.dy               = -ddy;
        ig_event_dispatch(ctx, &sev);
    }
    return true;
}

bool ig_scroll_by(ig_ctx_t *ctx, ig_node_t node, float dx, float dy) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return false;
    const ig_layout_out_t *lo = &ctx->nodes.layout_out[idx];
    return ig_scroll_apply_offset(ctx, idx, lo->scroll_x + dx, lo->scroll_y + dy, true);
}

bool ig_scroll_by_smooth(ig_ctx_t *ctx, ig_node_t node, float dx, float dy) {
    uint32_t idx = 0u;
    if (!ig_node_resolve(ctx, node, &idx)) return false;
    const ig_layout_hot_t *li = &ctx->nodes.layout_hot[idx];
    ig_layout_out_t *lo = &ctx->nodes.layout_out[idx];
    float max_x = lo->content_w > lo->rect.w ? (lo->content_w - lo->rect.w) : 0.0f;
    float max_y = lo->content_h > lo->rect.h ? (lo->content_h - lo->rect.h) : 0.0f;

    float base_x = lo->scroll_anim_active ? lo->scroll_target_x : lo->scroll_x;
    float base_y = lo->scroll_anim_active ? lo->scroll_target_y : lo->scroll_y;
    float tx = (li->flags & IG_LH_SCROLL_X) ? ig_clampf(base_x + dx, 0.0f, max_x) : 0.0f;
    float ty = (li->flags & IG_LH_SCROLL_Y) ? ig_clampf(base_y + dy, 0.0f, max_y) : 0.0f;
    if (fabsf(tx - base_x) < 1e-4f && fabsf(ty - base_y) < 1e-4f &&
        fabsf(tx - lo->scroll_x) < 1e-4f && fabsf(ty - lo->scroll_y) < 1e-4f) {
        return false;
    }
    if (ctx->calm_motion) {
        return ig_scroll_apply_offset(ctx, idx, tx, ty, true);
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
    (void)ig_scroll_apply_offset(ctx, idx, ix, iy, false);
    return true;
}

bool ig_scroll_tick_all(ig_ctx_t *ctx, float dt_sec) {
    if (!ctx || ctx->active_scroll_anims == 0u) return false;
    if (dt_sec <= 0.0f) dt_sec = 1.0f / 144.0f;
    if (dt_sec > 0.05f) dt_sec = 0.05f;
    /* Exponential 144Hz critical damping (tau ~= 55ms -> silky smooth without floaty tail) */
    float alpha = 1.0f - expf(-18.0f * dt_sec);
    uint32_t still_active = 0u;

    for (uint32_t i = 0u; i < ctx->nodes.count; i++) {
        if (!ctx->nodes.alive[i]) continue;
        ig_layout_out_t *lo = &ctx->nodes.layout_out[i];
        if (!lo->scroll_anim_active) continue;
        if (ctx->calm_motion) {
            (void)ig_scroll_apply_offset(ctx, i, lo->scroll_target_x, lo->scroll_target_y, true);
            continue;
        }
        float rem_x = lo->scroll_target_x - lo->scroll_x;
        float rem_y = lo->scroll_target_y - lo->scroll_y;
        if (!isfinite(rem_x) || !isfinite(rem_y) || (fabsf(rem_x) <= 0.35f && fabsf(rem_y) <= 0.35f)) {
            (void)ig_scroll_apply_offset(ctx, i, lo->scroll_target_x, lo->scroll_target_y, true);
        } else {
            float nx = lo->scroll_x + rem_x * alpha;
            float ny = lo->scroll_y + rem_y * alpha;
            (void)ig_scroll_apply_offset(ctx, i, nx, ny, false);
            still_active++;
        }
    }
    ctx->active_scroll_anims = still_active;
    return still_active > 0u;
}

void ig_scroll_into_view(ig_ctx_t *ctx, ig_node_t scroll_node, ig_node_t target_node) {
    uint32_t sidx = 0u, tidx = 0u;
    if (!ig_node_resolve(ctx, scroll_node, &sidx) ||
        !ig_node_resolve(ctx, target_node, &tidx)) return;
    ig_rect_t sr = ctx->nodes.layout_out[sidx].rect;
    ig_rect_t tr = ctx->nodes.layout_out[tidx].rect;
    float dy = 0.0f;
    if (tr.y < sr.y) dy = tr.y - sr.y;
    else if (tr.y + tr.h > sr.y + sr.h) dy = (tr.y + tr.h) - (sr.y + sr.h);
    if (fabsf(dy) > 0.5f) ig_scroll_by(ctx, scroll_node, 0.0f, dy);
}

bool ig_node_scroll_into_view(ig_ctx_t *ctx, ig_node_t target_node, float *out_scroll_y) {
    uint32_t tidx = 0u;
    if (!ig_node_resolve(ctx, target_node, &tidx)) return false;
    float last_sy = 0.0f;
    uint32_t anc = ctx->nodes.parent[tidx];
    int guard = 0;
    while (anc != IG_INVALID_IDX && guard++ < 128) {
        const ig_layout_hot_t *ali = &ctx->nodes.layout_hot[anc];
        const ig_layout_out_t *alo = &ctx->nodes.layout_out[anc];
        if (ali->flags & (IG_LH_SCROLL_Y | IG_LH_SCROLL_X)) {
            ig_rect_t sr = alo->rect;
            ig_rect_t tr = ctx->nodes.layout_out[tidx].rect;
            if (sr.w <= 0.5f || sr.h <= 0.5f || (tr.w <= 0.5f && tr.h <= 0.5f)) {
                anc = ctx->nodes.parent[anc];
                continue;
            }
            float nx = alo->scroll_x;
            float ny = alo->scroll_y;
            if ((ali->flags & IG_LH_SCROLL_Y) && alo->content_h > sr.h + 0.5f) {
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
            if ((ali->flags & IG_LH_SCROLL_X) && alo->content_w > sr.w + 0.5f) {
                bool spans_vp_x = (tr.x <= sr.x + 8.0f && (tr.x + tr.w) >= sr.x + sr.w - 8.0f);
                if (!spans_vp_x && (tr.x < sr.x + 8.0f || (tr.x + tr.w) > sr.x + sr.w - 8.0f)) {
                    float desired_x = sr.x + sr.w * 0.35f - tr.w * 0.5f;
                    if (desired_x < sr.x + 12.0f) desired_x = sr.x + 12.0f;
                    nx = alo->scroll_x + (tr.x - desired_x);
                }
            }
            (void)ig_scroll_apply_offset(ctx, anc, nx, ny, true);
            last_sy = ctx->nodes.layout_out[anc].scroll_y;
        }
        anc = ctx->nodes.parent[anc];
    }
    if (out_scroll_y) *out_scroll_y = last_sy;
    return true;
}

static void ig_find_primary_scroll_rec(const ig_ctx_t *ctx, uint32_t idx,
                                        uint32_t *best_idx, float *best_score) {
    const ig_nodes_soa_t *n = &ctx->nodes;
    if (!n->alive[idx] || ig_node_is_display_hidden(ctx, idx)) return;
    if (ig_node_a11y_states(ctx, idx) & IG_A11Y_STATE_HIDDEN) return;
    const ig_layout_hot_t *li = &n->layout_hot[idx];
    const ig_layout_out_t *lo = &n->layout_out[idx];
    if ((li->flags & IG_LH_SCROLL_Y) && lo->rect.w > 10.0f && lo->rect.h > 10.0f) {
        float max_y = lo->content_h > lo->rect.h ? (lo->content_h - lo->rect.h) : 0.0f;
        if (max_y > 1.0f) {
            float area = lo->rect.w * lo->rect.h;
            if (area > *best_score) {
                *best_score = area;
                *best_idx   = idx;
            }
        }
    }
    for (uint32_t c = n->first_child[idx]; c != IG_INVALID_IDX; c = n->next_sib[c]) {
        ig_find_primary_scroll_rec(ctx, c, best_idx, best_score);
    }
}

ig_node_t ig_find_primary_scroll_y(const ig_ctx_t *ctx, ig_win_t win) {
    uint32_t widx = 0u, ridx = 0u;
    if (!ig_win_resolve(ctx, win, &widx)) return IG_NODE_NULL;
    if (!ig_node_resolve(ctx, ctx->wins.root[widx], &ridx)) return IG_NODE_NULL;
    uint32_t best = IG_INVALID_IDX;
    float best_score = 0.0f;
    ig_find_primary_scroll_rec(ctx, ridx, &best, &best_score);
    return best == IG_INVALID_IDX ? IG_NODE_NULL : ig_node_from_idx(ctx, best);
}
