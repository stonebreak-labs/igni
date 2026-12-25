#ifndef IGNI_FLAGSHIP_SITE_EX_TOPO_GRAPH_H
#define IGNI_FLAGSHIP_SITE_EX_TOPO_GRAPH_H

/* ============================================================================================
 * ZERO-ALLOC IG_CANVAS_2D BEZIER RIBBON PAINTERS + CABLE HIT REGIONS + DRAG/DROP SYNC
 * ============================================================================================ */

enum {
    EX_MC_HIT_APP_BASE = 100u, /* 100..104: App cable -> select app */
    EX_MC_HIT_MON_DGPU = 200u, /* RTX 5060 -> DISP-EXT-1 */
    EX_MC_HIT_MON_APU  = 201u, /* Radeon 610M -> DISP-INT-1 */
    EX_MC_HIT_MON_XEXT = 202u, /* PRIME bridge Radeon 610M -> DISP-EXT-1 */
    EX_MC_HIT_MON_XINT = 203u  /* PRIME bridge RTX 5060 -> DISP-INT-1 */
};

static void ex_mc_invalidate_ribbons(ig_ctx_t *ctx, ex_mc_ws_t *ws) {
    if (!ctx || !ws || !ws->has_ribbons) return;
    ig_canvas_invalidate(ctx, ws->chan_cpu_cv);
    ig_canvas_invalidate(ctx, ws->chan_gpu_cv);
    ig_canvas_invalidate(ctx, ws->chan_mon_cv);
}

static void ex_mc_focus_state(const ex_mc_ws_t *ws, int32_t *out_kind, int32_t *out_idx) {
    if (ws->drag_app_idx >= 0) {
        *out_kind = 0; *out_idx = ws->drag_app_idx;
    } else if (ws->hover_kind >= 0) {
        *out_kind = ws->hover_kind; *out_idx = ws->hover_idx;
    } else {
        *out_kind = -1; *out_idx = -1;
    }
}

static void ex_mc_paint_cable(ig_painter_t *p, float x0, float y0, float x1, float y1,
                              ig_rgba_t col, float stroke_w, float dot_r, bool dashed,
                              bool spotlight_halo, uint64_t hit_id, const char *tooltip) {
    float dx = (x1 - x0) * 0.52f;
    ig_vec2_t p0 = { x0, y0 }, c1 = { x0 + dx, y0 }, c2 = { x1 - dx, y1 }, p1 = { x1, y1 };
    if (spotlight_halo) {
        ig_rgba_t halo = ig_rgba_a(col, col.a * 0.24f);
        if (dashed) ig_paint_cubic_bezier_dashed(p, p0, c1, c2, p1, stroke_w + 3.2f, halo, 5.5f, 3.5f, 0.0f);
        else        ig_paint_cubic_bezier(p, p0, c1, c2, p1, stroke_w + 3.2f, halo);
    }
    if (dashed) ig_paint_cubic_bezier_dashed(p, p0, c1, c2, p1, stroke_w, col, 5.0f, 3.2f, 0.0f);
    else        ig_paint_cubic_bezier(p, p0, c1, c2, p1, stroke_w, col);
    ig_paint_circle(p, x0, y0, dot_r, col, 0.0f, ig_rgba(0, 0, 0, 0));
    ig_paint_circle(p, x1, y1, dot_r, col, 0.0f, ig_rgba(0, 0, 0, 0));

    if (hit_id != 0u && tooltip) {
        float my = 0.5f * (y0 + y1);
        float rx = x0 < x1 ? x0 : x1;
        float rw = fabsf(x1 - x0);
        ig_paint_hit_rect(p, hit_id, (ig_rect_t){ rx, my - 8.0f, rw > 6.0f ? rw : 12.0f, 16.0f },
                          IG_CURSOR_POINTER, tooltip);
    }
}

/* Channel 1 IG_CANVAS_2D Painter: Processor CCD -> Open Apps */
static void ex_mc_paint_chan_cpu(ig_ctx_t *ctx, ig_painter_t *p, ig_rect_t rect, void *ud) {
    ex_mc_ws_t *ws = (ex_mc_ws_t *)ud;
    if (!ws || !ws->app || !ws->rt || rect.w <= 4.0f || rect.h <= 4.0f) return;
    const ig_theme_t *th = ig_ctx_theme(ctx);
    if (!th) return;
    int32_t flt = ig_sig_get_i32(ctx, ws->app->ex_mc_filter);
    int32_t fkind = -1, fidx = -1;
    ex_mc_focus_state(ws, &fkind, &fidx);
    bool spot = (fkind >= 0);

    float x0 = 3.5f, x1 = rect.w - 3.5f;
    float y_ccd1 = ex_mc_card_center_y(ctx, ws->card_ccd1, rect, 0.34f);
    float y_ccd2 = ex_mc_card_center_y(ctx, ws->card_ccd2, rect, 0.56f);

    for (int pass = 0; pass < 2; pass++) {
        for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
            if (!ex_mc_app_visible_in_filter(ws->rt, ws->app, flt, i)) continue;
            int32_t ccd = ws->app->ex_mc_app_ccd[i];
            if (ccd != 0 && ccd != 1) continue;
            bool hi = ex_mc_app_is_spotlighted(ws->app, fkind, fidx, i);
            if ((pass == 0 && hi) || (pass == 1 && !hi)) continue;
            float y0 = (ccd == 0) ? y_ccd1 : y_ccd2;
            float y1 = ex_mc_card_center_y(ctx, ws->app_cards[i], rect, 0.50f);
            float alpha = hi ? (spot ? 0.98f : (th->is_dark ? 0.78f : 0.84f)) : 0.22f;
            float sw    = hi ? (spot ? 2.55f : 1.85f) : 1.40f;
            float dr    = hi ? (spot ? 2.65f : 2.00f) : 1.55f;
            char tip[112];
            snprintf(tip, sizeof(tip), "%s \xE2\x86\x92 CCD %d (%.0f%% CPU)",
                     k_mc_apps[i].name, ccd, (double)k_mc_apps[i].cpu_load_pct);
            ex_mc_paint_cable(p, x0, y0, x1, y1, ig_rgba_a(th->purple, alpha),
                              sw, dr, false, hi && spot, EX_MC_HIT_APP_BASE + i, tip);
        }
    }
}

/* Channel 2 IG_CANVAS_2D Painter: Open Apps -> Graphics (Direct Bypass / Native / PRIME Bridge) */
static void ex_mc_paint_chan_gpu(ig_ctx_t *ctx, ig_painter_t *p, ig_rect_t rect, void *ud) {
    ex_mc_ws_t *ws = (ex_mc_ws_t *)ud;
    if (!ws || !ws->app || !ws->rt || rect.w <= 4.0f || rect.h <= 4.0f) return;
    const ig_theme_t *th = ig_ctx_theme(ctx);
    if (!th) return;
    int32_t flt = ig_sig_get_i32(ctx, ws->app->ex_mc_filter);
    int32_t fkind = -1, fidx = -1;
    ex_mc_focus_state(ws, &fkind, &fidx);
    bool spot = (fkind >= 0);

    float x0 = 3.5f, x1 = rect.w - 3.5f;
    float y_rtx = ex_mc_card_center_y(ctx, ws->card_rtx, rect, 0.36f);
    float y_apu = ex_mc_card_center_y(ctx, ws->card_apu, rect, 0.64f);
    ig_rgba_t c_cyan = ex_col_cyan(th);

    for (int pass = 0; pass < 2; pass++) {
        for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
            if (!ex_mc_app_visible_in_filter(ws->rt, ws->app, flt, i)) continue;
            bool hi = ex_mc_app_is_spotlighted(ws->app, fkind, fidx, i);
            if ((pass == 0 && hi) || (pass == 1 && !hi)) continue;
            bool on_dgpu = (ws->app->ex_mc_app_gpu[i] == 0);
            bool bypass  = ex_mc_app_is_direct_bypass(ws->rt, ws->app, ctx, i);
            bool cross   = ex_mc_app_is_cross_gpu(ws->app, i);
            float y0 = ex_mc_card_center_y(ctx, ws->app_cards[i], rect, 0.50f);
            float y1 = on_dgpu ? y_rtx : y_apu;
            ig_rgba_t col = bypass ? th->crimson : (cross ? th->amber : (on_dgpu ? th->green : c_cyan));
            float alpha = hi ? (spot ? 1.00f : (th->is_dark ? 0.82f : 0.88f)) : 0.22f;
            float sw    = hi ? ((bypass ? 2.25f : 1.95f) + (spot ? 0.75f : 0.0f)) : 1.45f;
            float dr    = hi ? (spot ? 2.65f : 2.00f) : 1.55f;
            char tip[128];
            snprintf(tip, sizeof(tip), "%s \xE2\x86\x92 %s (%s)",
                     k_mc_apps[i].name, on_dgpu ? "RTX 5060" : "Radeon 610M",
                     bypass ? "Direct Bypass" : (cross ? "Cross-GPU PRIME" : "Native"));
            ex_mc_paint_cable(p, x0, y0, x1, y1, ig_rgba_a(col, alpha),
                              sw, dr, cross, hi && (spot || bypass), EX_MC_HIT_APP_BASE + i, tip);
        }
    }
}

/* Channel 3 IG_CANVAS_2D Painter: Graphics -> Monitors (Direct Scanout + Dashed PRIME Bridges) */
static void ex_mc_paint_chan_mon(ig_ctx_t *ctx, ig_painter_t *p, ig_rect_t rect, void *ud) {
    ex_mc_ws_t *ws = (ex_mc_ws_t *)ud;
    if (!ws || !ws->app || !ws->rt || rect.w <= 4.0f || rect.h <= 4.0f) return;
    const ig_theme_t *th = ig_ctx_theme(ctx);
    if (!th) return;
    site_app_t *app = ws->app;
    int32_t flt = ig_sig_get_i32(ctx, app->ex_mc_filter);
    int32_t fkind = -1, fidx = -1;
    ex_mc_focus_state(ws, &fkind, &fidx);
    bool spot = (fkind >= 0);

    bool any_bypass = false, any_xext = false, any_xint = false;
    bool hi_dgpu = !spot, hi_apu = !spot, hi_xext = !spot, hi_xint = !spot;
    for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
        bool on_dgpu = (app->ex_mc_app_gpu[i] == 0);
        if (ex_mc_app_is_direct_bypass(ws->rt, app, ctx, i)) any_bypass = true;
        if (k_mc_apps[i].on_ext_mon && !on_dgpu) any_xext = true;
        if (!k_mc_apps[i].on_ext_mon && on_dgpu) any_xint = true;
        if (spot && ex_mc_app_visible_in_filter(ws->rt, app, flt, i) &&
            ex_mc_app_is_spotlighted(app, fkind, fidx, i)) {
            if (k_mc_apps[i].on_ext_mon) { hi_dgpu = true; if (!on_dgpu) hi_xext = true; }
            else                         { hi_apu  = true; if (on_dgpu)  hi_xint = true; }
        }
    }
    if (spot && (fkind == 3 || fkind == 4)) {
        hi_dgpu = (fidx == 0); hi_apu = (fidx == 1);
        hi_xext = (fkind == 3) ? (fidx == 1) : (fidx == 0);
        hi_xint = (fkind == 3) ? (fidx == 0) : (fidx == 1);
    }

    float x0 = 3.5f, x1 = rect.w - 3.5f;
    float y_rtx = ex_mc_card_center_y(ctx, ws->card_rtx, rect, 0.36f);
    float y_apu = ex_mc_card_center_y(ctx, ws->card_apu, rect, 0.64f);
    float y_ext = ex_mc_card_center_y(ctx, ws->card_ext, rect, 0.36f);
    float y_int = ex_mc_card_center_y(ctx, ws->card_int, rect, 0.64f);
    ig_rgba_t dgpu_col = any_bypass ? th->crimson : th->green;
    ig_rgba_t c_cyan   = ex_col_cyan(th);
    float hi_a = spot ? 1.00f : 0.88f;

    ex_mc_paint_cable(p, x0, y_rtx, x1, y_ext, ig_rgba_a(dgpu_col, hi_dgpu ? hi_a : 0.22f),
                      hi_dgpu ? (2.25f + (spot ? 0.75f : 0.0f)) : 1.50f, hi_dgpu ? 2.4f : 1.55f,
                      false, hi_dgpu && (spot || any_bypass), EX_MC_HIT_MON_DGPU,
                      any_bypass ? "RTX 5060 \xE2\x86\x92 DISP-EXT-1 (Zero-Copy Direct Bypass 144 Hz)"
                                 : "RTX 5060 \xE2\x86\x92 DISP-EXT-1 (Composited 144 Hz)");
    ex_mc_paint_cable(p, x0, y_apu, x1, y_int, ig_rgba_a(c_cyan, hi_apu ? hi_a : 0.22f),
                      hi_apu ? (2.05f + (spot ? 0.70f : 0.0f)) : 1.45f, hi_apu ? 2.2f : 1.55f,
                      false, hi_apu && spot, EX_MC_HIT_MON_APU,
                      "Radeon 610M \xE2\x86\x92 DISP-INT-1 (Integrated 165 Hz)");
    if (any_xext) {
        float cy0 = ig_clampf(y_apu - 9.0f, 6.0f, rect.h - 6.0f);
        float cy1 = ig_clampf(y_ext + 10.0f, 6.0f, rect.h - 6.0f);
        ex_mc_paint_cable(p, x0, cy0, x1, cy1, ig_rgba_a(th->amber, hi_xext ? hi_a : 0.22f),
                          hi_xext ? 1.90f : 1.40f, hi_xext ? 2.0f : 1.45f,
                          true, hi_xext && spot, EX_MC_HIT_MON_XEXT,
                          "Cross-GPU PRIME Bridge: Radeon 610M \xE2\x86\x92 DISP-EXT-1");
    }
    if (any_xint) {
        float cy0 = ig_clampf(y_rtx + 9.0f, 6.0f, rect.h - 6.0f);
        float cy1 = ig_clampf(y_int - 10.0f, 6.0f, rect.h - 6.0f);
        ex_mc_paint_cable(p, x0, cy0, x1, cy1, ig_rgba_a(th->amber, hi_xint ? hi_a : 0.22f),
                          hi_xint ? 1.90f : 1.40f, hi_xint ? 2.0f : 1.45f,
                          true, hi_xint && spot, EX_MC_HIT_MON_XINT,
                          "Cross-GPU PRIME Bridge: RTX 5060 \xE2\x86\x92 DISP-INT-1");
    }
}

static void ex_mc_on_cable_hit(ig_ctx_t *ctx, uint64_t hit_id, ig_ev_t *ev, void *ud) {
    ex_mc_ws_t *ws = (ex_mc_ws_t *)ud;
    if (!ws || !ev) return;
    if (ev->type == IG_EV_CLICK) {
        if (hit_id >= EX_MC_HIT_APP_BASE && hit_id < EX_MC_HIT_APP_BASE + EX_MC_APP_COUNT) {
            ex_mc_select_entity(ctx, ws->rt, 0, (int32_t)(hit_id - EX_MC_HIT_APP_BASE));
        } else if (hit_id == EX_MC_HIT_MON_DGPU || hit_id == EX_MC_HIT_MON_XEXT) {
            ex_mc_select_entity(ctx, ws->rt, 4, 0);
        } else if (hit_id == EX_MC_HIT_MON_APU || hit_id == EX_MC_HIT_MON_XINT) {
            ex_mc_select_entity(ctx, ws->rt, 4, 1);
        }
    }
}

/* Paint-only card selection, drop-zone glow, and dragged-source dimming (0 layout passes!) */
static void ex_mc_sync_card_visuals(ig_ctx_t *ctx, ex_mc_ws_t *ws) {
    if (!ctx || !ws || !ws->app) return;
    site_app_t *app = ws->app;
    const ig_theme_t  *th  = ig_ctx_theme(ctx);
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    if (!th || !tok) return;

    int32_t sel      = ig_sig_get_i32(ctx, app->ex_mc_selected);
    int32_t sel_kind = ig_sig_get_i32(ctx, app->ex_mc_sel_kind);
    int32_t hw_idx   = ig_sig_get_i32(ctx, app->ex_mc_sel_hw_idx);
    bool dragging    = (ws->drag_app_idx >= 0);

    ig_rgba_t c_cyan = ex_col_cyan(th);
    ig_node_t hw_cards[7] = { ws->card_ccd1, ws->card_ccd2, ws->card_ram, ws->card_rtx, ws->card_apu, ws->card_ext, ws->card_int };
    int32_t hw_kinds[7]   = { 1, 1, 2, 3, 3, 4, 4 };
    int32_t hw_idxs[7]    = { 0, 1, 0, 0, 1, 0, 1 };
    int32_t drop_ids[7]   = { 2, 3, -1, 0, 1, -1, -1 };
    ig_rgba_t hw_cols[7]  = { th->purple, th->purple, c_cyan, th->green, c_cyan, th->green, c_cyan };

    for (int hi = 0; hi < 7; hi++) {
        if (!ig_node_is_alive(ctx, hw_cards[hi])) continue;
        bool hsel = (sel_kind == hw_kinds[hi] && hw_idx == hw_idxs[hi]);
        int32_t did = drop_ids[hi];
        bool is_drop_zone   = dragging && (did >= 0);
        bool is_drop_active = is_drop_zone && (ws->drag_over_target == did);
        ig_style_t st = *ig_node_get_style(ctx, hw_cards[hi]);
        st.bg_kind = IG_BG_SOLID; st.border_tok = IG_TOK_NONE; st.elev = IG_ELEV_1; st.inner_rim = 0.14f;
        if (is_drop_zone) {
            ig_rgba_t dcol = (did <= 1) ? c_cyan : th->amber;
            float mix_amt  = is_drop_active ? (tok->is_dark ? 0.28f : 0.19f) : (tok->is_dark ? 0.14f : 0.09f);
            st.bg_tok = IG_TOK_NONE; st.bg_color = ig_rgba_mix(tok->surface_card, dcol, mix_amt);
            st.border_color = ig_wcag_adapt_fg(dcol, tok->surface_base, th, 4.6f);
            st.border_w = is_drop_active ? 2.5f : 2.0f;
            st.shadow = (ig_shadow_t){ .enabled = true, .blur = is_drop_active ? 16.0f : 8.0f,
                                       .spread = is_drop_active ? 2.0f : 0.5f,
                                       .color = ig_rgba_a(dcol, is_drop_active ? 0.42f : 0.22f) };
        } else if (hsel) {
            st.bg_tok = IG_TOK_NONE;
            st.bg_color = ig_rgba_mix(tok->surface_card, hw_cols[hi], tok->is_dark ? 0.16f : 0.10f);
            st.border_color = ig_wcag_adapt_fg(hw_cols[hi], tok->surface_base, th, 4.5f);
            st.border_w = 2.0f; st.shadow.enabled = false;
        } else {
            st.bg_tok = IG_TOK_SURFACE_CARD; st.border_w = 0.0f; st.shadow.enabled = false;
        }
        ig_node_set_style(ctx, hw_cards[hi], &st);
        ig_a11y_set_states(ctx, hw_cards[hi], IG_A11Y_STATE_SELECTED, hsel);
    }

    for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
        if (!ig_node_is_alive(ctx, ws->app_cards[i])) continue;
        bool is_sel = (sel_kind == 0 && (int32_t)i == sel);
        ig_style_t st = *ig_node_get_style(ctx, ws->app_cards[i]);
        st.opacity = (ws->drag_app_idx == (int32_t)i) ? 0.52f : 1.0f;
        st.bg_kind = IG_BG_SOLID; st.border_tok = IG_TOK_NONE; st.elev = IG_ELEV_1; st.inner_rim = 0.14f;
        if (is_sel) {
            st.bg_tok = IG_TOK_NONE;
            st.bg_color = ig_rgba_mix(tok->surface_card, tok->accent, tok->is_dark ? 0.14f : 0.08f);
            st.border_color = ig_wcag_adapt_fg(tok->accent, tok->surface_base, th, 4.5f);
            st.border_w = 2.0f;
        } else {
            st.bg_tok = IG_TOK_SURFACE_CARD; st.border_w = 0.0f;
        }
        ig_node_set_style(ctx, ws->app_cards[i], &st);
        ig_a11y_set_states(ctx, ws->app_cards[i], IG_A11Y_STATE_SELECTED, is_sel);
    }
}

/* ---- Drag-and-Drop App -> GPU / CCD Handlers ---- */

static int32_t ex_mc_hit_drop_target(const ig_ctx_t *ctx, const ex_mc_ws_t *ws, float x, float y) {
    if (!ctx || !ws) return -1;
    ig_node_t targets[4] = { ws->card_rtx, ws->card_apu, ws->card_ccd1, ws->card_ccd2 };
    for (int i = 0; i < 4; i++) {
        if (!ig_node_is_alive(ctx, targets[i])) continue;
        ig_rect_t r = ig_node_rect(ctx, targets[i]);
        if (r.w > 1.0f && r.h > 1.0f && x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h) return i;
    }
    return -1;
}

static const char *ex_mc_drop_hint_str(int32_t tid) {
    static const char *const k_h[4] = { "Drop -> RTX 5060", "Drop -> Radeon 610M", "Drop -> CCD 0 (Group 1)", "Drop -> CCD 1 (Group 2)" };
    return (tid >= 0 && tid < 4) ? k_h[tid] : "Drag to GPU or CCD";
}

static void ex_mc_update_drag_pill_pos(ig_ctx_t *ctx, ex_mc_rt_t *rt, float px, float py, int32_t target_id) {
    if (!ctx || !rt || !ig_node_is_alive(ctx, rt->drag_pill) || !ig_node_is_alive(ctx, rt->root_box)) return;
    ig_rect_t rr = ig_node_rect(ctx, rt->root_box), pr = ig_node_rect(ctx, rt->drag_pill);
    ig_affine2d_t tf = ig_affine_identity();
    tf.tx = ig_clampf((px - rr.x) + 14.0f, 4.0f, fmaxf(4.0f, rr.w - pr.w - 4.0f));
    tf.ty = ig_clampf((py - rr.y) - 18.0f, 4.0f, fmaxf(4.0f, rr.h - pr.h - 4.0f));
    ig_node_set_transform(ctx, rt->drag_pill, tf);
    if (ig_node_is_alive(ctx, rt->drag_pill_hint)) {
        ig_node_set_text_paint_only(ctx, rt->drag_pill_hint, ex_mc_drop_hint_str(target_id));
    }
}

static void ex_mc_hide_drag_pill(ig_ctx_t *ctx, ex_mc_rt_t *rt) {
    if (!ctx || !rt || !ig_node_is_alive(ctx, rt->drag_pill)) return;
    ig_node_set_opacity(ctx, rt->drag_pill, 0.0f);
    ig_affine2d_t off = ig_affine_identity();
    off.tx = -9999.0f; off.ty = -9999.0f;
    ig_node_set_transform(ctx, rt->drag_pill, off);
}

static void ex_mc_apply_app_drop(ig_ctx_t *ctx, ex_mc_ws_t *ws, int32_t app_idx, int32_t target_id) {
    if (!ctx || !ws || !ws->app || !ws->rt || app_idx < 0 || (uint32_t)app_idx >= EX_MC_APP_COUNT || target_id < 0 || target_id > 3) return;
    char msg[112];
    if (target_id <= 1) {
        ws->app->ex_mc_app_gpu[app_idx] = target_id;
        snprintf(msg, sizeof(msg), "Routed %s -> %s", k_mc_apps[app_idx].name, target_id == 0 ? "RTX 5060" : "Radeon 610M");
        ex_mc_recompute_signals(ctx, ws->rt, false);
        ex_mc_push_toast(ctx, ws->app, msg, target_id == 0 ? IG_TONE_SUCCESS : IG_TONE_ACCENT);
    } else {
        int32_t ccd = target_id - 2;
        ws->app->ex_mc_app_ccd[app_idx] = ccd;
        snprintf(msg, sizeof(msg), "Pinned %s -> CCD %d", k_mc_apps[app_idx].name, ccd);
        ex_mc_recompute_signals(ctx, ws->rt, ig_sig_get_i32(ctx, ws->app->ex_mc_sel_kind) == 1);
        ex_mc_push_toast(ctx, ws->app, msg, IG_TONE_ACCENT);
    }
}

static void ex_mc_on_app_drag_start(ig_ev_t *ev, void *ud) {
    ex_mc_app_dnd_ud_t *du = (ex_mc_app_dnd_ud_t *)ud;
    if (!du || !du->ws || !du->ws->rt) return;
    ex_mc_ws_t *ws = du->ws;
    ws->drag_app_idx     = (int32_t)du->app_idx;
    ws->drag_over_target = ex_mc_hit_drop_target(ev->ctx, ws, ev->x, ev->y);
    if (ig_node_is_alive(ev->ctx, ws->rt->drag_pill_title)) {
        ig_node_set_text_paint_only(ev->ctx, ws->rt->drag_pill_title, k_mc_apps[du->app_idx].name);
    }
    ex_mc_update_drag_pill_pos(ev->ctx, ws->rt, ev->x, ev->y, ws->drag_over_target);
    if (ig_node_is_alive(ev->ctx, ws->rt->drag_pill)) ig_node_set_opacity(ev->ctx, ws->rt->drag_pill, 0.96f);
    ex_mc_sync_card_visuals(ev->ctx, ws);
    ex_mc_invalidate_ribbons(ev->ctx, ws);
}

static void ex_mc_on_drag_pointer_move(ig_ev_t *ev, void *ud) {
    ex_mc_ws_t *ws = (ex_mc_ws_t *)ud;
    if (!ws || !ws->rt || ws->drag_app_idx < 0) return;
    int32_t over = ex_mc_hit_drop_target(ev->ctx, ws, ev->x, ev->y);
    ex_mc_update_drag_pill_pos(ev->ctx, ws->rt, ev->x, ev->y, over);
    if (over != ws->drag_over_target) { ws->drag_over_target = over; ex_mc_sync_card_visuals(ev->ctx, ws); }
}

static void ex_mc_on_drop_target_over(ig_ev_t *ev, void *ud) {
    ex_mc_drop_ud_t *du = (ex_mc_drop_ud_t *)ud;
    if (!du || !du->ws || ev->drag_type != EX_MC_DRAG_APP_TYPE) return;
    int32_t tid = (du->drop_kind == 1) ? du->target_idx : (2 + du->target_idx);
    if (du->ws->drag_over_target != tid) { du->ws->drag_over_target = tid; ex_mc_sync_card_visuals(ev->ctx, du->ws); }
    ex_mc_update_drag_pill_pos(ev->ctx, du->ws->rt, ev->x, ev->y, tid);
}

static void ex_mc_on_drop_target_drop(ig_ev_t *ev, void *ud) {
    ex_mc_drop_ud_t *du = (ex_mc_drop_ud_t *)ud;
    if (!du || !du->ws || ev->drag_type != EX_MC_DRAG_APP_TYPE) return;
    int32_t app_idx = du->ws->drag_app_idx;
    if (app_idx < 0 && ev->drag_payload) app_idx = (int32_t)((ex_mc_app_dnd_ud_t *)ev->drag_payload)->app_idx;
    ex_mc_apply_app_drop(ev->ctx, du->ws, app_idx, (du->drop_kind == 1) ? du->target_idx : (2 + du->target_idx));
    ev->drop_accepted = true;
}

static void ex_mc_on_app_drag_end(ig_ev_t *ev, void *ud) {
    ex_mc_app_dnd_ud_t *du = (ex_mc_app_dnd_ud_t *)ud;
    if (!du || !du->ws || !du->ws->rt) return;
    ex_mc_ws_t *ws = du->ws;
    if (!ev->drop_accepted && ws->drag_app_idx >= 0) {
        int32_t hit = ex_mc_hit_drop_target(ev->ctx, ws, ev->x, ev->y);
        if (hit >= 0) ex_mc_apply_app_drop(ev->ctx, ws, ws->drag_app_idx, hit);
    }
    ws->drag_app_idx = -1; ws->drag_over_target = -1;
    ex_mc_hide_drag_pill(ev->ctx, ws->rt);
    ex_mc_sync_card_visuals(ev->ctx, ws);
    ex_mc_invalidate_ribbons(ev->ctx, ws);
}

static void ex_mc_on_card_enter(ig_ev_t *ev, void *ud) {
    ex_mc_select_ud_t *su = (ex_mc_select_ud_t *)ud;
    if (!su || !su->rt || !su->rt->active_ws) return;
    ex_mc_ws_t *ws = su->rt->active_ws;
    if (ws->hover_kind != su->kind || ws->hover_idx != su->idx) {
        ws->hover_kind = su->kind; ws->hover_idx = su->idx;
        ex_mc_invalidate_ribbons(ev->ctx, ws);
    }
}

static void ex_mc_on_card_leave(ig_ev_t *ev, void *ud) {
    ex_mc_select_ud_t *su = (ex_mc_select_ud_t *)ud;
    if (!su || !su->rt || !su->rt->active_ws) return;
    ex_mc_ws_t *ws = su->rt->active_ws;
    if (ws->hover_kind == su->kind && ws->hover_idx == su->idx) {
        ws->hover_kind = -1; ws->hover_idx = -1;
        ex_mc_invalidate_ribbons(ev->ctx, ws);
    }
}

static void ex_mc_ws_cleanup(void *ud) {
    ex_mc_ws_t *ws = (ex_mc_ws_t *)ud;
    if (!ws || !ws->rt) return;
    if (ws->rt->active_ws == ws) ws->rt->active_ws = NULL;
    if (ws->rt->app && ws->rt->app->ctx) ex_mc_hide_drag_pill(ws->rt->app->ctx, ws->rt);
}

static void ex_mc_on_topo_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node; (void)rect;
    ex_mc_invalidate_ribbons(ctx, (ex_mc_ws_t *)ud);
}

static void ex_mc_chrome_sync_effect(ig_ctx_t *ctx, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app) return;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    bool db = ig_sig_get_bool(ctx, rt->app->ex_mc_direct_bypass);
    int32_t mode = ig_sig_get_i32(ctx, rt->mode_sig);
    bool insp_on = ig_sig_get_bool(ctx, rt->drawer_open_sig);
    const ig_theme_t *th = ig_ctx_theme(ctx);
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    if (!th || !tok) return;
    ex_mc_style_chrome_pill(ctx, rt->pill_bypass, rt->pill_bypass_txt, th, tok, th->crimson, db);
    ex_mc_style_chrome_pill(ctx, rt->pill_reset,  rt->pill_reset_txt,  th, tok, tok->fg_secondary, false);
    if (ig_node_is_alive(ctx, rt->pill_inspector)) {
        ig_node_set_display(ctx, rt->pill_inspector, (mode != 0) ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
        ex_mc_style_chrome_pill(ctx, rt->pill_inspector, rt->pill_inspector_txt, th, tok, tok->accent, insp_on);
    }
}

static void ex_mc_ws_sync_effect(ig_ctx_t *ctx, void *ud) {
    ex_mc_ws_t *ws = (ex_mc_ws_t *)ud;
    if (!ws || !ws->app || !ws->rt) return;
    site_app_t *app = ws->app;
    ex_mc_rt_t *rt  = ws->rt;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    (void)ig_sig_get_i32(ctx, app->ex_mc_rev);
    (void)ig_sig_get_i32(ctx, app->ex_mc_selected);
    (void)ig_sig_get_i32(ctx, app->ex_mc_sel_kind);
    (void)ig_sig_get_i32(ctx, app->ex_mc_sel_hw_idx);
    int32_t flt = ig_sig_get_i32(ctx, app->ex_mc_filter);
    (void)ig_sig_get_bool(ctx, app->ex_mc_direct_bypass);

    const ig_theme_t *th = ig_ctx_theme(ctx);
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    if (!th || !tok) return;
    ig_rgba_t c_cyan = ex_col_cyan(th);

    ex_mc_set_bar_paint(ctx, ws->bar_ccd1, ig_sig_get_f32(ctx, app->ex_mc_ccd1_frac), th->purple);
    ex_mc_set_bar_paint(ctx, ws->bar_ccd2, ig_sig_get_f32(ctx, app->ex_mc_ccd2_frac), th->purple);
    ex_mc_set_bar_paint(ctx, ws->bar_ram,  ig_sig_get_f32(ctx, rt->ram_frac),         c_cyan);
    ex_mc_set_bar_paint(ctx, ws->bar_rtx,  ig_sig_get_f32(ctx, app->ex_mc_rtx_frac),  th->green);
    ex_mc_set_bar_paint(ctx, ws->bar_apu,  ig_sig_get_f32(ctx, app->ex_mc_apu_frac),  c_cyan);
    ex_mc_sync_card_visuals(ctx, ws);

    bool any_bypass = false;
    for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
        bool vis = ex_mc_app_visible_in_filter(rt, app, flt, i);
        bool bypass = ex_mc_app_is_direct_bypass(rt, app, ctx, i);
        bool cross = ex_mc_app_is_cross_gpu(app, i);
        bool on_dgpu = (app->ex_mc_app_gpu[i] == 0);
        int32_t ccd = app->ex_mc_app_ccd[i];
        if (bypass) any_bypass = true;
        if (ig_node_is_alive(ctx, ws->app_cards[i])) {
            ig_node_set_display(ctx, ws->app_cards[i], vis ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
        }
        ex_mc_style_tag(ctx, ws->app_tag_status[i], ws->app_tag_status_txt[i], th, tok,
                        bypass ? th->crimson : (cross ? th->amber : tok->fg_tertiary),
                        bypass ? "Direct Bypass" : (cross ? "Cross-GPU" : "Native"), true);
        ex_mc_style_tag(ctx, ws->app_tag_gpu[i], ws->app_tag_gpu_txt[i], th, tok,
                        on_dgpu ? th->green : c_cyan, on_dgpu ? "RTX 5060" : "Radeon 610M", true);
        ex_mc_style_tag(ctx, ws->app_tag_ccd[i], ws->app_tag_ccd_txt[i], th, tok,
                        ccd < 2 ? th->purple : tok->fg_tertiary,
                        ccd == 0 ? "CCD 0" : (ccd == 1 ? "CCD 1" : "Auto"), true);
        if (ig_node_is_alive(ctx, ws->app_tag_flags[i])) {
            bool gm = rt->app_game_mode[i], fx = rt->app_post_fx[i], rm = rt->app_remember_rule[i];
            bool any_flag = gm || fx || rm;
            ig_node_set_display(ctx, ws->app_tag_flags[i], any_flag ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
            if (any_flag) {
                char fb[36] = ""; size_t fo = 0u;
                if (gm) fo += (size_t)snprintf(fb + fo, sizeof(fb) - fo, "Game");
                if (fx) fo += (size_t)snprintf(fb + fo, sizeof(fb) - fo, "%sFX", fo ? " \xC2\xB7 " : "");
                if (rm) (void)snprintf(fb + fo, sizeof(fb) - fo, "%sRule", fo ? " \xC2\xB7 " : "");
                ex_mc_style_tag(ctx, ws->app_tag_flags[i], ws->app_tag_flags_txt[i], th, tok,
                                gm ? th->crimson : (fx ? tok->accent : th->amber), fb, true);
            }
        }
    }

    ex_mc_style_tag(ctx, ws->mon_bypass_pill,    ws->mon_bypass_txt,    th, tok, any_bypass ? th->crimson : tok->fg_tertiary, any_bypass ? "Direct Bypass" : "Composited", true);
    ex_mc_style_tag(ctx, ws->mon_ext_vrr_pill,   ws->mon_ext_vrr_txt,   th, tok, rt->mon_vrr[0] ? th->green : tok->fg_tertiary, rt->mon_vrr[0] ? "VRR On" : "VRR Off", true);
    ex_mc_style_tag(ctx, ws->mon_ext_scale_pill, ws->mon_ext_scale_txt, th, tok, c_cyan, ex_mc_scale_str(rt->mon_scale[0]), true);
    ex_mc_style_tag(ctx, ws->mon_int_scale_pill, ws->mon_int_scale_txt, th, tok, c_cyan, ex_mc_scale_str(rt->mon_scale[1]), true);
    ex_mc_style_tag(ctx, ws->mon_int_vrr_pill,   ws->mon_int_vrr_txt,   th, tok, rt->mon_vrr[1] ? th->green : tok->fg_tertiary, rt->mon_vrr[1] ? "VRR On" : "VRR Off", true);

    if (ig_node_is_alive(ctx, ws->ov_bypass_box)) {
        ig_rgba_t tint = any_bypass ? th->green : th->amber;
        ig_rgba_t bg   = ig_rgba_mix(tok->surface_card, tint, tok->is_dark ? 0.10f : 0.08f);
        ig_style_t st  = *ig_node_get_style(ctx, ws->ov_bypass_box);
        st.bg_kind = IG_BG_SOLID; st.bg_tok = IG_TOK_NONE; st.bg_color = bg;
        st.border_tok = IG_TOK_NONE; st.border_w = 0.0f; st.elev = IG_ELEV_1; st.inner_rim = 0.14f;
        ig_node_set_style(ctx, ws->ov_bypass_box, &st);
        if (ig_node_is_alive(ctx, ws->ov_bypass_title)) ig_node_set_fg_color(ctx, ws->ov_bypass_title, ig_wcag_adapt_fg(tint, bg, th, 4.8f));
    }
    if (ig_node_is_alive(ctx, ws->ov_saving_box)) {
        ig_rgba_t bg  = ig_rgba_mix(tok->surface_card, c_cyan, tok->is_dark ? 0.10f : 0.08f);
        ig_style_t st = *ig_node_get_style(ctx, ws->ov_saving_box);
        st.bg_kind = IG_BG_SOLID; st.bg_tok = IG_TOK_NONE; st.bg_color = bg;
        st.border_tok = IG_TOK_NONE; st.border_w = 0.0f; st.elev = IG_ELEV_1; st.inner_rim = 0.14f;
        ig_node_set_style(ctx, ws->ov_saving_box, &st);
        if (ig_node_is_alive(ctx, ws->ov_saving_title)) ig_node_set_fg_color(ctx, ws->ov_saving_title, ig_wcag_adapt_fg(c_cyan, bg, th, 4.8f));
    }
    if (ig_node_is_alive(ctx, ws->sum_bypass_dot)) ig_node_set_bg_color(ctx, ws->sum_bypass_dot, any_bypass ? th->green : th->amber);
    if (ig_node_is_alive(ctx, ws->leg_dot_bypass)) ig_node_set_bg_color(ctx, ws->leg_dot_bypass, th->crimson);
    if (ig_node_is_alive(ctx, ws->leg_dot_dgpu))   ig_node_set_bg_color(ctx, ws->leg_dot_dgpu,   th->green);
    if (ig_node_is_alive(ctx, ws->leg_dot_apu))    ig_node_set_bg_color(ctx, ws->leg_dot_apu,    c_cyan);
    if (ig_node_is_alive(ctx, ws->leg_dot_cross))  ig_node_set_bg_color(ctx, ws->leg_dot_cross,  th->amber);
    ex_mc_invalidate_ribbons(ctx, ws);
    ig_canvas_invalidate(ctx, rt->schematic_cv);
}

/* ---- Reusable Topology Chrome & Card Wiring Helpers ---- */

static ig_node_t ex_mc_mount_chrome_pill(ig_ctx_t *ctx, void *cb_ud, ig_icon_t icon,
                                         const char *static_lbl, ig_sig_t lbl_sig,
                                         const char *a11y_label, ig_ev_fn on_click,
                                         ig_node_t *out_txt) {
    ig_node_t btn = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.35f),
                    .pad = ig_pad_xy_rem(0.62f, 0.34f), .min_h = ig_rem(2.05f),
                    .max_w = ig_pct(100.0f), .no_shrink = true },
        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.50f, .elev = IG_ELEV_1, .inner_rim = 0.14f },
        .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = a11y_label,
        .interactive = true, .on_click = on_click, .ud = cb_ud,
    });
    IG_MOUNT(ctx, btn) {
        IG_ICON(icon, &(ig_icon_spec_t){ .size_rem = 0.80f, .fg_tok = IG_TOK_FG_SECONDARY });
        if (!ig_sig_is_null(lbl_sig)) {
            *out_txt = IG_TEXT_BIND(lbl_sig, &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
                .overflow = IG_TEXT_ELLIPSIS, .fixed_box = true, .non_selectable = true,
            });
        } else {
            *out_txt = IG_TEXT(static_lbl, &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
                .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
            });
        }
    }
    return btn;
}

static ig_node_t ex_mc_mount_bar(ig_ctx_t *ctx) {
    ig_node_t fill = IG_NODE_NULL;
    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_BOX(&(ig_box_t){
            .layout = { .w = ig_pct(100.0f), .h = ig_rem(0.38f), .clip_overflow = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.22f },
        }) {
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_pct(100.0f), .h = ig_pct(100.0f) },
                .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.18f },
            }) { fill = ig_builder_parent(ctx); }
        }
    }
    return fill;
}

static void ex_mc_mount_tag_pill(ig_ctx_t *ctx, const char *init_lbl, bool fixed_box,
                                 ig_node_t *out_box, ig_node_t *out_txt) {
    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_BOX(&(ig_box_t){
            .layout = { .pad = ig_pad_xy_rem(0.42f, 0.14f), .align_y = IG_CENTER, .max_w = ig_pct(100.0f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.30f },
        }) {
            *out_box = ig_builder_parent(ctx);
            *out_txt = IG_TEXT(init_lbl, &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
                .overflow = IG_TEXT_ELLIPSIS, .fixed_box = fixed_box, .non_selectable = true,
            });
        }
    }
}

static void ex_mc_wire_card(ig_ctx_t *ctx, ex_mc_ws_t *ws, ig_node_t card, int32_t kind, int32_t idx) {
    if (ig_node_is_null(card) || !ws) return;
    ex_mc_select_ud_t *su = (ex_mc_select_ud_t *)ig_scope_alloc(ctx, sizeof(ex_mc_select_ud_t));
    if (!su) return;
    su->rt = ws->rt; su->app = ws->app; su->kind = kind; su->idx = idx;
    ig_node_on(ctx, card, IG_EV_POINTER_ENTER, false, ex_mc_on_card_enter, su);
    ig_node_on(ctx, card, IG_EV_POINTER_LEAVE, false, ex_mc_on_card_leave, su);
}

static void ex_mc_wire_drop_target(ig_ctx_t *ctx, ex_mc_ws_t *ws, ig_node_t card, int32_t drop_kind, int32_t target_idx) {
    if (ig_node_is_null(card) || !ws) return;
    ex_mc_drop_ud_t *du = (ex_mc_drop_ud_t *)ig_scope_alloc(ctx, sizeof(ex_mc_drop_ud_t));
    if (!du) return;
    du->ws = ws; du->drop_kind = drop_kind; du->target_idx = target_idx;
    ig_node_on(ctx, card, IG_EV_DRAG_OVER, false, ex_mc_on_drop_target_over, du);
    ig_node_on(ctx, card, IG_EV_DROP,      false, ex_mc_on_drop_target_drop, du);
}

static void ex_mc_wire_draggable_app(ig_ctx_t *ctx, ex_mc_ws_t *ws, ig_node_t card, uint32_t app_idx) {
    if (ig_node_is_null(card) || !ws) return;
    ex_mc_app_dnd_ud_t *du = (ex_mc_app_dnd_ud_t *)ig_scope_alloc(ctx, sizeof(ex_mc_app_dnd_ud_t));
    if (!du) return;
    du->ws = ws; du->app_idx = app_idx;
    ig_node_set_draggable(ctx, card, true, EX_MC_DRAG_APP_TYPE, du);
    ig_node_on(ctx, card, IG_EV_DRAG_START, false, ex_mc_on_app_drag_start, du);
    ig_node_on(ctx, card, IG_EV_DRAG_END,   false, ex_mc_on_app_drag_end,   du);
}

#endif /* IGNI_FLAGSHIP_SITE_EX_TOPO_GRAPH_H */
