#ifndef IGNI_FLAGSHIP_SITE_EX_TOPO_SCHEMATIC_H
#define IGNI_FLAGSHIP_SITE_EX_TOPO_SCHEMATIC_H
/* ============================================================================================
 * INTERACTIVE PAN/ZOOM 2D SCHEMATIC CANVAS (IG_CANVAS_2D + ig_viewport_2d_t)
 * Renders the full 4-stage hardware routing graph with smooth cubic Beziers, Direct Bypass
 * vs Cross-GPU PRIME bridge indicators, hoverable cable/node hit regions, and zoom/fit bar.
 * ============================================================================================ */

enum {
    EX_SCHEM_HIT_CPU_0 = 1001u, EX_SCHEM_HIT_CPU_1 = 1002u,
    EX_SCHEM_HIT_APP_0 = 1100u, /* 1100..1104 */
    EX_SCHEM_HIT_GPU_0 = 1201u, EX_SCHEM_HIT_GPU_1 = 1202u,
    EX_SCHEM_HIT_MON_0 = 1301u, EX_SCHEM_HIT_MON_1 = 1302u
};

static void ex_mc_schematic_sync_zoom_txt(ig_ctx_t *ctx, ex_mc_rt_t *rt) {
    if (!ctx || !rt) return;
    int pct = (int)(rt->schematic_vp.zoom * 100.0f + 0.5f);
    ig_sig_fmt(ctx, rt->schematic_zoom_txt, "%d%%", pct);
}

static void ex_mc_schematic_zoom_in(ig_ev_t *ev, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt) return;
    ig_rect_t r = ig_node_rect(ev->ctx, rt->schematic_cv);
    ig_viewport_zoom_at_ctx(ev->ctx, &rt->schematic_vp, r.w * 0.5f, r.h * 0.5f, 1.25f);
    ex_mc_schematic_sync_zoom_txt(ev->ctx, rt);
}

static void ex_mc_schematic_zoom_out(ig_ev_t *ev, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt) return;
    ig_rect_t r = ig_node_rect(ev->ctx, rt->schematic_cv);
    ig_viewport_zoom_at_ctx(ev->ctx, &rt->schematic_vp, r.w * 0.5f, r.h * 0.5f, 0.80f);
    ex_mc_schematic_sync_zoom_txt(ev->ctx, rt);
}

static void ex_mc_schematic_fit_rect(ig_ctx_t *ctx, ex_mc_rt_t *rt, ig_rect_t r) {
    if (!ctx || !rt) return;
    if (r.w > 20.0f && r.h > 20.0f) {
        ig_viewport_fit_rect_ctx(ctx, &rt->schematic_vp,
                                 (ig_rect_t){ 0.0f, 0.0f, 860.0f, 404.0f }, r, 18.0f);
    } else {
        rt->schematic_vp.pan_x = 16.0f; rt->schematic_vp.pan_y = 16.0f; rt->schematic_vp.zoom = 1.0f;
        ig_viewport_2d_notify(ctx, &rt->schematic_vp);
    }
    ex_mc_schematic_sync_zoom_txt(ctx, rt);
}

static void ex_mc_schematic_fit(ig_ev_t *ev, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt) return;
    ex_mc_schematic_fit_rect(ev->ctx, rt, ig_node_rect(ev->ctx, rt->schematic_cv));
}

static void ex_mc_schematic_on_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node;
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || rt->schematic_auto_fitted || rect.w <= 20.0f || rect.h <= 20.0f) return;
    rt->schematic_auto_fitted = true;
    ex_mc_schematic_fit_rect(ctx, rt, rect);
}

static void ex_mc_schematic_draw_node(ig_painter_t *p, const ig_tokens_t *tok,
                                      ig_rect_t r, ig_rgba_t accent, bool selected,
                                      const char *title, const char *sub,
                                      uint64_t hit_id, const char *tip) {
    ig_rgba_t bg  = selected ? ig_rgba_mix(tok->surface_card, accent, tok->is_dark ? 0.22f : 0.14f) : tok->surface_card;
    ig_rgba_t brd = selected ? accent : ig_rgba_a(tok->border_strong, 0.65f);
    ig_paint_shadow(p, r, ig_radii_all(8.0f), 0.0f, 2.0f, 8.0f, 0.0f, ig_rgba_a(tok->surface_scrim, tok->is_dark ? 0.35f : 0.14f));
    ig_paint_round_rect(p, r, ig_radii_all(8.0f), bg, selected ? 2.0f : 1.0f, brd, 0.14f);
    ig_paint_rect(p, (ig_rect_t){ r.x + 1.0f, r.y + 8.0f, 3.0f, r.h - 16.0f }, accent);
    ig_paint_text(p, title, (ig_vec2_t){ r.x + 12.0f, r.y + 12.0f }, IG_ALIGN_START, IG_TYPE_SMALL, IG_FONT_WEIGHT_SEMIBOLD, tok->fg_primary);
    if (sub && sub[0]) {
        ig_paint_text(p, sub, (ig_vec2_t){ r.x + 12.0f, r.y + 30.0f }, IG_ALIGN_START, IG_TYPE_SMALL, IG_FONT_WEIGHT_REGULAR, tok->fg_secondary);
    }
    ig_paint_hit_rect(p, hit_id, r, IG_CURSOR_POINTER, tip);
}

static void ex_mc_schematic_paint(ig_ctx_t *ctx, ig_painter_t *p, ig_rect_t rect, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app || rect.w <= 8.0f || rect.h <= 8.0f) return;
    const ig_theme_t  *th  = ig_ctx_theme(ctx);
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    if (!th || !tok) return;
    site_app_t *app = rt->app;
    ig_rgba_t c_cyan = ex_col_cyan(th);
    int32_t sel_kind = ig_sig_get_i32(ctx, app->ex_mc_sel_kind);
    int32_t sel_app  = ig_sig_get_i32(ctx, app->ex_mc_selected);
    int32_t hw_idx   = ig_sig_get_i32(ctx, app->ex_mc_sel_hw_idx);

    ig_paint_save(p);
    ig_paint_apply_viewport(p, &rt->schematic_vp);

    /* Infinite world-space coordinate grid filling 100% of visible canvas at any pan/zoom */
    ig_vec2_t w_tl = ig_viewport_screen_to_world(&rt->schematic_vp, (ig_vec2_t){ 0.0f, 0.0f });
    ig_vec2_t w_br = ig_viewport_screen_to_world(&rt->schematic_vp, (ig_vec2_t){ rect.w, rect.h });
    float min_x = w_tl.x < w_br.x ? w_tl.x : w_br.x;
    float max_x = w_tl.x > w_br.x ? w_tl.x : w_br.x;
    float min_y = w_tl.y < w_br.y ? w_tl.y : w_br.y;
    float max_y = w_tl.y > w_br.y ? w_tl.y : w_br.y;
    float gstep = 40.0f;
    while ((max_x - min_x) / gstep > 96.0f || (max_y - min_y) / gstep > 96.0f) gstep *= 2.0f;
    float gx0 = floorf(min_x / gstep) * gstep;
    float gy0 = floorf(min_y / gstep) * gstep;
    ig_rgba_t grid_c = ig_rgba_a(tok->border_subtle, 0.45f);
    uint32_t gcnt = 0u;
    for (float gx = gx0; gx <= max_x + gstep && gcnt < 128u; gx += gstep, gcnt++) {
        ig_paint_line(p, (ig_vec2_t){ gx, min_y }, (ig_vec2_t){ gx, max_y }, 1.0f, grid_c);
    }
    gcnt = 0u;
    for (float gy = gy0; gy <= max_y + gstep && gcnt < 128u; gy += gstep, gcnt++) {
        ig_paint_line(p, (ig_vec2_t){ min_x, gy }, (ig_vec2_t){ max_x, gy }, 1.0f, grid_c);
    }

    const ig_rect_t r_cpu[2] = { { 16.0f, 84.0f, 146.0f, 56.0f }, { 16.0f, 224.0f, 146.0f, 56.0f } };
    const ig_rect_t r_gpu[2] = { { 486.0f, 84.0f, 156.0f, 56.0f }, { 486.0f, 224.0f, 156.0f, 56.0f } };
    const ig_rect_t r_mon[2] = { { 696.0f, 84.0f, 148.0f, 56.0f }, { 696.0f, 224.0f, 148.0f, 56.0f } };

    bool any_bypass = false, any_xext = false, any_xint = false;
    for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
        float ay = 26.0f + (float)i * 74.0f;
        ig_rect_t ra = { 216.0f, ay, 214.0f, 56.0f };
        bool on_dgpu = (app->ex_mc_app_gpu[i] == 0);
        bool bypass  = ex_mc_app_is_direct_bypass(rt, app, ctx, i);
        bool cross   = ex_mc_app_is_cross_gpu(app, i);
        if (bypass) any_bypass = true;
        if (k_mc_apps[i].on_ext_mon && !on_dgpu) any_xext = true;
        if (!k_mc_apps[i].on_ext_mon && on_dgpu) any_xint = true;

        int32_t ccd = app->ex_mc_app_ccd[i];
        if (ccd == 0 || ccd == 1) {
            ex_mc_paint_cable(p, r_cpu[ccd].x + r_cpu[ccd].w, r_cpu[ccd].y + 28.0f,
                              ra.x, ra.y + 28.0f, ig_rgba_a(th->purple, 0.85f), 2.0f, 3.0f, false, false, 0u, NULL);
        }
        ig_rgba_t gc = bypass ? th->crimson : (cross ? th->amber : (on_dgpu ? th->green : c_cyan));
        int32_t gi = on_dgpu ? 0 : 1;
        ex_mc_paint_cable(p, ra.x + ra.w, ra.y + 28.0f, r_gpu[gi].x, r_gpu[gi].y + 28.0f,
                          ig_rgba_a(gc, 0.90f), bypass ? 2.6f : 2.0f, 3.0f, cross, bypass, 0u, NULL);

        char asub[64], atip[128];
        snprintf(asub, sizeof(asub), "%s \xC2\xB7 %s", k_mc_apps[i].mem_str, on_dgpu ? "RTX 5060" : "Radeon 610M");
        snprintf(atip, sizeof(atip), "Inspect %s (%s)", k_mc_apps[i].name, bypass ? "Direct Bypass" : (cross ? "Cross-GPU" : "Native"));
        ex_mc_schematic_draw_node(p, tok, ra, gc, (sel_kind == 0 && sel_app == (int32_t)i),
                                  k_mc_apps[i].name, asub, EX_SCHEM_HIT_APP_0 + i, atip);
    }

    ex_mc_paint_cable(p, r_gpu[0].x + r_gpu[0].w, r_gpu[0].y + 28.0f, r_mon[0].x, r_mon[0].y + 28.0f,
                      any_bypass ? th->crimson : th->green, 2.6f, 3.2f, false, any_bypass, 0u, NULL);
    ex_mc_paint_cable(p, r_gpu[1].x + r_gpu[1].w, r_gpu[1].y + 28.0f, r_mon[1].x, r_mon[1].y + 28.0f,
                      c_cyan, 2.2f, 3.0f, false, false, 0u, NULL);
    if (any_xext) {
        ex_mc_paint_cable(p, r_gpu[1].x + r_gpu[1].w, r_gpu[1].y + 18.0f, r_mon[0].x, r_mon[0].y + 38.0f,
                          th->amber, 2.0f, 2.6f, true, false, 0u, NULL);
    }
    if (any_xint) {
        ex_mc_paint_cable(p, r_gpu[0].x + r_gpu[0].w, r_gpu[0].y + 38.0f, r_mon[1].x, r_mon[1].y + 18.0f,
                          th->amber, 2.0f, 2.6f, true, false, 0u, NULL);
    }

    ex_mc_schematic_draw_node(p, tok, r_cpu[0], th->purple, (sel_kind == 1 && hw_idx == 0), "Core Group 1", ig_sig_get_str(ctx, app->ex_mc_ccd1_pct), EX_SCHEM_HIT_CPU_0, "Inspect CCD 0 (Cores 0-7 / 16-23)");
    ex_mc_schematic_draw_node(p, tok, r_cpu[1], th->purple, (sel_kind == 1 && hw_idx == 1), "Core Group 2", ig_sig_get_str(ctx, app->ex_mc_ccd2_pct), EX_SCHEM_HIT_CPU_1, "Inspect CCD 1 (Cores 8-15 / 24-31)");
    ex_mc_schematic_draw_node(p, tok, r_gpu[0], th->green,  (sel_kind == 3 && hw_idx == 0), "RTX 5060",     ig_sig_get_str(ctx, app->ex_mc_rtx_vram), EX_SCHEM_HIT_GPU_0, "Inspect RTX 5060 Gaming GPU");
    ex_mc_schematic_draw_node(p, tok, r_gpu[1], c_cyan,     (sel_kind == 3 && hw_idx == 1), "Radeon 610M",  ig_sig_get_str(ctx, app->ex_mc_apu_vram), EX_SCHEM_HIT_GPU_1, "Inspect Radeon 610M Integrated GPU");
    ex_mc_schematic_draw_node(p, tok, r_mon[0], any_bypass ? th->crimson : th->green, (sel_kind == 4 && hw_idx == 0), "DISP-EXT-1", any_bypass ? "144 Hz Direct" : "144 Hz Comp", EX_SCHEM_HIT_MON_0, "Inspect DISP-EXT-1 External Monitor");
    ex_mc_schematic_draw_node(p, tok, r_mon[1], c_cyan,     (sel_kind == 4 && hw_idx == 1), "DISP-INT-1", "165 Hz Panel", EX_SCHEM_HIT_MON_1, "Inspect DISP-INT-1 Internal Display");
    ig_paint_restore(p);
}

static void ex_mc_schematic_on_hit(ig_ctx_t *ctx, uint64_t hit_id, ig_ev_t *ev, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !ev || ev->type != IG_EV_CLICK) return;
    if (hit_id == EX_SCHEM_HIT_CPU_0) ex_mc_select_entity(ctx, rt, 1, 0);
    else if (hit_id == EX_SCHEM_HIT_CPU_1) ex_mc_select_entity(ctx, rt, 1, 1);
    else if (hit_id >= EX_SCHEM_HIT_APP_0 && hit_id < EX_SCHEM_HIT_APP_0 + EX_MC_APP_COUNT)
        ex_mc_select_entity(ctx, rt, 0, (int32_t)(hit_id - EX_SCHEM_HIT_APP_0));
    else if (hit_id == EX_SCHEM_HIT_GPU_0) ex_mc_select_entity(ctx, rt, 3, 0);
    else if (hit_id == EX_SCHEM_HIT_GPU_1) ex_mc_select_entity(ctx, rt, 3, 1);
    else if (hit_id == EX_SCHEM_HIT_MON_0) ex_mc_select_entity(ctx, rt, 4, 0);
    else if (hit_id == EX_SCHEM_HIT_MON_1) ex_mc_select_entity(ctx, rt, 4, 1);
}

static void ex_mc_schematic_vp_effect(ig_ctx_t *ctx, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt) return;
    (void)ig_sig_get_i32(ctx, rt->schematic_vp_ver);
    ex_mc_schematic_sync_zoom_txt(ctx, rt);
}

static void ex_mc_mount_schematic_stage(ig_ctx_t *ctx, ex_mc_rt_t *rt) {
    rt->schematic_auto_fitted = false;
    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.45f), .w = ig_pct(100.0f), .h = ig_grow(1.0f), .min_h = ig_rem(24.0f) },
        }) {
            IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.45f), .wrap = true, .w = ig_pct(100.0f) }) {
                IG_TEXT("INTERACTIVE PAN & ZOOM SCHEMATIC (Wheel zoom · Drag pan · Click nodes)", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true,
                });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.28f), .align_y = IG_CENTER }) {
                    IG_ICON_BUTTON(&(ig_icon_btn_t){
                        .icon = IG_ICON_MINUS, .shape = IG_BTN_CIRCLE, .size_rem = 1.90f,
                        .variant = IG_BTN_SURFACE, .a11y_label = "Zoom out topology schematic",
                        .tooltip = "Zoom Out", .on_click = ex_mc_schematic_zoom_out, .ud = rt,
                    });
                    IG_TEXT_BIND(rt->schematic_zoom_txt, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
                        .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .fixed_box = true,
                    });
                    IG_ICON_BUTTON(&(ig_icon_btn_t){
                        .icon = IG_ICON_PLUS, .shape = IG_BTN_CIRCLE, .size_rem = 1.90f,
                        .variant = IG_BTN_SURFACE, .a11y_label = "Zoom in topology schematic",
                        .tooltip = "Zoom In", .on_click = ex_mc_schematic_zoom_in, .ud = rt,
                    });
                    IG_BUTTON(&(ig_btn_t){
                        .label = "Fit", .a11y_label = "Fit topology schematic to viewport",
                        .variant = IG_BTN_SURFACE, .on_click = ex_mc_schematic_fit, .ud = rt,
                    });
                }
            }
            rt->schematic_cv = IG_CANVAS_2D(&(ig_canvas_2d_t){
                .w = ig_pct(100.0f), .h = ig_grow(1.0f), .min_h = ig_rem(22.0f),
                .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE, .radius_rem = 0.65f,
                .watch_sig = rt->app->ex_mc_rev,
                .viewport = &rt->schematic_vp,
                .on_paint = ex_mc_schematic_paint, .on_hit = ex_mc_schematic_on_hit, .ud = rt,
                .a11y_label = "Interactive zoomable hardware topology routing schematic",
            });
            ig_node_on_layout(ctx, rt->schematic_cv, ex_mc_schematic_on_layout, rt);
        }
    }
}

#endif /* IGNI_FLAGSHIP_SITE_EX_TOPO_SCHEMATIC_H */
