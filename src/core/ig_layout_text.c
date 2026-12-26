#include "ig_layout_internal.h"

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
        float rfpx = g_ig_span_pills_registered ? ig_span_font_px(sp, fpx, base_mono) : fpx;
        ig_span_pill_insets_t ins = g_ig_span_pills_registered
            ? ig_span_pill_insets(sp, p, run_end, rfpx)
            : (ig_span_pill_insets_t){ 0.0f, 0.0f, 0.0f, 0.0f };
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
    if (g_ig_spans_registered && spans && span_count > 0u) {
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
        if (g_ig_spans_registered && cn && cn->spans && cn->span_count > 0u) {
            uint32_t d_prev = r0, d_cur = r1;
            const ig_text_span_t *sp_prev = ig_layout_span_at(cn->spans, cn->span_count, r0 - 1u, r0, &d_prev);
            const ig_text_span_t *sp_cur  = ig_layout_span_at(cn->spans, cn->span_count, r0, r1, &d_cur);
            if (sp_prev == sp_cur) {
                step_fpx = g_ig_span_pills_registered ? ig_span_font_px(sp_cur, fpx, mono) : fpx;
            }
        }
        x0 += ig_text_track_step_px(ctx, step_fpx, ls_em);
        if (x0 < 0.0f) x0 = 0.0f;
        if (x0 > x1)   x0 = x1;
    }
    if (g_ig_span_pills_registered && cn->spans && cn->span_count > 0u && r1 > r0) {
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
    const ig_text_span_t *spans = (g_ig_spans_registered && c && c->spans && c->span_count > 0u) ? c->spans : NULL;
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
        const ig_text_span_t *spans = (g_ig_spans_registered && c->spans && c->span_count > 0u) ? c->spans : NULL;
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
