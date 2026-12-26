#include "ig_w4_internal.h"

/* ==================== 8. IG_CHART (Multi-Series 4x MSAA Vector Chart) ==================== */

#define W4_CHART_MAX_SERIES 8u
#define W4_CHART_MAX_TICKS  6u
#define W4_CHART_MAX_XLABS  8u

typedef struct w4_ch_rt w4_ch_rt_t;

typedef struct {
    ig_alloc_t  alloc;
    w4_ch_rt_t *rt;
    uint32_t    series_idx;
} w4_ch_leg_ud_t;

struct w4_ch_rt {
    ig_alloc_t       alloc;
    ig_node_t        root;
    ig_node_t        plot;
    ig_node_t        grid_vec;
    ig_node_t        crosshair;
    ig_node_t        tooltip;
    ig_node_t        tooltip_txt;
    ig_node_t        y_tick_txts[W4_CHART_MAX_TICKS];
    uint32_t         y_ticks;
    ig_node_t        area_vecs[W4_CHART_MAX_SERIES];
    ig_node_t        line_vecs[W4_CHART_MAX_SERIES];
    ig_node_t        leg_btns[W4_CHART_MAX_SERIES];
    ig_node_t        leg_dots[W4_CHART_MAX_SERIES];
    bool             visible[W4_CHART_MAX_SERIES];
    char            *s_labels[W4_CHART_MAX_SERIES];
    const float     *s_values[W4_CHART_MAX_SERIES];
    uint32_t         s_counts[W4_CHART_MAX_SERIES];
    ig_tone_t        s_tones[W4_CHART_MAX_SERIES];
    ig_rgba_t        s_colors[W4_CHART_MAX_SERIES];
    bool             s_has_color[W4_CHART_MAX_SERIES];
    uint32_t         series_count;
    char           **x_labels;
    uint32_t         x_label_count;
    char            *y_unit;
    ig_chart_mode_t  mode;
    ig_sig_t         ver_sig;
    bool             fixed_range;
    float            y_min;
    float            y_max;
    bool             hide_grid;
    int32_t          hover_idx;
};

static void w4_ch_leg_free(void *ud) {
    w4_ch_leg_ud_t *u = (w4_ch_leg_ud_t *)ud;
    if (!u) return;
    ig_alloc_t a = u->alloc;
    ig_mem_free(&a, u);
}

static void w4_ch_free(void *ud) {
    w4_ch_rt_t *rt = (w4_ch_rt_t *)ud;
    if (!rt) return;
    ig_alloc_t a = rt->alloc;
    for (uint32_t i = 0u; i < rt->series_count; i++) {
        ig_mem_free(&a, rt->s_labels[i]);
    }
    for (uint32_t i = 0u; i < rt->x_label_count; i++) {
        ig_mem_free(&a, rt->x_labels[i]);
    }
    ig_mem_free(&a, rt->x_labels);
    ig_mem_free(&a, rt->y_unit);
    ig_mem_free(&a, rt);
}

static ig_rgba_t w4_ch_series_color(const ig_ctx_t *ctx, const ig_tokens_t *tok, const w4_ch_rt_t *rt, uint32_t s) {
    ig_rgba_t col;
    if (rt->s_has_color[s] || rt->s_colors[s].a > 0.01f) {
        col = rt->s_colors[s];
    } else if (tok) {
        switch (rt->s_tones[s]) {
            case IG_TONE_ACCENT:  col = tok->accent_fg;    break;
            case IG_TONE_SUCCESS: col = tok->success_fg;   break;
            case IG_TONE_WARNING: col = tok->warning_fg;   break;
            case IG_TONE_DANGER:  col = tok->danger_fg;    break;
            case IG_TONE_MUTED:   col = tok->fg_secondary; break;
            case IG_TONE_DEFAULT:
            default:
                /* Curated distinct multi-series palette harmonized with active theme */
                switch (s % 6u) {
                    case 0u: col = tok->accent_fg;  break;
                    case 1u: col = tok->warning_fg; break;
                    case 2u: col = tok->success_fg; break;
                    case 3u: col = tok->danger_fg;  break;
                    case 4u: col = ig_color_hsv_to_rgb(265.0f, tok->is_dark ? 0.62f : 0.72f, tok->is_dark ? 0.94f : 0.56f, 1.0f); break;
                    default: col = ig_color_hsv_to_rgb(175.0f, tok->is_dark ? 0.72f : 0.78f, tok->is_dark ? 0.88f : 0.48f, 1.0f); break;
                }
                break;
        }
    } else {
        col = ig_color_hsv_to_rgb((float)(s * 55u % 360u), 0.75f, 0.85f, 1.0f);
    }
    /* Guarantee WCAG 1.4.11 >= 3.5:1 non-text contrast against BOTH plot base & card backgrounds */
    if (tok && ctx) {
        if (ig_wcag_contrast(col, tok->surface_card) < 3.5f) {
            col = ig_wcag_adapt_fg(col, tok->surface_card, &ctx->theme, 3.5f);
        }
        if (ig_wcag_contrast(col, tok->surface_base) < 3.5f) {
            col = ig_wcag_adapt_fg(col, tok->surface_base, &ctx->theme, 3.5f);
        }
    }
    return col;
}

/* Pure-C11 nice axis step (1 / 2 / 5 * 10^k, zero log10f dependency for freestanding WASM!) */
static float w4_ch_nice_step(float range, uint32_t ticks) {
    if (range <= 1e-6f) return 1.0f;
    float raw = range / (float)(ticks > 1u ? (ticks - 1u) : 1u);
    float mag = 1.0f;
    while (raw / mag >= 10.0f) mag *= 10.0f;
    while (raw / mag < 1.0f)   mag *= 0.1f;
    float norm = raw / mag;
    float nice = (norm <= 1.5f) ? 1.0f : (norm <= 3.0f ? 2.0f : (norm <= 7.0f ? 5.0f : 10.0f));
    return nice * mag;
}

static void w4_ch_fmt_val(float v, const char *unit, char *out, size_t cap) {
    float av = fabsf(v);
    if (av >= 100.0f || fabsf(v - floorf(v + 0.5f)) < 0.05f) {
        int iv = (int)floorf(v + (v >= 0.0f ? 0.5f : -0.5f));
        snprintf(out, cap, "%d%s", iv, unit ? unit : "");
    } else {
        snprintf(out, cap, "%.1f%s", (double)v, unit ? unit : "");
    }
}

static uint32_t w4_ch_max_samples(const w4_ch_rt_t *rt) {
    uint32_t mx = 0u;
    for (uint32_t s = 0u; s < rt->series_count; s++) {
        if (rt->s_counts[s] > mx) mx = rt->s_counts[s];
    }
    return mx;
}

static void w4_ch_sync(ig_ctx_t *ctx, void *ud) {
    w4_ch_rt_t *rt = (w4_ch_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ctx, rt->plot)) return;
    if (!ig_sig_is_null(rt->ver_sig)) (void)ig_sig_get_i32(ctx, rt->ver_sig);
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);

    /* Compute Y range across all visible series */
    float mn = 0.0f, mx = 1.0f;
    if (rt->fixed_range && rt->y_max > rt->y_min) {
        mn = rt->y_min;
        mx = rt->y_max;
    } else {
        bool have = false;
        for (uint32_t s = 0u; s < rt->series_count; s++) {
            if (!rt->visible[s] || !rt->s_values[s] || rt->s_counts[s] == 0u) continue;
            for (uint32_t i = 0u; i < rt->s_counts[s]; i++) {
                float v = rt->s_values[s][i];
                if (!have) { mn = mx = v; have = true; }
                else {
                    if (v < mn) mn = v;
                    if (v > mx) mx = v;
                }
            }
        }
        if (!have) { mn = 0.0f; mx = 100.0f; }
        if (rt->mode == IG_CHART_BAR && mn > 0.0f) mn = 0.0f;
        if (mx - mn < 1e-4f) { mn -= 1.0f; mx += 1.0f; }
        float step = w4_ch_nice_step(mx - mn, rt->y_ticks);
        mn = floorf(mn / step) * step;
        mx = ceilf(mx / step) * step;
        if (mx <= mn) mx = mn + step;
    }

    /* Update Y-axis ticks (top = mx, bottom = mn) */
    for (uint32_t t = 0u; t < rt->y_ticks; t++) {
        if (!ig_node_is_alive(ctx, rt->y_tick_txts[t])) continue;
        float frac = (rt->y_ticks > 1u) ? (1.0f - (float)t / (float)(rt->y_ticks - 1u)) : 1.0f;
        float tv = mn + frac * (mx - mn);
        char tb[24];
        w4_ch_fmt_val(tv, rt->y_unit, tb, sizeof(tb));
        ig_node_set_text(ctx, rt->y_tick_txts[t], tb);
    }

    const float vb_w  = 100.0f;
    const float vb_h  = 100.0f;
    const float pad_x = 2.0f;
    const float pad_y = 6.0f;
    const float plot_w = vb_w - 2.0f * pad_x;
    const float plot_h = vb_h - 2.0f * pad_y;

    /* Gridlines vector */
    if (!rt->hide_grid && ig_node_is_alive(ctx, rt->grid_vec)) {
        ig_path_t gp;
        ig_path_init(&gp, ctx->alloc);
        for (uint32_t t = 0u; t < rt->y_ticks; t++) {
            float frac = (rt->y_ticks > 1u) ? ((float)t / (float)(rt->y_ticks - 1u)) : 0.0f;
            float gy = pad_y + frac * plot_h;
            ig_path_move_to(&gp, pad_x, gy);
            ig_path_line_to(&gp, vb_w - pad_x, gy);
        }
        ig_rgba_t gcol = ig_rgba_a(tok->fg_primary, tok->is_dark ? 0.10f : 0.12f);
        ig_node_set_vector(ctx, rt->grid_vec, gp.cmds, gp.count, ig_rgba(0, 0, 0, 0), gcol, 1.0f);
        ig_node_set_vector_viewbox(ctx, rt->grid_vec, vb_w, vb_h);
        ig_node_set_vector_stroke_mode(ctx, rt->grid_vec, IG_STROKE_RAW_PX);
        ig_path_free(&gp);
    }

    /* Count visible series for grouped BAR layout */
    uint32_t vis_cnt = 0u;
    for (uint32_t s = 0u; s < rt->series_count; s++) {
        if (rt->visible[s]) vis_cnt++;
    }
    if (vis_cnt == 0u) vis_cnt = 1u;

    uint32_t vis_slot = 0u;
    for (uint32_t s = 0u; s < rt->series_count; s++) {
        ig_rgba_t col = w4_ch_series_color(ctx, tok, rt, s);
        if (ig_node_is_alive(ctx, rt->leg_dots[s])) {
            ig_node_set_bg_color(ctx, rt->leg_dots[s], col);
        }
        if (ig_node_is_alive(ctx, rt->leg_btns[s])) {
            ig_style_t lst = *ig_node_get_style(ctx, rt->leg_btns[s]);
            lst.opacity    = rt->visible[s] ? 1.0f : 0.50f;
            lst.border_w   = rt->visible[s] ? 1.5f : 0.0f;
            lst.border_tok = rt->visible[s] ? IG_TOK_BORDER_STRONG : IG_TOK_NONE;
            ig_node_set_style(ctx, rt->leg_btns[s], &lst);
            ig_a11y_set_states(ctx, rt->leg_btns[s], IG_A11Y_STATE_PRESSED, rt->visible[s]);
        }

        if (!rt->visible[s] || !rt->s_values[s] || rt->s_counts[s] == 0u) {
            if (ig_node_is_alive(ctx, rt->line_vecs[s])) {
                ig_node_set_vector(ctx, rt->line_vecs[s], NULL, 0u, ig_rgba(0, 0, 0, 0), ig_rgba(0, 0, 0, 0), 0.0f);
            }
            if (ig_node_is_alive(ctx, rt->area_vecs[s])) {
                ig_node_set_vector(ctx, rt->area_vecs[s], NULL, 0u, ig_rgba(0, 0, 0, 0), ig_rgba(0, 0, 0, 0), 0.0f);
            }
            continue;
        }

        uint32_t cnt = rt->s_counts[s];
        if (rt->mode == IG_CHART_BAR) {
            ig_path_t bp;
            ig_path_init(&bp, ctx->alloc);
            float group_w = plot_w / (float)cnt;
            float bar_w   = (group_w * 0.72f) / (float)vis_cnt;
            float base_y  = pad_y + plot_h;
            for (uint32_t i = 0u; i < cnt; i++) {
                float norm = ig_clampf((rt->s_values[s][i] - mn) / (mx - mn), 0.0f, 1.0f);
                float bh   = fmaxf(norm * plot_h, 0.8f);
                float bx   = pad_x + (float)i * group_w + group_w * 0.14f + (float)vis_slot * bar_w;
                float by   = base_y - bh;
                ig_path_rect(&bp, bx, by, fmaxf(bar_w - 0.5f, 1.0f), bh);
            }
            ig_node_set_vector(ctx, rt->area_vecs[s], bp.cmds, bp.count,
                               ig_rgba_a(col, 0.88f), ig_rgba(0, 0, 0, 0), 0.0f);
            ig_node_set_vector_viewbox(ctx, rt->area_vecs[s], vb_w, vb_h);
            ig_node_set_vector(ctx, rt->line_vecs[s], NULL, 0u, ig_rgba(0, 0, 0, 0), ig_rgba(0, 0, 0, 0), 0.0f);
            ig_path_free(&bp);
        } else {
            ig_path_t lp;
            ig_path_init(&lp, ctx->alloc);
            for (uint32_t i = 0u; i < cnt; i++) {
                float fx   = (cnt > 1u) ? ((float)i / (float)(cnt - 1u)) : 0.5f;
                float norm = ig_clampf((rt->s_values[s][i] - mn) / (mx - mn), 0.0f, 1.0f);
                float px   = pad_x + fx * plot_w;
                float py   = (pad_y + plot_h) - norm * plot_h;
                if (i == 0u) ig_path_move_to(&lp, px, py);
                else         ig_path_line_to(&lp, px, py);
            }
            ig_node_set_vector(ctx, rt->line_vecs[s], lp.cmds, lp.count,
                               ig_rgba(0, 0, 0, 0), col, 2.0f);
            ig_node_set_vector_viewbox(ctx, rt->line_vecs[s], vb_w, vb_h);
            ig_node_set_vector_stroke_mode(ctx, rt->line_vecs[s], IG_STROKE_RAW_PX);

            if (rt->mode == IG_CHART_AREA && cnt >= 2u) {
                ig_path_line_to(&lp, pad_x + plot_w, pad_y + plot_h);
                ig_path_line_to(&lp, pad_x, pad_y + plot_h);
                ig_path_close(&lp);
                ig_node_set_vector(ctx, rt->area_vecs[s], lp.cmds, lp.count,
                                   ig_rgba_a(col, tok->is_dark ? 0.22f : 0.16f),
                                   ig_rgba(0, 0, 0, 0), 0.0f);
                ig_node_set_vector_viewbox(ctx, rt->area_vecs[s], vb_w, vb_h);
            } else {
                ig_node_set_vector(ctx, rt->area_vecs[s], NULL, 0u,
                                   ig_rgba(0, 0, 0, 0), ig_rgba(0, 0, 0, 0), 0.0f);
            }
            ig_path_free(&lp);
        }
        vis_slot++;
    }
}

static void w4_ch_show_idx(ig_ctx_t *ctx, w4_ch_rt_t *rt, uint32_t idx) {
    uint32_t max_n = w4_ch_max_samples(rt);
    if (max_n == 0u) return;
    if (idx >= max_n) idx = max_n - 1u;

    float snap_x;
    if (rt->mode == IG_CHART_BAR) {
        snap_x = ((float)idx + 0.5f) / (float)max_n;
    } else if (max_n > 1u) {
        snap_x = (float)idx / (float)(max_n - 1u);
    } else {
        snap_x = 0.5f;
    }

    rt->hover_idx = (int32_t)idx;

    /* Move vertical crosshair paint-only (0 layout passes!) */
    if (ig_node_is_alive(ctx, rt->crosshair)) {
        ig_node_set_display(ctx, rt->crosshair, IG_DISPLAY_FLEX);
        ig_style_t cst = *ig_node_get_style(ctx, rt->crosshair);
        cst.use_paint_slide = true;
        cst.paint_slide_x   = snap_x;
        cst.paint_slide_y   = 0.0f;
        ig_node_set_style(ctx, rt->crosshair, &cst);
    }

    /* Update live readout tooltip & accessible value_str */
    char buf[256];
    size_t pos = 0u;
    if (idx < rt->x_label_count && rt->x_labels[idx]) {
        pos += (size_t)snprintf(buf + pos, sizeof(buf) - pos, "%s: ", rt->x_labels[idx]);
    } else {
        pos += (size_t)snprintf(buf + pos, sizeof(buf) - pos, "#%u: ", (unsigned)idx);
    }
    bool first = true;
    for (uint32_t s = 0u; s < rt->series_count && pos + 8u < sizeof(buf); s++) {
        if (!rt->visible[s] || !rt->s_values[s] || idx >= rt->s_counts[s]) continue;
        char vb[24];
        w4_ch_fmt_val(rt->s_values[s][idx], rt->y_unit, vb, sizeof(vb));
        const char *sl = rt->s_labels[s] ? rt->s_labels[s] : "S";
        pos += (size_t)snprintf(buf + pos, sizeof(buf) - pos, "%s%s %s",
                                first ? "" : " | ", sl, vb);
        first = false;
    }
    ig_a11y_set_value_str(ctx, rt->plot, buf);
    if (ig_node_is_alive(ctx, rt->tooltip) && ig_node_is_alive(ctx, rt->tooltip_txt)) {
        ig_node_set_display(ctx, rt->tooltip, IG_DISPLAY_FLEX);
        ig_node_set_text(ctx, rt->tooltip_txt, buf);
    }
}

static void w4_ch_hide_readout(ig_ctx_t *ctx, w4_ch_rt_t *rt) {
    rt->hover_idx = -1;
    if (ig_node_is_alive(ctx, rt->crosshair)) {
        ig_node_set_display(ctx, rt->crosshair, IG_DISPLAY_NONE);
    }
    if (ig_node_is_alive(ctx, rt->tooltip)) {
        ig_node_set_display(ctx, rt->tooltip, IG_DISPLAY_NONE);
    }
}

static void w4_ch_update_hover(ig_ctx_t *ctx, w4_ch_rt_t *rt, float local_x) {
    ig_rect_t pr = ig_node_rect(ctx, rt->plot);
    uint32_t max_n = w4_ch_max_samples(rt);
    if (pr.w <= 1.0f || max_n == 0u) return;

    float norm = ig_clampf(local_x / pr.w, 0.0f, 1.0f);
    uint32_t idx;
    if (rt->mode == IG_CHART_BAR) {
        idx = (uint32_t)floorf(norm * (float)max_n);
        if (idx >= max_n) idx = max_n - 1u;
    } else if (max_n > 1u) {
        idx = (uint32_t)floorf(norm * (float)(max_n - 1u) + 0.5f);
        if (idx >= max_n) idx = max_n - 1u;
    } else {
        idx = 0u;
    }
    w4_ch_show_idx(ctx, rt, idx);
}

static void w4_ch_plot_move(ig_ev_t *ev, void *ud) {
    w4_ch_update_hover(ev->ctx, (w4_ch_rt_t *)ud, ev->local_x);
}

static void w4_ch_plot_leave(ig_ev_t *ev, void *ud) {
    w4_ch_hide_readout(ev->ctx, (w4_ch_rt_t *)ud);
}

static void w4_ch_plot_focus(ig_ev_t *ev, void *ud) {
    w4_ch_rt_t *rt = (w4_ch_rt_t *)ud;
    uint32_t max_n = w4_ch_max_samples(rt);
    if (max_n == 0u) return;
    uint32_t idx = (rt->hover_idx >= 0 && (uint32_t)rt->hover_idx < max_n) ? (uint32_t)rt->hover_idx : 0u;
    w4_ch_show_idx(ev->ctx, rt, idx);
}

static void w4_ch_plot_blur(ig_ev_t *ev, void *ud) {
    w4_ch_hide_readout(ev->ctx, (w4_ch_rt_t *)ud);
}

static void w4_ch_plot_key(ig_ev_t *ev, void *ud) {
    w4_ch_rt_t *rt = (w4_ch_rt_t *)ud;
    uint32_t max_n = w4_ch_max_samples(rt);
    if (max_n == 0u) return;
    int32_t cur = rt->hover_idx >= 0 ? rt->hover_idx : 0;
    if (ev->key == IG_KEY_LEFT) {
        if (cur > 0) cur--;
        w4_ch_show_idx(ev->ctx, rt, (uint32_t)cur);
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_RIGHT) {
        if ((uint32_t)(cur + 1) < max_n) cur++;
        w4_ch_show_idx(ev->ctx, rt, (uint32_t)cur);
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_HOME) {
        w4_ch_show_idx(ev->ctx, rt, 0u);
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_END) {
        w4_ch_show_idx(ev->ctx, rt, max_n - 1u);
        ev->prevent_default = true;
    } else if (ev->key == IG_KEY_ESCAPE && rt->hover_idx >= 0) {
        w4_ch_hide_readout(ev->ctx, rt);
        ev->prevent_default = true;
        ev->stop_propagation = true;
    }
}

static void w4_ch_leg_click(ig_ev_t *ev, void *ud) {
    w4_ch_leg_ud_t *u = (w4_ch_leg_ud_t *)ud;
    if (!u || !u->rt || u->series_idx >= u->rt->series_count) return;
    u->rt->visible[u->series_idx] = !u->rt->visible[u->series_idx];
    w4_ch_sync(ev->ctx, u->rt);
    ev->stop_propagation = true;
}

static void w4_ch_leg_key(ig_ev_t *ev, void *ud) {
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        w4_ch_leg_click(ev, ud);
        ev->prevent_default = true;
    }
}

ig_node_t ig_build_chart(ig_ctx_t *ctx, const ig_chart_t *spec) {
    ig_node_t root = ig_build_box(ctx, &(const ig_box_t){
                    .dir = IG_DIR_COL, .gap = ig_rem(0.45f), .pad = ig_pad_rem(0.85f),
            .w = (spec && ig_len_unit(spec->w) != IG_LEN_AUTO) ? spec->w : ig_pct(100.0f),
                    .bg_tok = IG_TOK_SURFACE_CARD, .border_w = 0.0f,
            .radius_rem = 0.68f, .elev = IG_ELEV_1, .inner_rim = 0.145f,
        .role       = IG_A11Y_ROLE_REGION,
        .a11y_label = (spec && spec->a11y_label && spec->a11y_label[0])
                    ? spec->a11y_label
                    : ((spec && spec->title && spec->title[0]) ? spec->title : "Chart"),
    });
    if (!spec || ig_node_is_null(root)) return root;

    uint32_t scnt = spec->series_count;
    if (scnt > W4_CHART_MAX_SERIES) scnt = W4_CHART_MAX_SERIES;
    uint32_t yticks = spec->y_ticks ? spec->y_ticks : 4u;
    if (yticks < 2u) yticks = 2u;
    if (yticks > W4_CHART_MAX_TICKS) yticks = W4_CHART_MAX_TICKS;

    w4_ch_rt_t *rt = (w4_ch_rt_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_ch_rt_t));
    if (!rt) return root;
    rt->alloc        = ctx->alloc;
    rt->root         = root;
    rt->series_count = scnt;
    rt->y_ticks      = yticks;
    rt->mode         = spec->mode;
    rt->ver_sig      = spec->version_sig;
    rt->fixed_range  = spec->fixed_range;
    rt->y_min        = spec->y_min;
    rt->y_max        = spec->y_max;
    rt->hide_grid    = spec->hide_grid;
    rt->y_unit       = spec->y_unit ? ig_strdup_alloc(&ctx->alloc, spec->y_unit) : NULL;
    rt->hover_idx    = -1;

    for (uint32_t s = 0u; s < scnt; s++) {
        rt->visible[s]     = true;
        rt->s_labels[s]    = ig_strdup_alloc(&ctx->alloc, (spec->series && spec->series[s].label) ? spec->series[s].label : "Series");
        rt->s_values[s]    = spec->series ? spec->series[s].values : NULL;
        rt->s_counts[s]    = spec->series ? spec->series[s].count : 0u;
        rt->s_tones[s]     = spec->series ? spec->series[s].tone : IG_TONE_DEFAULT;
        rt->s_colors[s]    = spec->series ? spec->series[s].color : ig_rgba(0, 0, 0, 0);
        rt->s_has_color[s] = spec->series ? spec->series[s].has_color : false;
    }
    if (spec->x_labels && spec->x_label_count > 0u) {
        rt->x_label_count = spec->x_label_count;
        rt->x_labels = (char **)ig_mem_calloc(&ctx->alloc, spec->x_label_count, sizeof(char *));
        for (uint32_t i = 0u; i < spec->x_label_count; i++) {
            rt->x_labels[i] = ig_strdup_alloc(&ctx->alloc, spec->x_labels[i] ? spec->x_labels[i] : "");
        }
    }

    ig_builder_push(ctx, root);

    /* Header: Title + Interactive Legend */
    if ((spec->title && spec->title[0]) || (!spec->hide_legend && scnt > 0u)) {
        ig_node_t hdr = ig_build_row(ctx, &(const ig_row_t){
            .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
            .gap = ig_rem(0.45f), .wrap = true, .w = ig_pct(100.0f),
        });
        ig_builder_push(ctx, hdr);
        if (spec->title && spec->title[0]) {
            ig_build_text(ctx, spec->title, &(const ig_text_t){
                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
            });
        }
        if (!spec->hide_legend && scnt > 0u) {
            ig_node_t leg = ig_build_row(ctx, &(const ig_row_t){
                .gap = ig_rem(0.35f), .wrap = true, .align_y = IG_CENTER, .w = ig_pct(100.0f),
            });
            ig_builder_push(ctx, leg);
            for (uint32_t s = 0u; s < scnt; s++) {
                char llbl[80];
                snprintf(llbl, sizeof(llbl), "Toggle %s", rt->s_labels[s]);
                ig_node_t lbtn = ig_build_box(ctx, &(const ig_box_t){
                                            .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.30f),
                        .pad = ig_pad_xy_rem(0.45f, 0.18f), .min_h = ig_rem(2.05f),
                        .max_w = ig_pct(100.0f), .cursor = IG_CURSOR_POINTER,
                    .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.30f,
                    .role       = IG_A11Y_ROLE_BUTTON,
                    .a11y_label = llbl,
                });
                ig_a11y_set_states(ctx, lbtn, IG_A11Y_STATE_FOCUSABLE, true);
                ig_builder_push(ctx, lbtn);
                ig_node_t dot = ig_build_box(ctx, &(const ig_box_t){
                    .w = ig_rem(0.55f), .h = ig_rem(0.55f), .no_shrink = true,
                    .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.28f,
                });
                ig_a11y_set_states(ctx, dot, IG_A11Y_STATE_HIDDEN, true);
                ig_node_t ltxt = ig_build_text(ctx, rt->s_labels[s], &(const ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
                    .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                });
                {
                    uint32_t ltidx = 0u;
                    if (ig_node_resolve(ctx, ltxt, &ltidx)) {
                        ctx->nodes.layout_hot[ltidx].flex_shrink = 1.0f;
                    }
                }
                ig_builder_pop(ctx);

                rt->leg_btns[s] = lbtn;
                rt->leg_dots[s] = dot;

                w4_ch_leg_ud_t *lu = (w4_ch_leg_ud_t *)ig_mem_calloc(&ctx->alloc, 1u, sizeof(w4_ch_leg_ud_t));
                if (lu) {
                    lu->alloc      = ctx->alloc;
                    lu->rt         = rt;
                    lu->series_idx = s;
                    ig_on_cleanup(ctx, w4_ch_leg_free, lu);
                    ig_node_on(ctx, lbtn, IG_EV_CLICK,    false, w4_ch_leg_click, lu);
                    ig_node_on(ctx, lbtn, IG_EV_KEY_DOWN, false, w4_ch_leg_key,   lu);
                }
            }
            ig_builder_pop(ctx);
        }
        ig_builder_pop(ctx);
    }

    /* Plot Area Row: Y-axis ticks + Vector Plot Canvas */
    ig_len_t plot_h = (ig_len_unit(spec->h) != IG_LEN_AUTO) ? spec->h : ig_rem(11.0f);
    ig_node_t body = ig_build_row(ctx, &(const ig_row_t){
        .gap = ig_rem(0.40f), .align_y = IG_STRETCH, .w = ig_pct(100.0f), .h = plot_h,
    });
    ig_builder_push(ctx, body);

    /* Y-axis tick column */
    ig_node_t ycol = ig_build_col(ctx, &(const ig_col_t){
        .align_x = IG_END, .align_y = IG_SPACE_BETWEEN,
        .w = ig_rem(3.4f), .h = ig_pct(100.0f),
    });
    {
        uint32_t ycidx = 0u;
        if (ig_node_resolve(ctx, ycol, &ycidx)) ctx->nodes.layout_hot[ycidx].flex_shrink = 0.0f;
    }
    ig_builder_push(ctx, ycol);
    for (uint32_t t = 0u; t < yticks; t++) {
        rt->y_tick_txts[t] = ig_build_text(ctx, "0", &(const ig_text_t){
            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
            .monospace = true, .align = IG_TEXT_RIGHT,
            .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true, .fixed_box = true,
        });
    }
    ig_builder_pop(ctx);

    /* Interactive Vector Plot Canvas (pointer hover + keyboard focus/arrow readout) */
    char plbl[96];
    snprintf(plbl, sizeof(plbl), "%s data plot",
             (spec->title && spec->title[0]) ? spec->title : "Chart");
    rt->plot = ig_build_box(ctx, &(const ig_box_t){
                    .dir = IG_DIR_COL, .w = ig_grow(1.0f), .h = ig_pct(100.0f),
            .clip_overflow = true, .cursor = IG_CURSOR_CROSSHAIR,
                    .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
            .border_w = 1.0f, .radius_rem = 0.35f,
        .role       = IG_A11Y_ROLE_REGION,
        .a11y_label = plbl,
    });
    ig_a11y_set_states(ctx, rt->plot, IG_A11Y_STATE_FOCUSABLE, true);
    {
        uint32_t pidx = 0u;
        if (ig_node_resolve(ctx, rt->plot, &pidx)) ctx->nodes.layout_hot[pidx].flex_grow = 1.0f;
    }

    ig_builder_push(ctx, rt->plot);

    /* Background gridlines vector layer */
    if (!spec->hide_grid) {
        rt->grid_vec = ig_node_create(ctx, IG_NODE_VECTOR);
        ig_node_append(ctx, rt->plot, rt->grid_vec);
        ig_layout_in_t gli = ig_layout_in_default();
        gli.pos = IG_POS_ABSOLUTE;
        gli.inset_x = ig_px(0.0f);
        gli.inset_y = ig_px(0.0f);
        gli.width   = ig_pct(100.0f);
        gli.height  = ig_pct(100.0f);
        ig_node_set_layout(ctx, rt->grid_vec, &gli);
        ig_node_set_pointer_events(ctx, rt->grid_vec, IG_PE_NONE);
    }

    /* Per-series area/bar + line vector layers */
    for (uint32_t s = 0u; s < scnt; s++) {
        rt->area_vecs[s] = ig_node_create(ctx, IG_NODE_VECTOR);
        ig_node_append(ctx, rt->plot, rt->area_vecs[s]);
        ig_layout_in_t ali = ig_layout_in_default();
        ali.pos     = IG_POS_ABSOLUTE;
        ali.inset_x = ig_px(0.0f);
        ali.inset_y = ig_px(0.0f);
        ali.width   = ig_pct(100.0f);
        ali.height  = ig_pct(100.0f);
        ig_node_set_layout(ctx, rt->area_vecs[s], &ali);
        ig_node_set_pointer_events(ctx, rt->area_vecs[s], IG_PE_NONE);

        rt->line_vecs[s] = ig_node_create(ctx, IG_NODE_VECTOR);
        ig_node_append(ctx, rt->plot, rt->line_vecs[s]);
        ig_node_set_layout(ctx, rt->line_vecs[s], &ali);
        ig_node_set_pointer_events(ctx, rt->line_vecs[s], IG_PE_NONE);
    }

    /* Paint-only vertical hover crosshair */
    ig_node_t ch_lane = ig_build_box(ctx, &(const ig_box_t){
        .dir = IG_DIR_ROW, .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                    .align_x = IG_START, .align_y = IG_STRETCH,
        .z_index = 4,
    });
    {
        uint32_t lidx = 0u;
        if (ig_node_resolve(ctx, ch_lane, &lidx)) {
            ctx->nodes.layout_hot[lidx].pos = (uint8_t)IG_POS_ABSOLUTE;
            ig_layout_ext_t *lx = ig_node_layout_ext_ensure(ctx, lidx);
            if (lx) { lx->inset_x = ig_px(0.0f); lx->inset_y = ig_px(0.0f); }
        }
        ig_node_set_pointer_events(ctx, ch_lane, IG_PE_NONE);
        ig_a11y_set_states(ctx, ch_lane, IG_A11Y_STATE_HIDDEN, true);
    }
    ig_builder_push(ctx, ch_lane);
    rt->crosshair = ig_build_box(ctx, &(const ig_box_t){
        .w = ig_px(1.5f), .h = ig_pct(100.0f), .no_shrink = true,
        .bg_tok = IG_TOK_ACCENT_FG, .opacity = 0.75f,
    });
    ig_node_set_pointer_events(ctx, rt->crosshair, IG_PE_NONE);
    ig_node_set_display(ctx, rt->crosshair, IG_DISPLAY_NONE);
    ig_builder_pop(ctx);

    /* Floating hover readout pill inside plot top-left */
    rt->tooltip = ig_build_box(ctx, &(const ig_box_t){
                    .dir = IG_DIR_ROW, .align_y = IG_CENTER,
            .pad = ig_pad_xy_rem(0.50f, 0.25f), .max_w = ig_pct(95.0f),
                    .bg_tok = IG_TOK_SURFACE_POPOVER, .border_tok = IG_TOK_BORDER_SUBTLE,
            .border_w = 1.0f, .radius_rem = 0.35f, .elev = IG_ELEV_2, .z_index = 6,
    });
    {
        uint32_t tidx = 0u;
        if (ig_node_resolve(ctx, rt->tooltip, &tidx)) {
            ctx->nodes.layout_hot[tidx].pos = (uint8_t)IG_POS_ABSOLUTE;
            ig_layout_ext_t *lx = ig_node_layout_ext_ensure(ctx, tidx);
            if (lx) { lx->inset_x = ig_rem(0.40f); lx->inset_y = ig_rem(0.35f); }
        }
        ig_node_set_pointer_events(ctx, rt->tooltip, IG_PE_NONE);
        ig_node_set_display(ctx, rt->tooltip, IG_DISPLAY_NONE);
    }
    ig_builder_push(ctx, rt->tooltip);
    rt->tooltip_txt = ig_build_text(ctx, "", &(const ig_text_t){
        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true,
        .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
    });
    ig_builder_pop(ctx);

    ig_builder_pop(ctx); /* plot */
    ig_builder_pop(ctx); /* body */

    /* Bottom X-axis labels (thin gracefully to <= 6 labels so 310px viewports never collide) */
    if (rt->x_label_count > 0u) {
        ig_node_t xrow = ig_build_row(ctx, &(const ig_row_t){
            .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
            .pad = ig_pad_trbl_rem(0.0f, 0.0f, 0.0f, 3.8f),
            .gap = ig_rem(0.25f), .w = ig_pct(100.0f),
        });
        ig_builder_push(ctx, xrow);
        uint32_t max_show = rt->x_label_count < 6u ? rt->x_label_count : 6u;
        for (uint32_t k = 0u; k < max_show; k++) {
            uint32_t xi = (max_show > 1u)
                        ? (uint32_t)((k * (rt->x_label_count - 1u)) / (max_show - 1u))
                        : 0u;
            ig_build_text(ctx, rt->x_labels[xi] ? rt->x_labels[xi] : "", &(const ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
            });
        }
        ig_builder_pop(ctx);
    }

    ig_builder_pop(ctx); /* root */

    ig_node_on(ctx, rt->plot, IG_EV_POINTER_MOVE,  false, w4_ch_plot_move,  rt);
    ig_node_on(ctx, rt->plot, IG_EV_POINTER_LEAVE, false, w4_ch_plot_leave, rt);
    ig_node_on(ctx, rt->plot, IG_EV_FOCUS,         false, w4_ch_plot_focus, rt);
    ig_node_on(ctx, rt->plot, IG_EV_BLUR,          false, w4_ch_plot_blur,  rt);
    ig_node_on(ctx, rt->plot, IG_EV_KEY_DOWN,      false, w4_ch_plot_key,   rt);
    ig_on_cleanup(ctx, w4_ch_free, rt);
    ig_effect_create(ctx, w4_ch_sync, rt);

    ctx->build_last = root;
    return root;
}
