#ifndef IG_WASM_TEXT_H
#define IG_WASM_TEXT_H

/* ==================== WASM Text Width Cache, Measurement & Run Emission ==================== */

static uint32_t wasm_font_slot(bool monospace, uint8_t weight, bool tabular_nums) {
    uint32_t w = weight > 3u ? 3u : (uint32_t)weight;
    return ((monospace ? 4u : 0u) + w) | ((g_ig_typo_ext_registered && tabular_nums) ? 8u : 0u);
}

static inline float wasm_clamp_ls_em(float em) {
    if (!g_ig_typo_ext_registered || !isfinite(em) || fabsf(em) < 1e-5f) return 0.0f;
    if (em < -0.25f) return -0.25f;
    if (em >  1.0f)  return  1.0f;
    return em;
}

static inline float wasm_ls_phys(float fpx, float scale, float ls_em) {
    if (!g_ig_typo_ext_registered || ls_em == 0.0f) return 0.0f;
    float ppx = floorf(fpx * scale + 0.5f);
    if (ppx < 8.0f) ppx = 8.0f;
    return ls_em * ppx;
}

static void wasm_wcache_invalidate(void) {
    g_wcache_gen++;
    if (g_wcache_gen == 0u) {
        memset(g_wcache, 0, sizeof(g_wcache));
        g_wcache_gen = 1u;
    }
}

static uint64_t wasm_wcache_hash(uint32_t slot, uint16_t phys_px, const char *ptr, uint32_t len) {
    uint64_t h = 14695981039346656037ULL;
    h ^= (uint64_t)slot;    h *= 1099511628211ULL;
    h ^= (uint64_t)phys_px; h *= 1099511628211ULL;
    h ^= (uint64_t)len;     h *= 1099511628211ULL;
    for (uint32_t i = 0u; i < len; i++) {
        h ^= (uint8_t)ptr[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static __attribute__((noinline)) float wasm_measure_run_cached(uint32_t slot, float logical_px, float scale,
                                     float ls_em, const char *ptr, uint32_t len) {
    if (!ptr || len == 0u) return 0.0f;
    float sc = (scale >= 0.25f) ? scale : 1.0f;
    if (g_ig_typo_ext_registered && ls_em != 0.0f) {
        return ig_wasm_js_measure_run(slot, logical_px, sc, ls_em, ptr, len);
    }
    if (fabsf(sc - g_wcache_scale) > 1e-4f) {
        wasm_wcache_invalidate();
        g_wcache_scale = sc;
    }
    if (len > WASM_WCACHE_INLINE_KEY) {
        g_wcache_misses++;
        return ig_wasm_js_measure_run(slot, logical_px, sc, 0.0f, ptr, len);
    }
    /* Match JS Math.max(8, Math.round(logicalPx * sc)) identically for positive values */
    float ppx_f = floorf(logical_px * sc + 0.5f);
    if (ppx_f < 8.0f) ppx_f = 8.0f;
    if (ppx_f > 65535.0f) ppx_f = 65535.0f;
    uint16_t phys_px = (uint16_t)ppx_f;

    uint64_t h = wasm_wcache_hash(slot, phys_px, ptr, len);
    uint32_t idx = (uint32_t)((h ^ (h >> 32)) & WASM_WCACHE_MASK);
    wasm_wcache_entry_t *e = &g_wcache[idx];
    if (e->gen == g_wcache_gen && e->hash == h && e->phys_px == phys_px &&
        e->slot == (uint8_t)slot && e->len == (uint8_t)len &&
        memcmp(e->key, ptr, len) == 0) {
        g_wcache_hits++;
        return e->width;
    }
    g_wcache_misses++;
    float w = ig_wasm_js_measure_run(slot, logical_px, sc, 0.0f, ptr, len);
    e->hash    = h;
    e->gen     = g_wcache_gen;
    e->width   = w;
    e->phys_px = phys_px;
    e->slot    = (uint8_t)slot;
    e->len     = (uint8_t)len;
    memcpy(e->key, ptr, len);
    return w;
}

/* Unified single/multi-line space-and-word text measurer shared by layout,
 * caret advance, and spanned rich-text emission (0.00px parity, zero duplication). */
static __attribute__((noinline)) float wasm_measure_lines(uint32_t slot, float fpx, float scale,
                                                          float ls_em, const char *text, size_t len,
                                                          bool wrap, float max_w, uint32_t *out_lines) {
    if (out_lines) *out_lines = 1u;
    if (!text || len == 0u) return 0.0f;
    float sc = (scale >= 0.25f) ? scale : 1.0f;
    ls_em = wasm_clamp_ls_em(ls_em);
    bool can_wrap = wrap && (max_w > fpx * 1.5f);
    float ls_log = (ls_em != 0.0f) ? (wasm_ls_phys(fpx, sc, ls_em) / sc) : 0.0f;
    float space_w = -1.0f;
    float max_line_w = 0.0f, cur_w = 0.0f;
    uint32_t pending_spaces = 0u;
    uint32_t lines = 1u;
    size_t i = 0u;
    while (i < len) {
        if (text[i] == '\n') {
            if (!can_wrap && pending_spaces > 0u) {
                cur_w += (float)pending_spaces * space_w;
            }
            if (cur_w > max_line_w) max_line_w = cur_w;
            cur_w = 0.0f; pending_spaces = 0u; lines++; i++;
            continue;
        }
        if (!can_wrap && ls_em != 0.0f) {
            size_t ls = i;
            while (i < len && text[i] != '\n') i++;
            cur_w += wasm_measure_run_cached(slot, fpx, sc, ls_em, text + ls, (uint32_t)(i - ls));
            continue;
        }
        if (text[i] == ' ') {
            if (!can_wrap || cur_w > 0.0f) {
                if (space_w < 0.0f) space_w = wasm_measure_run_cached(slot, fpx, sc, 0.0f, " ", 1u);
                pending_spaces++;
            }
            i++;
            continue;
        }
        size_t ws = i;
        while (i < len && text[i] != ' ' && text[i] != '\n') i++;
        size_t wl = i - ws;
        float ww = wl > 0u ? wasm_measure_run_cached(slot, fpx, sc, ls_em, text + ws, (uint32_t)wl) : 0.0f;
        float sp_track = (ls_log != 0.0f && cur_w > 0.0f && pending_spaces > 0u)
                       ? ((float)(pending_spaces + 1u) * ls_log) : 0.0f;
        float need = cur_w + (pending_spaces > 0u ? ((float)pending_spaces * space_w) : 0.0f) + sp_track + ww;
        if (ls_em < 0.0f && need < 0.0f) need = 0.0f;
        if (can_wrap && cur_w > 0.0f && need > max_w + 0.25f) {
            if (cur_w > max_line_w) max_line_w = cur_w;
            cur_w = ww; lines++;
        } else {
            cur_w = need;
        }
        pending_spaces = 0u;
    }
    if (!can_wrap && pending_spaces > 0u) {
        cur_w += (float)pending_spaces * space_w;
    }
    if (cur_w > max_line_w) max_line_w = cur_w;
    if (out_lines) *out_lines = lines;
    return max_line_w;
}

static ig_vec2_t wasm_measure_text_w(const char *text, size_t len, float font_px,
                                      bool monospace, uint8_t weight, bool wrap,
                                      float max_w, void *ud) {
    (void)ud;
    float fpx = font_px > 1.0f ? font_px : 14.0f;
    uint32_t lines = 1u;
    float max_line_w = wasm_measure_lines(wasm_font_slot(monospace, weight, false), fpx, g_dpi, 0.0f,
                                          text, len, wrap, max_w, &lines);
    float out_w = (len > 0u && text) ? (wrap ? ceilf(max_line_w) : ceilf(max_line_w + 1.0f)) : 0.0f;
    ig_vec2_t out = { out_w, (float)lines * ceilf(fpx * 1.38f) };
    return out;
}

static ig_vec2_t wasm_measure_text_ex(const char *text, size_t len, float font_px,
                                      const ig_text_meas_opts_t *opts,
                                      float max_w, void *ud) {
    bool mono = opts ? opts->monospace : false;
    uint8_t wt = opts ? opts->weight : 0u;
    bool wrap = opts ? opts->wrap : false;
    if (!g_ig_typo_ext_registered) {
        return wasm_measure_text_w(text, len, font_px, mono, wt, wrap, max_w, ud);
    }
    uint8_t flags  = opts ? opts->flags : 0u;
    bool tabular   = (flags & IG_TEXT_MEAS_TABULAR_NUMS) != 0u;
    bool exact_adv = (flags & IG_TEXT_MEAS_EXACT_ADVANCE) != 0u;
    float ls_em    = opts ? opts->letter_spacing_em : 0.0f;
    float fpx      = font_px > 1.0f ? font_px : 14.0f;
    uint32_t lines = 1u;
    float max_line_w = wasm_measure_lines(wasm_font_slot(mono, wt, tabular), fpx, g_dpi, ls_em,
                                          text, len, wrap, max_w, &lines);
    float out_w = (len > 0u && text)
                ? (exact_adv ? max_line_w : (wrap ? ceilf(max_line_w) : ceilf(max_line_w + 1.0f)))
                : 0.0f;
    ig_vec2_t out = { out_w, (float)lines * ceilf(fpx * 1.38f) };
    return out;
}

static float wasm_measure_advance(const char *text, size_t len, float font_px,
                                  bool monospace, void *ud) {
    (void)ud;
    if (!text || len == 0u) return 0.0f;
    float fpx = font_px > 1.0f ? font_px : 14.0f;
    return wasm_measure_lines(wasm_font_slot(monospace, 0u, false), fpx, g_dpi, 0.0f,
                              text, len, false, 1e30f, NULL);
}

typedef struct {
    ig_rgba_t bg;
    float      radius_px;
    float      pad_l_phys;
    float      pad_r_phys;
} wasm_span_pill_t;

static void wasm_emit_span_pill_bg(float text_x, float adv_phys, float base_x_phys,
                                   float pen_y, float fpx, float line_h_phys, float scale,
                                   const wasm_span_pill_t *pill,
                                   const float clip[4], wasm_mat2d_t mat, float op) {
    if (!pill || pill->bg.a <= 0.001f || adv_phys <= 0.5f) return;
    float pill_h = fpx * 1.24f * scale + 3.0f * scale;
    float max_h  = line_h_phys - 1.0f * scale;
    if (pill_h > max_h) pill_h = max_h;
    if (pill_h < 2.0f) return;
    float py0 = pen_y + fmaxf(0.5f * scale, (line_h_phys - pill_h) * 0.5f);
    float px0 = text_x - pill->pad_l_phys;
    if (px0 < base_x_phys) px0 = base_x_phys;
    float pw  = (text_x + adv_phys + pill->pad_r_phys) - px0;
    float rad = (pill->radius_px > 0.0f ? pill->radius_px : 4.0f) * scale;
    float max_r = 0.5f * (pw < pill_h ? pw : pill_h);
    if (rad > max_r) rad = max_r;

    wasm_gpu_quad_t pq;
    wasm_init_quad_base(&pq, 0.0f, clip, mat, op);
    pq.rect[0] = px0; pq.rect[1] = py0; pq.rect[2] = pw; pq.rect[3] = pill_h;
    pq.radii[0] = pq.radii[1] = pq.radii[2] = pq.radii[3] = rad;
    wasm_set_quad_rgba(pq.fill_rgba, pill->bg);
    pq.params[2] = 1.0f;
    wasm_push_quad(&pq);
}

static const ig_text_span_t *wasm_span_at(const ig_text_span_t *spans, uint32_t span_count,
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

static __attribute__((noinline)) float wasm_emit_word_runs(uint32_t slot, float fpx, float scale,
                                 float pen_x, float pen_y,
                                 ig_rgba_t col, float stem_dark,
                                 const char *txt, uint32_t len,
                                 float space_w_phys, bool measure_advance_out) {
    if (!txt || len == 0u) return 0.0f;
    uint32_t p = 0u;
    while (p < len && txt[p] != ' ') p++;
    if (p == len) {
        ig_wasm_js_emit_run(slot, fpx, scale, 0.0f, pen_x, pen_y,
                            col.r, col.g, col.b, col.a, stem_dark, txt, len);
        return measure_advance_out
             ? (wasm_measure_run_cached(slot, fpx, scale, 0.0f, txt, len) * scale)
             : 0.0f;
    }
    if (space_w_phys <= 0.0f) {
        space_w_phys = wasm_measure_run_cached(slot, fpx, scale, 0.0f, " ", 1u) * scale;
    }
    float cur_x = pen_x;
    p = 0u;
    while (p < len) {
        if (txt[p] == ' ') {
            uint32_t sp0 = p;
            while (p < len && txt[p] == ' ') p++;
            cur_x += (float)(p - sp0) * space_w_phys;
            continue;
        }
        uint32_t ws = p;
        while (p < len && txt[p] != ' ') p++;
        uint32_t wl = p - ws;
        ig_wasm_js_emit_run(slot, fpx, scale, 0.0f, cur_x, pen_y,
                            col.r, col.g, col.b, col.a, stem_dark, txt + ws, wl);
        if (p < len || measure_advance_out) {
            cur_x += wasm_measure_run_cached(slot, fpx, scale, 0.0f, txt + ws, wl) * scale;
        }
    }
    return cur_x - pen_x;
}

static float wasm_measure_spanned_range(const ig_render_cmd_t *cmd,
                                        const ig_text_span_t *spans, uint32_t span_count,
                                        uint32_t base_slot, float fpx, float scale,
                                        float ls_em, const char *txt, uint32_t r0, uint32_t r1) {
    float base_ls_phys = wasm_ls_phys(fpx, scale, ls_em);
    float total = 0.0f;
    uint32_t p = r0;
    bool prev_non_empty = false;
    while (p < r1) {
        uint32_t run_end = r1;
        const ig_text_span_t *sp = wasm_span_at(spans, span_count, p, r1, &run_end);
        uint32_t rslot = base_slot;
        if (sp) {
            uint8_t wt = sp->bold ? 3u : cmd->font_weight;
            rslot = wasm_font_slot(sp->monospace || cmd->monospace, wt, cmd->tabular_nums);
        }
        float rfpx = g_ig_span_pills_registered ? ig_span_font_px(sp, fpx, cmd->monospace) : fpx;
        ig_span_pill_insets_t ins = g_ig_span_pills_registered
            ? ig_span_pill_insets(sp, p, run_end, rfpx)
            : (ig_span_pill_insets_t){ 0.0f, 0.0f, 0.0f, 0.0f };
        bool keep_whole = (g_ig_span_pills_registered && sp && ig_span_has_pill(sp) && sp->bg_color.a > 0.001f);
        float run_w = keep_whole
                    ? wasm_measure_run_cached(rslot, rfpx, scale, ls_em, txt + p, run_end - p)
                    : wasm_measure_lines(rslot, rfpx, scale, ls_em, txt + p, run_end - p, false, 1e30f, NULL);
        if (prev_non_empty && base_ls_phys != 0.0f) total += base_ls_phys;
        total += (ins.left_outer + ins.left_inner) * scale
               + run_w * scale
               + (ins.right_inner + ins.right_outer) * scale;
        prev_non_empty = true;
        p = run_end;
    }
    return (ls_em < 0.0f && total < 0.0f) ? 0.0f : total;
}

static inline float wasm_clamp01(float x) {
    return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x);
}

static float wasm_default_text_sharp(float scale, float logical_px) {
    float ppx = floorf(logical_px * scale + 0.5f);
    if (ppx < 8.0f)   ppx = 8.0f;
    if (ppx > 128.0f) ppx = 128.0f;
    float dpi_t = wasm_clamp01((1.75f - scale) / 0.75f);
    float sz_t  = wasm_clamp01((26.0f - ppx) / 10.0f);
    return dpi_t * sz_t * 0.45f;
}

static void wasm_emit_text(const ig_render_plan_t *plan, const ig_render_cmd_t *cmd,
                           float scale, bool is_dark, const float clip[4], wasm_mat2d_t mat, float op) {
    if (!plan->text_arena || cmd->text_len == 0u) return;
    const char *txt = plan->text_arena + cmd->text_offset;
    uint32_t len = cmd->text_len;
    float fpx = cmd->font_px > 1.0f ? cmd->font_px : 14.0f;
    float ls_em = wasm_clamp_ls_em(cmd->letter_spacing_em);
    float ls_phys = wasm_ls_phys(fpx, scale, ls_em);
    float line_h_phys = roundf(ceilf(fpx * 1.38f) * scale);
    bool is_axis_aligned = (fabsf(mat.b) < 1e-4f && fabsf(mat.c) < 1e-4f &&
                            fabsf(mat.a - 1.0f) < 1e-4f && fabsf(mat.d - 1.0f) < 1e-4f);
    float base_x_phys = cmd->rect.x * scale;
    float base_y_phys = is_axis_aligned ? roundf(cmd->rect.y * scale) : (cmd->rect.y * scale);
    float stem_dark_base = (is_dark && (cmd->color.r * 0.2126f + cmd->color.g * 0.7152f + cmd->color.b * 0.0722f > 0.35f)) ? 1.0f : 0.0f;

    memcpy(g_cur_clip, clip, sizeof(g_cur_clip));
    g_cur_mat[0] = mat.a; g_cur_mat[1] = mat.b; g_cur_mat[2] = mat.c; g_cur_mat[3] = mat.d;
    g_cur_tx[0] = mat.tx; g_cur_tx[1] = mat.ty; g_cur_tx[2] = op;

    const ig_text_span_t *spans = (g_ig_spans_registered && cmd->span_count > 0u && plan->spans)
                                ? (plan->spans + cmd->span_offset) : NULL;
    uint32_t span_count = spans ? cmd->span_count : 0u;
    if (cmd->wrap && !g_ig_wrapped_spans_registered) span_count = 0u;
    uint32_t base_slot = wasm_font_slot(cmd->monospace, cmd->font_weight, cmd->tabular_nums);
    float max_w_phys = cmd->rect.w > 1.0f ? (cmd->rect.w * scale) : 1e6f;
    float space_w_phys = (span_count == 0u) ? (wasm_measure_run_cached(base_slot, fpx, scale, 0.0f, " ", 1u) * scale) : 0.0f;
    bool can_cull_y = is_axis_aligned && (clip[3] > clip[1]);
    float pen_y = base_y_phys;
    uint32_t pos = 0u;
    while (pos < len) {
        if (txt[pos] == '\n') { pen_y += line_h_phys; pos++; continue; }
        uint32_t ls = pos;
        uint32_t le = pos;
        float line_w_phys = 0.0f;
        if (!cmd->wrap) {
            while (pos < len && txt[pos] != '\n') pos++;
            le = pos;
            if (le > ls && txt[le - 1u] == '\r') le--;
            if (span_count > 0u) {
                line_w_phys = wasm_measure_spanned_range(cmd, spans, span_count,
                                                         base_slot, fpx, scale, ls_em, txt, ls, le);
            } else if (cmd->text_align != 0u) {
                line_w_phys = wasm_measure_lines(base_slot, fpx, scale, ls_em,
                                                 txt + ls, le - ls, false, 1e30f, NULL) * scale;
            }
        } else {
            while (pos < len && txt[pos] == ' ') pos++;
            ls = pos;
            le = pos;
            float pending_sp_w = 0.0f;
            uint32_t pending_sp_cnt = 0u;
            bool has_pending_sp = false;
            while (pos < len && txt[pos] != '\n') {
                if (txt[pos] == ' ') {
                    uint32_t sp0 = pos;
                    while (pos < len && txt[pos] == ' ') pos++;
                    if (line_w_phys > 0.0f) {
                        if (span_count == 0u) {
                            pending_sp_w += (float)(pos - sp0) * space_w_phys;
                            pending_sp_cnt += (pos - sp0);
                        } else {
                            pending_sp_w += wasm_measure_spanned_range(cmd, spans, span_count,
                                                                       base_slot, fpx, scale, ls_em,
                                                                       txt, sp0, pos);
                        }
                        has_pending_sp = true;
                    }
                    continue;
                }
                uint32_t ws = pos;
                while (pos < len && txt[pos] != ' ' && txt[pos] != '\n') pos++;
                float ww = (span_count == 0u)
                         ? (wasm_measure_run_cached(base_slot, fpx, scale, ls_em, txt + ws, pos - ws) * scale)
                         : wasm_measure_spanned_range(cmd, spans, span_count, base_slot, fpx, scale, ls_em, txt, ws, pos);
                float sp_track = 0.0f;
                if (ls_phys != 0.0f && line_w_phys > 0.0f && has_pending_sp) {
                    sp_track = (span_count == 0u) ? ((float)(pending_sp_cnt + 1u) * ls_phys)
                                                  : (2.0f * ls_phys);
                }
                float need = line_w_phys + pending_sp_w + sp_track + ww;
                if (ls_phys < 0.0f && need < 0.0f) need = 0.0f;
                if (line_w_phys > 0.0f && max_w_phys > fpx * scale * 1.5f &&
                    need > max_w_phys + 0.5f * scale) {
                    pos = ws;
                    break;
                }
                line_w_phys = need;
                le = pos;
                pending_sp_w = 0.0f;
                pending_sp_cnt = 0u;
                has_pending_sp = false;
            }
        }
        bool line_visible = !can_cull_y ||
                            ((pen_y + mat.ty + line_h_phys >= clip[1] - 4.0f) &&
                             (pen_y + mat.ty <= clip[3] + 4.0f));
        if (le > ls && line_visible) {
            float dx_phys = 0.0f;
            if (cmd->text_align == (uint8_t)IG_TEXT_CENTER) {
                dx_phys = fmaxf(0.0f, (cmd->rect.w * scale - line_w_phys) * 0.5f);
            } else if (cmd->text_align == (uint8_t)IG_TEXT_RIGHT) {
                dx_phys = fmaxf(0.0f, cmd->rect.w * scale - line_w_phys);
            }
            float pen_x = base_x_phys + dx_phys;
            if (span_count == 0u) {
                g_cur_text_sharp = wasm_default_text_sharp(scale, fpx);
                if (ls_em != 0.0f) {
                    ig_wasm_js_emit_run(base_slot, fpx, scale, ls_em, pen_x, pen_y,
                                        cmd->color.r, cmd->color.g, cmd->color.b, cmd->color.a,
                                        stem_dark_base, txt + ls, le - ls);
                } else {
                    (void)wasm_emit_word_runs(base_slot, fpx, scale, pen_x, pen_y,
                                              cmd->color, stem_dark_base,
                                              txt + ls, le - ls, space_w_phys, false);
                }
            } else {
                uint32_t p = ls;
                bool prev_run = false;
                while (p < le) {
                    uint32_t run_end = le;
                    const ig_text_span_t *sp = wasm_span_at(spans, span_count, p, le, &run_end);
                    uint32_t rslot = base_slot;
                    ig_rgba_t rcol = cmd->color;
                    float rsd = stem_dark_base;
                    bool rul = false;
                    if (sp) {
                        uint8_t wt = sp->bold ? 3u : cmd->font_weight;
                        rslot = wasm_font_slot(sp->monospace || cmd->monospace, wt, cmd->tabular_nums);
                        if (sp->fg_color.a > 1e-4f) rcol = sp->fg_color;
                        rsd = (is_dark && (rcol.r * 0.2126f + rcol.g * 0.7152f + rcol.b * 0.0722f > 0.35f)) ? 1.0f : 0.0f;
                        rul = sp->underline;
                    }
                    if (prev_run && ls_phys != 0.0f) pen_x += ls_phys;
                    float rfpx = g_ig_span_pills_registered ? ig_span_font_px(sp, fpx, cmd->monospace) : fpx;
                    g_cur_text_sharp = wasm_default_text_sharp(scale, rfpx);
                    ig_span_pill_insets_t ins = g_ig_span_pills_registered
                        ? ig_span_pill_insets(sp, p, run_end, rfpx)
                        : (ig_span_pill_insets_t){ 0.0f, 0.0f, 0.0f, 0.0f };
                    float text_x = pen_x + (ins.left_outer + ins.left_inner) * scale;
                    bool has_pill = (g_ig_span_pills_registered && sp && ig_span_has_pill(sp) && sp->bg_color.a > 0.001f);
                    float run_y = (rfpx < fpx) ? (pen_y + roundf((fpx - rfpx) * 0.50f * scale)) : pen_y;
                    float adv = 0.0f;
                    if (has_pill) {
                        adv = wasm_measure_run_cached(rslot, rfpx, scale, ls_em, txt + p, run_end - p) * scale;
                        float pad_l = (ins.left_inner  > 0.0f) ? (ins.left_inner  * scale) : (2.0f * scale);
                        float pad_r = (ins.right_inner > 0.0f) ? (ins.right_inner * scale) : (2.0f * scale);
                        wasm_span_pill_t pill = {
                            .bg         = sp->bg_color,
                            .radius_px  = sp->bg_radius_px,
                            .pad_l_phys = pad_l,
                            .pad_r_phys = pad_r,
                        };
                        wasm_emit_span_pill_bg(text_x, adv, base_x_phys, pen_y, fpx,
                                               line_h_phys, scale, &pill, clip, mat, op);
                        ig_wasm_js_emit_run(rslot, rfpx, scale, ls_em, text_x, run_y,
                                            rcol.r, rcol.g, rcol.b, rcol.a, rsd, txt + p, run_end - p);
                    } else if (ls_em != 0.0f) {
                        ig_wasm_js_emit_run(rslot, rfpx, scale, ls_em, text_x, run_y,
                                            rcol.r, rcol.g, rcol.b, rcol.a, rsd, txt + p, run_end - p);
                        adv = wasm_measure_run_cached(rslot, rfpx, scale, ls_em, txt + p, run_end - p) * scale;
                    } else {
                        adv = wasm_emit_word_runs(rslot, rfpx, scale, text_x, run_y,
                                                  rcol, rsd, txt + p, run_end - p, 0.0f, true);
                    }
                    if (rul && adv > 1.0f) {
                        wasm_gpu_quad_t uq;
                        wasm_init_quad_base(&uq, 0.0f, clip, mat, op);
                        uq.rect[0] = text_x; uq.rect[1] = run_y + rfpx * 1.12f * scale;
                        uq.rect[2] = adv;    uq.rect[3] = fmaxf(1.0f, roundf(1.25f * scale));
                        wasm_set_quad_rgba(uq.fill_rgba, rcol);
                        uq.params[2] = 1.0f;
                        wasm_push_quad(&uq);
                    }
                    pen_x = text_x + adv + (ins.right_inner + ins.right_outer) * scale;
                    prev_run = true;
                    p = run_end;
                }
            }
        }
        pen_y += line_h_phys;
        if (pos < len && txt[pos] == '\n') pos++;
    }
}

#endif /* IG_WASM_TEXT_H */
