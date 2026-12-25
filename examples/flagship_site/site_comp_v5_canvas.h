#ifndef IGNI_FLAGSHIP_SITE_COMP_V5_CANVAS_H
#define IGNI_FLAGSHIP_SITE_COMP_V5_CANVAS_H

/* ==================== Page 17: IG_CANVAS_2D & ig_viewport_2d_t ====================
 * Immediate-inside-retained 2D node & signal graph painter with zero per-frame heap
 * allocations, cubic Bezier patch cables, dashed active signal flow, hit regions,
 * and infinite cursor-anchored pan/zoom camera controls.
 */

#define CW_CV_NODE_COUNT 5u

typedef struct {
    uint64_t    id;
    const char *title;
    const char *subtitle;
    const char *metric;
    float       x, y, w, h;
    ig_tone_t   tone;
} cw_cv_node_t;

typedef struct {
    uint32_t from_idx;
    uint32_t to_idx;
} cw_cv_edge_t;

typedef struct {
    site_app_t      *app;
    ig_node_t        canvas;
    ig_viewport_2d_t vp;
    ig_sig_t         watch_sig;
    ig_sig_t         status_sig;
    uint64_t         selected_id;
    bool             initial_fit_done;
} cw_v5_canvas_rt_t;

static const cw_cv_node_t k_cw_cv_nodes[CW_CV_NODE_COUNT] = {
    { 1u, "Signal Source", "ig_tsig_f32()",  IG_BENCH_PAINT_NS_STR,   24.0f,  92.0f, 152.0f, 76.0f, IG_TONE_ACCENT  },
    { 2u, "Memo Graph",    "3-State DAG",    "0 glitches",           232.0f,  24.0f, 152.0f, 76.0f, IG_TONE_SUCCESS },
    { 3u, "Layout Solver", "Flex + Grid",    IG_BENCH_SUBTREE_MS_STR,232.0f, 156.0f, 152.0f, 76.0f, IG_TONE_WARNING },
    { 4u, "Render Plan",   "Flat SoA Cmds",  "0 allocs",   442.0f,  24.0f, 154.0f, 76.0f, IG_TONE_ACCENT  },
    { 5u, "GPU Backend",   "VK / WebGPU",    "144 Hz",     442.0f, 156.0f, 154.0f, 76.0f, IG_TONE_SUCCESS },
};

static const cw_cv_edge_t k_cw_cv_edges[5] = {
    { 0u, 1u },
    { 0u, 2u },
    { 1u, 3u },
    { 2u, 3u },
    { 3u, 4u },
};

static ig_rgba_t cw_cv_tone_color(const ig_tokens_t *tk, ig_tone_t tone) {
    if (tone == IG_TONE_SUCCESS) return tk->success_fg;
    if (tone == IG_TONE_WARNING) return tk->warning_fg;
    return tk->accent;
}

static const cw_cv_node_t *cw_cv_find_node(uint64_t id) {
    for (uint32_t i = 0u; i < CW_CV_NODE_COUNT; i++) {
        if (k_cw_cv_nodes[i].id == id) return &k_cw_cv_nodes[i];
    }
    return &k_cw_cv_nodes[0];
}

static void cw_cv_update_status(ig_ctx_t *ctx, cw_v5_canvas_rt_t *rt) {
    if (!rt) return;
    const cw_cv_node_t *n = cw_cv_find_node(rt->selected_id);
    int zpct = (int)(rt->vp.zoom * 100.0f + 0.5f);
    ig_sig_fmt(ctx, rt->status_sig,
               "Selected: %s (%s)  |  Zoom: %d%%  |  Pan: (%.0f, %.0f)  |  Nodes: %u",
               n->title, n->metric, zpct, (double)rt->vp.pan_x, (double)rt->vp.pan_y,
               (unsigned)CW_CV_NODE_COUNT);
}

static void cw_cv_paint_grid(ig_painter_t *p, ig_rect_t rect, const ig_viewport_2d_t *vp,
                             const ig_tokens_t *tk, bool is_dark) {
    float step = 28.0f * vp->zoom;
    if (step < 14.0f) step = 14.0f;
    if (step > 96.0f) step = 96.0f;
    float ox = fmodf(vp->pan_x, step);
    float oy = fmodf(vp->pan_y, step);
    if (ox < 0.0f) ox += step;
    if (oy < 0.0f) oy += step;
    ig_rgba_t line_c = ig_rgba_a(tk->border_subtle, is_dark ? 0.36f : 0.45f);
    for (float x = ox; x < rect.w; x += step) {
        ig_paint_line(p, (ig_vec2_t){ x, 0.0f }, (ig_vec2_t){ x, rect.h }, 1.0f, line_c);
    }
    for (float y = oy; y < rect.h; y += step) {
        ig_paint_line(p, (ig_vec2_t){ 0.0f, y }, (ig_vec2_t){ rect.w, y }, 1.0f, line_c);
    }
}

static void cw_cv_on_paint(ig_ctx_t *ctx, ig_painter_t *p, ig_rect_t rect, void *ud) {
    cw_v5_canvas_rt_t *rt = (cw_v5_canvas_rt_t *)ud;
    const ig_tokens_t *tk = ig_ctx_tokens(ctx);
    const ig_theme_t  *th = ig_ctx_theme(ctx);
    if (!rt || !tk || !th) return;

    if (!rt->initial_fit_done && rect.w > 16.0f && rect.h > 16.0f) {
        ig_rect_t wb = { 16.0f, 14.0f, 592.0f, 228.0f };
        ig_viewport_fit_rect(&rt->vp, wb, rect, 18.0f);
        if (rt->vp.zoom > 1.05f) {
            rt->vp.zoom = 1.0f;
            rt->vp.pan_x = (rect.w - 620.0f) * 0.5f;
            rt->vp.pan_y = (rect.h - 256.0f) * 0.5f;
        }
        rt->initial_fit_done = true;
    }

    uint64_t hovered = ig_canvas_hovered_hit(ctx, rt->canvas);
    cw_cv_paint_grid(p, rect, &rt->vp, tk, th->is_dark);

    ig_paint_save(p);
    ig_paint_apply_viewport(p, &rt->vp);

    /* 1. Cubic Bezier patch cables (dashed active signal path for selected node) */
    for (uint32_t i = 0u; i < 5u; i++) {
        const cw_cv_node_t *a = &k_cw_cv_nodes[k_cw_cv_edges[i].from_idx];
        const cw_cv_node_t *b = &k_cw_cv_nodes[k_cw_cv_edges[i].to_idx];
        ig_vec2_t p0 = { a->x + a->w, a->y + a->h * 0.5f };
        ig_vec2_t p1 = { b->x,        b->y + b->h * 0.5f };
        float dx = (p1.x - p0.x) * 0.52f;
        if (dx < 36.0f) dx = 36.0f;
        ig_vec2_t c1 = { p0.x + dx, p0.y };
        ig_vec2_t c2 = { p1.x - dx, p1.y };
        bool active = (a->id == rt->selected_id || b->id == rt->selected_id);
        if (active) {
            ig_paint_cubic_bezier_dashed(p, p0, c1, c2, p1, 2.5f, tk->accent, 9.0f, 5.0f, 0.0f);
        } else {
            ig_paint_cubic_bezier(p, p0, c1, c2, p1, 1.8f, ig_rgba_a(tk->fg_tertiary, 0.65f));
        }
    }

    /* 2. Five Stonebreak Core pipeline node cards with ports & hit regions */
    for (uint32_t i = 0u; i < CW_CV_NODE_COUNT; i++) {
        const cw_cv_node_t *n = &k_cw_cv_nodes[i];
        bool sel = (n->id == rt->selected_id);
        bool hov = (n->id == hovered);
        ig_rect_t card = { n->x, n->y, n->w, n->h };
        ig_radii_t rad = ig_radii_all(8.0f);
        ig_rgba_t accent = cw_cv_tone_color(tk, n->tone);

        ig_paint_shadow(p, card, rad, 0.0f, sel ? 5.0f : 3.0f, sel ? 14.0f : 9.0f, 0.0f,
                        ig_rgba_a(tk->surface_scrim, th->is_dark ? 0.42f : 0.16f));

        ig_rgba_t border = sel ? accent : (hov ? tk->border_strong : tk->border_subtle);
        float bw = sel ? 2.0f : (hov ? 1.4f : 1.0f);
        ig_paint_round_rect(p, card, rad, tk->surface_card, bw, border, 0.145f);

        /* Subtle top tonal header gradient */
        ig_grad_stop_t gstops[2] = {
            { ig_rgba_a(accent, th->is_dark ? 0.24f : 0.14f), 0.0f },
            { ig_rgba_a(accent, 0.0f),                        1.0f },
        };
        ig_rect_t hdr_r = { n->x + 1.0f, n->y + 1.0f, n->w - 2.0f, 26.0f };
        ig_paint_gradient_linear(p, hdr_r, (ig_radii_t){ 7.0f, 7.0f, 0.0f, 0.0f }, 90.0f, gstops, 2u);

        /* Node title, subtitle, and right-aligned metric */
        ig_paint_text(p, n->title, (ig_vec2_t){ n->x + 12.0f, n->y + 9.0f },
                      IG_ALIGN_START, IG_TYPE_SMALL, IG_FONT_WEIGHT_SEMIBOLD, tk->fg_primary);
        ig_paint_text(p, n->subtitle, (ig_vec2_t){ n->x + 12.0f, n->y + 34.0f },
                      IG_ALIGN_START, IG_TYPE_CODE_SM, IG_FONT_WEIGHT_REGULAR, tk->fg_secondary);
        ig_paint_text(p, n->metric, (ig_vec2_t){ n->x + n->w - 12.0f, n->y + 54.0f },
                      IG_ALIGN_END, IG_TYPE_CODE_SM, IG_FONT_WEIGHT_MEDIUM, tk->accent_fg);

        /* Input / output circular ports */
        if (i > 0u) {
            ig_paint_circle(p, n->x, n->y + n->h * 0.5f, 4.5f,
                            sel ? accent : tk->surface_elevated, 1.5f, border);
        }
        if (i + 1u < CW_CV_NODE_COUNT) {
            ig_paint_circle(p, n->x + n->w, n->y + n->h * 0.5f, 4.5f,
                            sel ? accent : accent, 1.5f, tk->surface_card);
        }

        char tip[96];
        snprintf(tip, sizeof(tip), "%s — %s (%s)", n->title, n->subtitle, n->metric);
        ig_paint_hit_rect(p, n->id, card, IG_CURSOR_POINTER, tip);
    }

    ig_paint_restore(p);

    /* 3. Viewport-space hint pill (bottom-right) */
    if (rect.w >= 240.0f) {
        ig_rect_t pill = { rect.w - 224.0f, rect.h - 28.0f, 214.0f, 20.0f };
        ig_paint_round_rect(p, pill, ig_radii_all(6.0f), tk->surface_popover, 1.0f, tk->border_subtle, 0.0f);
        ig_paint_text(p, "Drag pan · Wheel zoom · Click node",
                      (ig_vec2_t){ pill.x + pill.w * 0.5f, pill.y + 3.0f },
                      IG_ALIGN_CENTER, IG_TYPE_CODE_SM, IG_FONT_WEIGHT_REGULAR, tk->fg_primary);
    }
}

static void cw_cv_on_hit(ig_ctx_t *ctx, uint64_t hit_id, ig_ev_t *ev, void *ud) {
    cw_v5_canvas_rt_t *rt = (cw_v5_canvas_rt_t *)ud;
    if (!rt || hit_id == 0u || hit_id > CW_CV_NODE_COUNT) return;
    if (ev->type == IG_EV_CLICK) {
        rt->selected_id = hit_id;
        ig_sig_set_i32(ctx, rt->watch_sig, ig_sig_get_i32(ctx, rt->watch_sig) + 1);
    }
}

static void cw_cv_status_effect(ig_ctx_t *ctx, void *ud) {
    cw_v5_canvas_rt_t *rt = (cw_v5_canvas_rt_t *)ud;
    if (!rt) return;
    (void)ig_sig_get_i32(ctx, rt->watch_sig);
    IG_UNTRACK(ctx) {
        cw_cv_update_status(ctx, rt);
    }
}

static void cw_cv_zoom_in(ig_ev_t *ev, void *ud) {
    cw_v5_canvas_rt_t *rt = (cw_v5_canvas_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ev->ctx, rt->canvas)) return;
    ig_rect_t r = ig_node_rect(ev->ctx, rt->canvas);
    ig_viewport_zoom_at_ctx(ev->ctx, &rt->vp, r.w * 0.5f, r.h * 0.5f, 1.25f);
}

static void cw_cv_zoom_out(ig_ev_t *ev, void *ud) {
    cw_v5_canvas_rt_t *rt = (cw_v5_canvas_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ev->ctx, rt->canvas)) return;
    ig_rect_t r = ig_node_rect(ev->ctx, rt->canvas);
    ig_viewport_zoom_at_ctx(ev->ctx, &rt->vp, r.w * 0.5f, r.h * 0.5f, 0.80f);
}

static void cw_cv_fit_graph(ig_ev_t *ev, void *ud) {
    cw_v5_canvas_rt_t *rt = (cw_v5_canvas_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ev->ctx, rt->canvas)) return;
    ig_rect_t r  = ig_node_rect(ev->ctx, rt->canvas);
    ig_rect_t wb = { 16.0f, 14.0f, 592.0f, 228.0f };
    ig_viewport_fit_rect_ctx(ev->ctx, &rt->vp, wb, r, 18.0f);
}

static void cw_cv_reset_view(ig_ev_t *ev, void *ud) {
    cw_v5_canvas_rt_t *rt = (cw_v5_canvas_rt_t *)ud;
    if (!rt) return;
    rt->vp.zoom  = 1.0f;
    rt->vp.pan_x = 12.0f;
    rt->vp.pan_y = 24.0f;
    rt->selected_id = 1u;
    ig_viewport_2d_notify(ev->ctx, &rt->vp);
}

/* ── Page 17 Entrypoint ── */
static void cw_mount_playground_canvas_2d(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    ig_ctx_t *_ig_ctx = ctx;
    cw_v5_canvas_rt_t *rt = (cw_v5_canvas_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(cw_v5_canvas_rt_t));
    if (!rt) return;
    rt->app         = app;
    rt->selected_id = 1u;
    rt->watch_sig   = ig_sig_i32(ctx, 1);
    rt->status_sig  = ig_sig_str(ctx, "Selected: Signal Source (" IG_BENCH_PAINT_NS_STR ")  |  Zoom: 100%  |  Pan: (0, 0)  |  Nodes: 5");
    ig_viewport_2d_init(&rt->vp, 0.35f, 3.0f);
    ig_viewport_2d_set_change_sig(&rt->vp, rt->watch_sig);

    IG_CARD(&(ig_card_t){
        .title    = "Interactive Node & Signal Graph (IG_CANVAS_2D + ig_viewport_2d_t)",
        .subtitle = "Streams shadows, gradients, cubic Bezier cables, dashed active paths, shaped text, and hit regions straight into ig_render_plan_t with 0 per-frame heap allocations.",
        .elev     = IG_ELEV_2,
        .gap      = ig_rem(0.75f),
    }) {
        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.40f), .align_y = IG_CENTER, .wrap = true }) {
                IG_BUTTON(&(ig_btn_t){
                    .label = "Zoom Out", .icon = IG_ICON_MINUS, .variant = IG_BTN_SURFACE,
                    .on_click = cw_cv_zoom_out, .ud = rt,
                });
                IG_BUTTON(&(ig_btn_t){
                    .label = "Zoom In", .icon = IG_ICON_PLUS, .variant = IG_BTN_SURFACE,
                    .on_click = cw_cv_zoom_in, .ud = rt,
                });
                IG_BUTTON(&(ig_btn_t){
                    .label = "Fit Graph", .icon = IG_ICON_MAXIMIZE, .variant = IG_BTN_TINTED,
                    .on_click = cw_cv_fit_graph, .ud = rt,
                });
                IG_BUTTON(&(ig_btn_t){
                    .label = "Reset View", .icon = IG_ICON_REPEAT, .variant = IG_BTN_GHOST,
                    .on_click = cw_cv_reset_view, .ud = rt,
                });
            }
            IG_BADGE(&(ig_badge_t){ .text = "0 Alloc / Frame", .tone = IG_TONE_SUCCESS });
        }

        IG_TEXT_BIND(rt->status_sig, &(ig_text_t){
            .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
        });

        rt->canvas = IG_CANVAS_2D(&(ig_canvas_2d_t){
            .w          = ig_pct(100.0f),
            .h          = ig_rem(compact ? 16.5f : 20.0f),
            .bg_tok     = IG_TOK_SURFACE_BASE,
            .border_tok = IG_TOK_BORDER_SUBTLE,
            .radius_rem = 0.65f,
            .watch_sig  = rt->watch_sig,
            .viewport   = &rt->vp,
            .on_paint   = cw_cv_on_paint,
            .on_hit     = cw_cv_on_hit,
            .a11y_label = "Interactive 2D node and signal graph canvas",
            .ud         = rt,
        });
    }
    ig_effect_create(ctx, cw_cv_status_effect, rt);
}

#endif /* IGNI_FLAGSHIP_SITE_COMP_V5_CANVAS_H */
