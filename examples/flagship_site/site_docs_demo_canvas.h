#ifndef IGNI_FLAGSHIP_SITE_DOCS_DEMO_CANVAS_H
#define IGNI_FLAGSHIP_SITE_DOCS_DEMO_CANVAS_H

#include "site_state.h"

/* ==================== Ch. 17 Inline Demo: Interactive 2D Bezier Canvas & Camera ====================
 * Demonstrates immediate-inside-retained IG_CANVAS_2D + ig_viewport_2d_t pan/zoom +
 * circular hit regions (ig_paint_hit_circle) + 0-layout watch_sig updates.
 */

typedef struct {
    ig_node_t        canvas;
    ig_viewport_2d_t vp;
    ig_sig_i32_t     watch_sig;
    ig_sig_str_t     status_sig;
    uint64_t         selected_id;
    uint32_t         curve_preset;
    bool             initial_fit_done;
} doc_canvas_rt_t;

static void doc_cv_get_pts(uint32_t preset, ig_vec2_t pts[4]) {
    static const float k_ctrl_y[3][2] = {
        {  30.0f, 168.0f },
        { 168.0f,  26.0f },
        {  18.0f,  42.0f },
    };
    uint32_t idx = preset % 3u;
    pts[0] = (ig_vec2_t){  42.0f, 114.0f };
    pts[1] = (ig_vec2_t){ 162.0f, k_ctrl_y[idx][0] };
    pts[2] = (ig_vec2_t){ 298.0f, k_ctrl_y[idx][1] };
    pts[3] = (ig_vec2_t){ 418.0f,  86.0f };
}

static void doc_cv_update_status(ig_ctx_t *ctx, doc_canvas_rt_t *rt) {
    if (!rt) return;
    static const char *const k_names[4] = { "Start (P0)", "Control 1 (C1)", "Control 2 (C2)", "End (P1)" };
    ig_vec2_t pts[4];
    doc_cv_get_pts(rt->curve_preset, pts);
    uint32_t sel = (rt->selected_id >= 1u && rt->selected_id <= 4u) ? (uint32_t)(rt->selected_id - 1u) : 1u;
    int zpct = (int)(rt->vp.zoom * 100.0f + 0.5f);
    ig_tsig_fmt(ctx, rt->status_sig,
                "Selected: %s (%.0f, %.0f)  |  Zoom: %d%%  |  Curve #%u  |  0 layout passes",
                k_names[sel], (double)pts[sel].x, (double)pts[sel].y,
                zpct, (unsigned)((rt->curve_preset % 3u) + 1u));
}

static void doc_cv_on_paint(ig_ctx_t *ctx, ig_painter_t *p, ig_rect_t rect, void *ud) {
    doc_canvas_rt_t *rt = (doc_canvas_rt_t *)ud;
    const ig_tokens_t *tk = ig_ctx_tokens(ctx);
    const ig_theme_t  *th = ig_ctx_theme(ctx);
    if (!rt || !tk || !th) return;

    if (!rt->initial_fit_done && rect.w > 16.0f && rect.h > 16.0f) {
        ig_rect_t wb = { 16.0f, 8.0f, 428.0f, 184.0f };
        ig_viewport_fit_rect(&rt->vp, wb, rect, 16.0f);
        if (rt->vp.zoom > 1.05f) {
            rt->vp.zoom  = 1.0f;
            rt->vp.pan_x = (rect.w - 460.0f) * 0.5f;
            rt->vp.pan_y = (rect.h - 200.0f) * 0.5f;
        }
        rt->initial_fit_done = true;
    }

    /* Subtle background grid */
    float step = 26.0f * rt->vp.zoom;
    if (step < 14.0f) step = 14.0f;
    if (step > 84.0f) step = 84.0f;
    float ox = fmodf(rt->vp.pan_x, step);
    float oy = fmodf(rt->vp.pan_y, step);
    if (ox < 0.0f) ox += step;
    if (oy < 0.0f) oy += step;
    ig_rgba_t grid_c = ig_rgba_a(tk->border_subtle, th->is_dark ? 0.34f : 0.44f);
    for (float x = ox; x < rect.w; x += step) {
        ig_paint_line(p, (ig_vec2_t){ x, 0.0f }, (ig_vec2_t){ x, rect.h }, 1.0f, grid_c);
    }
    for (float y = oy; y < rect.h; y += step) {
        ig_paint_line(p, (ig_vec2_t){ 0.0f, y }, (ig_vec2_t){ rect.w, y }, 1.0f, grid_c);
    }

    ig_vec2_t pts[4];
    doc_cv_get_pts(rt->curve_preset, pts);
    uint64_t hovered = ig_canvas_hovered_hit(ctx, rt->canvas);

    ig_paint_save(p);
    ig_paint_apply_viewport(p, &rt->vp);

    /* Dashed tangent control arms + primary cubic Bezier curve */
    ig_rgba_t arm_c = ig_rgba_a(tk->fg_tertiary, 0.72f);
    ig_paint_line_dashed(p, pts[0], pts[1], 1.4f, arm_c, 5.0f, 4.0f, 0.0f);
    ig_paint_line_dashed(p, pts[2], pts[3], 1.4f, arm_c, 5.0f, 4.0f, 0.0f);
    ig_paint_cubic_bezier(p, pts[0], pts[1], pts[2], pts[3], 2.8f, tk->accent);

    /* 4 clickable circular control points with hit regions */
    static const char *const k_tags[4] = { "P0", "C1", "C2", "P1" };
    static const char *const k_tips[4] = {
        "Start Anchor P0 — click to inspect",
        "Control Handle C1 — click to inspect",
        "Control Handle C2 — click to inspect",
        "End Anchor P1 — click to inspect",
    };
    for (uint32_t i = 0u; i < 4u; i++) {
        uint64_t id = (uint64_t)(i + 1u);
        bool sel = (id == rt->selected_id);
        bool hov = (id == hovered);
        bool is_ctrl = (i == 1u || i == 2u);
        ig_rgba_t ring = sel ? tk->accent : (is_ctrl ? tk->warning_fg : tk->success_fg);
        ig_rgba_t fill = sel ? ring : tk->surface_card;
        float rad = sel ? 10.5f : (hov ? 9.5f : 8.5f);
        ig_paint_circle(p, pts[i].x, pts[i].y, rad, fill, sel ? 2.4f : 2.0f, ring);
        ig_paint_hit_circle(p, id, pts[i].x, pts[i].y, 14.0f, IG_CURSOR_POINTER, k_tips[i]);
        ig_paint_text(p, k_tags[i], (ig_vec2_t){ pts[i].x, pts[i].y + 15.0f },
                      IG_ALIGN_CENTER, IG_TYPE_CODE_SM, IG_FONT_WEIGHT_MEDIUM, tk->fg_primary);
    }

    ig_paint_restore(p);
}

static void doc_cv_on_hit(ig_ctx_t *ctx, uint64_t hit_id, ig_ev_t *ev, void *ud) {
    doc_canvas_rt_t *rt = (doc_canvas_rt_t *)ud;
    if (!rt || hit_id < 1u || hit_id > 4u) return;
    if (ev->type == IG_EV_CLICK) {
        rt->selected_id = hit_id;
        ig_set(ctx, rt->watch_sig, ig_get(ctx, rt->watch_sig) + 1);
    }
}

static void doc_cv_status_effect(ig_ctx_t *ctx, void *ud) {
    doc_canvas_rt_t *rt = (doc_canvas_rt_t *)ud;
    if (!rt) return;
    (void)ig_get(ctx, rt->watch_sig);
    IG_UNTRACK(ctx) {
        doc_cv_update_status(ctx, rt);
    }
}

static void doc_cv_on_zoom_in(ig_ev_t *ev, void *ud) {
    doc_canvas_rt_t *rt = (doc_canvas_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ev->ctx, rt->canvas)) return;
    ig_rect_t r = ig_node_rect(ev->ctx, rt->canvas);
    ig_viewport_zoom_at_ctx(ev->ctx, &rt->vp, r.w * 0.5f, r.h * 0.5f, 1.25f);
}

static void doc_cv_on_zoom_out(ig_ev_t *ev, void *ud) {
    doc_canvas_rt_t *rt = (doc_canvas_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ev->ctx, rt->canvas)) return;
    ig_rect_t r = ig_node_rect(ev->ctx, rt->canvas);
    ig_viewport_zoom_at_ctx(ev->ctx, &rt->vp, r.w * 0.5f, r.h * 0.5f, 0.80f);
}

static void doc_cv_on_cycle_curve(ig_ev_t *ev, void *ud) {
    doc_canvas_rt_t *rt = (doc_canvas_rt_t *)ud;
    if (!rt) return;
    rt->curve_preset = (rt->curve_preset + 1u) % 3u;
    ig_set(ev->ctx, rt->watch_sig, ig_get(ev->ctx, rt->watch_sig) + 1);
}

static void doc_cv_on_reset(ig_ev_t *ev, void *ud) {
    doc_canvas_rt_t *rt = (doc_canvas_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ev->ctx, rt->canvas)) return;
    ig_rect_t r  = ig_node_rect(ev->ctx, rt->canvas);
    ig_rect_t wb = { 16.0f, 8.0f, 428.0f, 184.0f };
    rt->selected_id  = 2u;
    rt->curve_preset = 0u;
    ig_viewport_fit_rect_ctx(ev->ctx, &rt->vp, wb, r, 16.0f);
}

static void doc_mount_demo_canvas_motion(ig_ctx_t *ctx, site_app_t *app, bool compact) {
    (void)app;
    doc_canvas_rt_t *rt = (doc_canvas_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(doc_canvas_rt_t));
    if (!rt) return;
    rt->selected_id = 2u;
    rt->watch_sig   = ig_tsig_i32(ctx, 1);
    rt->status_sig  = ig_tsig_str(ctx, "Selected: Control 1 (C1) (162, 30)  |  Zoom: 100%  |  Curve #1  |  0 layout passes");
    ig_viewport_2d_init(&rt->vp, 0.35f, 3.5f);
    ig_viewport_2d_set_change_sig(&rt->vp, rt->watch_sig.sig);

    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.60f), .w = ig_pct(100.0f) }) {
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                .wrap = true, .w = ig_pct(100.0f) }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.40f), .align_y = IG_CENTER, .wrap = true }) {
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Cycle Curve", .icon = IG_ICON_SPARKLES, .variant = IG_BTN_SOLID,
                        .on_click = doc_cv_on_cycle_curve, .ud = rt,
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Zoom Out", .icon = IG_ICON_MINUS, .variant = IG_BTN_SURFACE,
                        .on_click = doc_cv_on_zoom_out, .ud = rt,
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Zoom In", .icon = IG_ICON_PLUS, .variant = IG_BTN_SURFACE,
                        .on_click = doc_cv_on_zoom_in, .ud = rt,
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Reset", .icon = IG_ICON_REPEAT, .variant = IG_BTN_GHOST,
                        .on_click = doc_cv_on_reset, .ud = rt,
                    });
                }
                IG_BADGE(&(ig_badge_t){ .text = "0 Layout / Paint", .tone = IG_TONE_SUCCESS });
            }

            IG_TEXT_BIND(rt->status_sig.sig, &(ig_text_t){
                .role = IG_TYPE_CODE_SM, .fg_tok = IG_TOK_ACCENT_FG,
                .wrap = true, .fixed_box = true,
            });

            rt->canvas = IG_CANVAS_2D(&(ig_canvas_2d_t){
                .w          = ig_pct(100.0f),
                .h          = ig_rem(compact ? 12.5f : 14.5f),
                .bg_tok     = IG_TOK_SURFACE_BASE,
                .border_tok = IG_TOK_BORDER_SUBTLE,
                .radius_rem = 0.65f,
                .watch_sig  = rt->watch_sig.sig,
                .viewport   = &rt->vp,
                .on_paint   = doc_cv_on_paint,
                .on_hit     = doc_cv_on_hit,
                .a11y_label = "Docs Ch. 17 interactive 2D Bezier canvas",
                .ud         = rt,
            });
        }
    }
    (void)ig_effect_create(ctx, doc_cv_status_effect, rt);
}

#endif /* IGNI_FLAGSHIP_SITE_DOCS_DEMO_CANVAS_H */
