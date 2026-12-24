#ifndef IGNI_FLAGSHIP_SITE_EX_TOPO_GRAPH_H
#define IGNI_FLAGSHIP_SITE_EX_TOPO_GRAPH_H

static void ex_mc_sync_ribbons(ig_ctx_t *ctx, ex_mc_ws_t *ws) {
    if (!ctx || !ws || !ws->app || !ws->rt || !ws->has_ribbons) return;
    site_app_t *app = ws->app;
    ex_mc_rt_t *rt  = ws->rt;
    const ig_theme_t  *th  = ig_ctx_theme(ctx);
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    if (!th || !tok) return;

    int32_t flt = ig_sig_get_i32(ctx, app->ex_mc_filter);
    ig_rgba_t c_cyan    = ex_col_cyan(th);
    ig_rgba_t c_green   = th->green;
    ig_rgba_t c_crimson = th->crimson;
    ig_rgba_t c_amber   = th->amber;
    ig_rgba_t c_purple  = th->purple;

    int32_t fkind = -1, fidx = -1;
    if (ws->drag_app_idx >= 0) {
        fkind = 0;
        fidx  = ws->drag_app_idx;
    } else if (ws->hover_kind >= 0) {
        fkind = ws->hover_kind;
        fidx  = ws->hover_idx;
    }
    bool spotlight = (fkind >= 0);

    bool any_bypass    = false;
    bool any_cross_ext = false;
    bool any_cross_int = false;
    uint32_t vis_slots[EX_MC_APP_COUNT];
    uint32_t vis_count = 0u;
    for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
        bool vis     = ex_mc_app_visible_in_filter(rt, app, flt, i);
        bool on_dgpu = (app->ex_mc_app_gpu[i] == 0);
        if (ex_mc_app_is_direct_bypass(rt, app, ctx, i)) any_bypass = true;
        if (k_mc_apps[i].on_ext_mon && !on_dgpu)         any_cross_ext = true;
        if (!k_mc_apps[i].on_ext_mon && on_dgpu)         any_cross_int = true;
        if (vis) vis_slots[vis_count++] = i;
    }

    float port_r_hi  = spotlight ? 2.65f : 2.00f;
    float port_r_dim = 1.60f;
    float dim_a      = 0.22f;
    float hi_a       = spotlight ? 1.00f : (th->is_dark ? 0.80f : 0.86f);
    float hi_dot_a   = spotlight ? 1.00f : (th->is_dark ? 0.96f : 0.95f);
    float sw_boost   = spotlight ? 0.85f : 0.0f;

    /* Channel 1: Processor & Memory -> Open Apps */
    if (ig_node_is_alive(ctx, ws->chan_cpu) && ig_node_is_alive(ctx, ws->rib_cpu_hi)) {
        ig_rect_t ch = ig_node_rect(ctx, ws->chan_cpu);
        if (ch.w > 4.0f && ch.h > 4.0f) {
            float x0 = 3.5f;
            float x1 = ch.w - 3.5f;
            float y_ccd1 = ex_mc_card_center_y(ctx, ws->card_ccd1, ch, 0.34f);
            float y_ccd2 = ex_mc_card_center_y(ctx, ws->card_ccd2, ch, 0.56f);
            bool used_ccd1_hi = false, used_ccd2_hi = false;
            bool used_ccd1_dm = false, used_ccd2_dm = false;
            ig_path_t p_dm, p_hi;
            ig_path_init(&p_dm, ig_alloc_default());
            ig_path_init(&p_hi, ig_alloc_default());
            for (uint32_t s = 0u; s < vis_count; s++) {
                uint32_t idx = vis_slots[s];
                int32_t ccd = app->ex_mc_app_ccd[idx];
                if (ccd == 0 || ccd == 1) {
                    float y0 = (ccd == 0) ? y_ccd1 : y_ccd2;
                    float y1 = ex_mc_card_center_y(ctx, ws->app_cards[idx], ch, 0.50f);
                    bool hi = ex_mc_app_is_spotlighted(app, fkind, fidx, idx);
                    ig_path_t *dst = hi ? &p_hi : &p_dm;
                    ex_path_bezier_ribbon(dst, x0, y0, x1, y1);
                    ex_path_port_dot(dst, x1, y1, hi ? port_r_hi : port_r_dim);
                    if (ccd == 0) { if (hi) used_ccd1_hi = true; else used_ccd1_dm = true; }
                    else          { if (hi) used_ccd2_hi = true; else used_ccd2_dm = true; }
                }
            }
            if (used_ccd1_dm) ex_path_port_dot(&p_dm, x0, y_ccd1, port_r_dim);
            if (used_ccd2_dm) ex_path_port_dot(&p_dm, x0, y_ccd2, port_r_dim);
            if (used_ccd1_hi) ex_path_port_dot(&p_hi, x0, y_ccd1, port_r_hi);
            if (used_ccd2_hi) ex_path_port_dot(&p_hi, x0, y_ccd2, port_r_hi);

            ig_node_set_vector(ctx, ws->rib_cpu_dim, p_dm.cmds, p_dm.count,
                                ig_rgba_a(c_purple, dim_a), ig_rgba_a(c_purple, dim_a), 1.50f);
            ig_node_set_vector_viewbox(ctx, ws->rib_cpu_dim, ch.w, ch.h);
            ig_node_set_vector(ctx, ws->rib_cpu_hi, p_hi.cmds, p_hi.count,
                                ig_rgba_a(c_purple, hi_dot_a),
                                ig_rgba_a(c_purple, spotlight ? 1.0f : (th->is_dark ? 0.72f : 0.80f)),
                                1.85f + sw_boost);
            ig_node_set_vector_viewbox(ctx, ws->rib_cpu_hi, ch.w, ch.h);
            ig_path_free(&p_dm);
            ig_path_free(&p_hi);
        }
    }

    /* Channel 2: Open Apps -> Graphics */
    if (ig_node_is_alive(ctx, ws->chan_gpu) && ig_node_is_alive(ctx, ws->rib_gpu_cr_hi)) {
        ig_rect_t ch = ig_node_rect(ctx, ws->chan_gpu);
        if (ch.w > 4.0f && ch.h > 4.0f) {
            float x0 = 3.5f;
            float x1 = ch.w - 3.5f;
            float y_rtx = ex_mc_card_center_y(ctx, ws->card_rtx, ch, 0.36f);
            float y_apu = ex_mc_card_center_y(ctx, ws->card_apu, ch, 0.64f);
            ig_path_t cr_dm, gr_dm, cy_dm, am_dm;
            ig_path_t cr_hi, gr_hi, cy_hi, am_hi;
            ig_path_init(&cr_dm, ig_alloc_default()); ig_path_init(&gr_dm, ig_alloc_default());
            ig_path_init(&cy_dm, ig_alloc_default()); ig_path_init(&am_dm, ig_alloc_default());
            ig_path_init(&cr_hi, ig_alloc_default()); ig_path_init(&gr_hi, ig_alloc_default());
            ig_path_init(&cy_hi, ig_alloc_default()); ig_path_init(&am_hi, ig_alloc_default());
            bool d_rtx_cr = false, d_rtx_gr = false, d_rtx_am = false, d_apu_cy = false, d_apu_am = false;
            bool h_rtx_cr = false, h_rtx_gr = false, h_rtx_am = false, h_apu_cy = false, h_apu_am = false;

            for (uint32_t s = 0u; s < vis_count; s++) {
                uint32_t idx = vis_slots[s];
                float y0 = ex_mc_card_center_y(ctx, ws->app_cards[idx], ch, 0.50f);
                bool on_dgpu = (app->ex_mc_app_gpu[idx] == 0);
                float y1 = on_dgpu ? y_rtx : y_apu;
                bool hi = ex_mc_app_is_spotlighted(app, fkind, fidx, idx);
                float pr = hi ? port_r_hi : port_r_dim;

                if (ex_mc_app_is_direct_bypass(rt, app, ctx, idx)) {
                    ig_path_t *p = hi ? &cr_hi : &cr_dm;
                    ex_path_bezier_ribbon(p, x0, y0, x1, y1);
                    ex_path_port_dot(p, x0, y0, pr);
                    if (hi) h_rtx_cr = true; else d_rtx_cr = true;
                } else if (ex_mc_app_is_cross_gpu(app, idx)) {
                    ig_path_t *p = hi ? &am_hi : &am_dm;
                    ex_path_bezier_ribbon(p, x0, y0, x1, y1);
                    ex_path_port_dot(p, x0, y0, pr);
                    if (on_dgpu) { if (hi) h_rtx_am = true; else d_rtx_am = true; }
                    else         { if (hi) h_apu_am = true; else d_apu_am = true; }
                } else if (on_dgpu) {
                    ig_path_t *p = hi ? &gr_hi : &gr_dm;
                    ex_path_bezier_ribbon(p, x0, y0, x1, y1);
                    ex_path_port_dot(p, x0, y0, pr);
                    if (hi) h_rtx_gr = true; else d_rtx_gr = true;
                } else {
                    ig_path_t *p = hi ? &cy_hi : &cy_dm;
                    ex_path_bezier_ribbon(p, x0, y0, x1, y1);
                    ex_path_port_dot(p, x0, y0, pr);
                    if (hi) h_apu_cy = true; else d_apu_cy = true;
                }
            }
            if (d_rtx_cr) ex_path_port_dot(&cr_dm, x1, y_rtx, port_r_dim);
            if (d_rtx_gr) ex_path_port_dot(&gr_dm, x1, y_rtx, port_r_dim);
            if (d_rtx_am) ex_path_port_dot(&am_dm, x1, y_rtx, port_r_dim);
            if (d_apu_cy) ex_path_port_dot(&cy_dm, x1, y_apu, port_r_dim);
            if (d_apu_am) ex_path_port_dot(&am_dm, x1, y_apu, port_r_dim);
            if (h_rtx_cr) ex_path_port_dot(&cr_hi, x1, y_rtx, port_r_hi);
            if (h_rtx_gr) ex_path_port_dot(&gr_hi, x1, y_rtx, port_r_hi);
            if (h_rtx_am) ex_path_port_dot(&am_hi, x1, y_rtx, port_r_hi);
            if (h_apu_cy) ex_path_port_dot(&cy_hi, x1, y_apu, port_r_hi);
            if (h_apu_am) ex_path_port_dot(&am_hi, x1, y_apu, port_r_hi);

            ig_node_set_vector(ctx, ws->rib_gpu_cr_dim, cr_dm.cmds, cr_dm.count, ig_rgba_a(c_crimson, dim_a), ig_rgba_a(c_crimson, dim_a), 1.55f);
            ig_node_set_vector_viewbox(ctx, ws->rib_gpu_cr_dim, ch.w, ch.h);
            ig_node_set_vector(ctx, ws->rib_gpu_gr_dim, gr_dm.cmds, gr_dm.count, ig_rgba_a(c_green,   dim_a), ig_rgba_a(c_green,   dim_a), 1.50f);
            ig_node_set_vector_viewbox(ctx, ws->rib_gpu_gr_dim, ch.w, ch.h);
            ig_node_set_vector(ctx, ws->rib_gpu_cy_dim, cy_dm.cmds, cy_dm.count, ig_rgba_a(c_cyan,    dim_a), ig_rgba_a(c_cyan,    dim_a), 1.50f);
            ig_node_set_vector_viewbox(ctx, ws->rib_gpu_cy_dim, ch.w, ch.h);
            ig_node_set_vector(ctx, ws->rib_gpu_am_dim, am_dm.cmds, am_dm.count, ig_rgba_a(c_amber,   dim_a), ig_rgba_a(c_amber,   dim_a), 1.50f);
            ig_node_set_vector_viewbox(ctx, ws->rib_gpu_am_dim, ch.w, ch.h);

            ig_node_set_vector(ctx, ws->rib_gpu_cr_hi, cr_hi.cmds, cr_hi.count, ig_rgba_a(c_crimson, hi_dot_a), ig_rgba_a(c_crimson, hi_a), 2.15f + sw_boost);
            ig_node_set_vector_viewbox(ctx, ws->rib_gpu_cr_hi, ch.w, ch.h);
            ig_node_set_vector(ctx, ws->rib_gpu_gr_hi, gr_hi.cmds, gr_hi.count, ig_rgba_a(c_green,   hi_dot_a), ig_rgba_a(c_green,   hi_a), 1.95f + sw_boost);
            ig_node_set_vector_viewbox(ctx, ws->rib_gpu_gr_hi, ch.w, ch.h);
            ig_node_set_vector(ctx, ws->rib_gpu_cy_hi, cy_hi.cmds, cy_hi.count, ig_rgba_a(c_cyan,    hi_dot_a), ig_rgba_a(c_cyan,    hi_a), 1.90f + sw_boost);
            ig_node_set_vector_viewbox(ctx, ws->rib_gpu_cy_hi, ch.w, ch.h);
            ig_node_set_vector(ctx, ws->rib_gpu_am_hi, am_hi.cmds, am_hi.count, ig_rgba_a(c_amber,   hi_dot_a), ig_rgba_a(c_amber,   hi_a), 1.90f + sw_boost);
            ig_node_set_vector_viewbox(ctx, ws->rib_gpu_am_hi, ch.w, ch.h);

            ig_path_free(&cr_dm); ig_path_free(&gr_dm); ig_path_free(&cy_dm); ig_path_free(&am_dm);
            ig_path_free(&cr_hi); ig_path_free(&gr_hi); ig_path_free(&cy_hi); ig_path_free(&am_hi);
        }
    }

    /* Channel 3: Graphics -> Monitors */
    if (ig_node_is_alive(ctx, ws->chan_mon) && ig_node_is_alive(ctx, ws->rib_mon_dgpu_hi)) {
        ig_rect_t ch = ig_node_rect(ctx, ws->chan_mon);
        if (ch.w > 4.0f && ch.h > 4.0f) {
            float x0 = 3.5f;
            float x1 = ch.w - 3.5f;
            float y_rtx = ex_mc_card_center_y(ctx, ws->card_rtx, ch, 0.36f);
            float y_apu = ex_mc_card_center_y(ctx, ws->card_apu, ch, 0.64f);
            float y_ext = ex_mc_card_center_y(ctx, ws->card_ext, ch, 0.36f);
            float y_int = ex_mc_card_center_y(ctx, ws->card_int, ch, 0.64f);

            bool hi_dgpu = !spotlight, hi_apu = !spotlight;
            bool hi_xext = !spotlight, hi_xint = !spotlight;
            if (spotlight) {
                if (fkind == 3) {
                    hi_dgpu = (fidx == 0);
                    hi_apu  = (fidx == 1);
                    hi_xext = (fidx == 1);
                    hi_xint = (fidx == 0);
                } else if (fkind == 4) {
                    hi_dgpu = (fidx == 0);
                    hi_apu  = (fidx == 1);
                    hi_xext = (fidx == 0);
                    hi_xint = (fidx == 1);
                } else if (fkind == 2) {
                    hi_apu  = true;
                    hi_xext = any_cross_ext;
                } else {
                    for (uint32_t s = 0u; s < vis_count; s++) {
                        uint32_t idx = vis_slots[s];
                        if (!ex_mc_app_is_spotlighted(app, fkind, fidx, idx)) continue;
                        bool on_dgpu = (app->ex_mc_app_gpu[idx] == 0);
                        if (k_mc_apps[idx].on_ext_mon) {
                            hi_dgpu = true;
                            if (!on_dgpu) hi_xext = true;
                        } else {
                            hi_apu = true;
                            if (on_dgpu) hi_xint = true;
                        }
                    }
                }
            }

            ig_path_t d_dm, a_dm, x_dm, d_hi, a_hi, x_hi;
            ig_path_init(&d_dm, ig_alloc_default()); ig_path_init(&a_dm, ig_alloc_default()); ig_path_init(&x_dm, ig_alloc_default());
            ig_path_init(&d_hi, ig_alloc_default()); ig_path_init(&a_hi, ig_alloc_default()); ig_path_init(&x_hi, ig_alloc_default());

            {
                ig_path_t *p = hi_dgpu ? &d_hi : &d_dm;
                float pr = hi_dgpu ? port_r_hi : port_r_dim;
                ex_path_bezier_ribbon(p, x0, y_rtx, x1, y_ext);
                ex_path_port_dot(p, x0, y_rtx, pr);
                ex_path_port_dot(p, x1, y_ext, pr);
            }
            {
                ig_path_t *p = hi_apu ? &a_hi : &a_dm;
                float pr = hi_apu ? port_r_hi : port_r_dim;
                ex_path_bezier_ribbon(p, x0, y_apu, x1, y_int);
                ex_path_port_dot(p, x0, y_apu, pr);
                ex_path_port_dot(p, x1, y_int, pr);
            }
            if (any_cross_ext) {
                ig_path_t *p = hi_xext ? &x_hi : &x_dm;
                float pr = (hi_xext ? port_r_hi : port_r_dim) * 0.90f;
                float cy0 = ig_clampf(y_apu - 9.0f, 6.0f, ch.h - 6.0f);
                float cy1 = ig_clampf(y_ext + 10.0f, 6.0f, ch.h - 6.0f);
                ex_path_dashed_bezier(p, x0, cy0, x1, cy1, 14u);
                ex_path_port_dot(p, x0, cy0, pr);
                ex_path_port_dot(p, x1, cy1, pr);
            }
            if (any_cross_int) {
                ig_path_t *p = hi_xint ? &x_hi : &x_dm;
                float pr = (hi_xint ? port_r_hi : port_r_dim) * 0.90f;
                float cy0 = ig_clampf(y_rtx + 9.0f, 6.0f, ch.h - 6.0f);
                float cy1 = ig_clampf(y_int - 10.0f, 6.0f, ch.h - 6.0f);
                ex_path_dashed_bezier(p, x0, cy0, x1, cy1, 14u);
                ex_path_port_dot(p, x0, cy0, pr);
                ex_path_port_dot(p, x1, cy1, pr);
            }

            ig_rgba_t dgpu_col = any_bypass ? c_crimson : c_green;
            float mon_hi_a = spotlight ? 1.00f : 0.86f;
            ig_node_set_vector(ctx, ws->rib_mon_dgpu_dim,  d_dm.cmds, d_dm.count, ig_rgba_a(dgpu_col, dim_a), ig_rgba_a(dgpu_col, dim_a), 1.55f);
            ig_node_set_vector_viewbox(ctx, ws->rib_mon_dgpu_dim, ch.w, ch.h);
            ig_node_set_vector(ctx, ws->rib_mon_apu_dim,   a_dm.cmds, a_dm.count, ig_rgba_a(c_cyan,   dim_a), ig_rgba_a(c_cyan,   dim_a), 1.50f);
            ig_node_set_vector_viewbox(ctx, ws->rib_mon_apu_dim, ch.w, ch.h);
            ig_node_set_vector(ctx, ws->rib_mon_cross_dim, x_dm.cmds, x_dm.count, ig_rgba_a(c_amber,  dim_a), ig_rgba_a(c_amber,  dim_a), 1.45f);
            ig_node_set_vector_viewbox(ctx, ws->rib_mon_cross_dim, ch.w, ch.h);

            ig_node_set_vector(ctx, ws->rib_mon_dgpu_hi,  d_hi.cmds, d_hi.count, ig_rgba_a(dgpu_col, hi_dot_a), ig_rgba_a(dgpu_col, mon_hi_a), 2.25f + sw_boost);
            ig_node_set_vector_viewbox(ctx, ws->rib_mon_dgpu_hi, ch.w, ch.h);
            ig_node_set_vector(ctx, ws->rib_mon_apu_hi,   a_hi.cmds, a_hi.count, ig_rgba_a(c_cyan,   hi_dot_a), ig_rgba_a(c_cyan,   mon_hi_a), 2.05f + sw_boost);
            ig_node_set_vector_viewbox(ctx, ws->rib_mon_apu_hi, ch.w, ch.h);
            ig_node_set_vector(ctx, ws->rib_mon_cross_hi, x_hi.cmds, x_hi.count, ig_rgba_a(c_amber,  hi_dot_a), ig_rgba_a(c_amber,  mon_hi_a), 1.85f + sw_boost);
            ig_node_set_vector_viewbox(ctx, ws->rib_mon_cross_hi, ch.w, ch.h);

            ig_path_free(&d_dm); ig_path_free(&a_dm); ig_path_free(&x_dm);
            ig_path_free(&d_hi); ig_path_free(&a_hi); ig_path_free(&x_hi);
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

    ig_rgba_t c_cyan   = ex_col_cyan(th);
    ig_rgba_t c_green  = th->green;
    ig_rgba_t c_amber  = th->amber;
    ig_rgba_t c_purple = th->purple;

    ig_node_t hw_cards[7] = {
        ws->card_ccd1, ws->card_ccd2, ws->card_ram,
        ws->card_rtx,  ws->card_apu,  ws->card_ext, ws->card_int
    };
    int32_t hw_kinds[7] = { 1, 1, 2, 3, 3, 4, 4 };
    int32_t hw_idxs[7]  = { 0, 1, 0, 0, 1, 0, 1 };
    /* Drop target id: 0=RTX, 1=Radeon, 2=CCD 0, 3=CCD 1, -1=not a drop target */
    int32_t drop_ids[7] = { 2, 3, -1, 0, 1, -1, -1 };
    ig_rgba_t hw_cols[7] = { c_purple, c_purple, c_cyan, c_green, c_cyan, c_green, c_cyan };

    for (int hi = 0; hi < 7; hi++) {
        if (!ig_node_is_alive(ctx, hw_cards[hi])) continue;
        bool hsel = (sel_kind == hw_kinds[hi] && hw_idx == hw_idxs[hi]);
        int32_t did = drop_ids[hi];
        bool is_drop_zone   = dragging && (did >= 0);
        bool is_drop_active = is_drop_zone && (ws->drag_over_target == did);

        ig_style_t st = *ig_node_get_style(ctx, hw_cards[hi]);
        st.bg_kind    = IG_BG_SOLID;
        st.border_tok = IG_TOK_NONE;
        st.elev       = IG_ELEV_1;
        st.inner_rim  = 0.14f;

        if (is_drop_zone) {
            /* Unmistakable glowing cyan (GPU) / amber (CCD) drop-zone highlight — 100% paint-only! */
            ig_rgba_t dcol = (did <= 1) ? c_cyan : c_amber;
            float mix_amt = is_drop_active ? (tok->is_dark ? 0.28f : 0.19f)
                                           : (tok->is_dark ? 0.14f : 0.09f);
            st.bg_tok       = IG_TOK_NONE;
            st.bg_color     = ig_rgba_mix(tok->surface_card, dcol, mix_amt);
            st.border_color = ig_wcag_adapt_fg(dcol, tok->surface_base, th, 4.6f);
            st.border_w     = is_drop_active ? 2.5f : 2.0f;
            st.shadow.enabled = true;
            st.shadow.ox      = 0.0f;
            st.shadow.oy      = 0.0f;
            st.shadow.blur    = is_drop_active ? 16.0f : 8.0f;
            st.shadow.spread  = is_drop_active ? 2.0f  : 0.5f;
            st.shadow.color   = ig_rgba_a(dcol, is_drop_active ? 0.42f : 0.22f);
        } else if (hsel) {
            st.bg_tok         = IG_TOK_NONE;
            st.bg_color       = ig_rgba_mix(tok->surface_card, hw_cols[hi], tok->is_dark ? 0.16f : 0.10f);
            st.border_color   = ig_wcag_adapt_fg(hw_cols[hi], tok->surface_base, th, 4.5f);
            st.border_w       = 2.0f;
            st.shadow.enabled = false;
        } else {
            st.bg_tok         = IG_TOK_SURFACE_CARD;
            st.border_w       = 0.0f;
            st.shadow.enabled = false;
        }
        ig_node_set_style(ctx, hw_cards[hi], &st);
        ig_a11y_set_states(ctx, hw_cards[hi], IG_A11Y_STATE_SELECTED, hsel);
    }

    for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
        if (!ig_node_is_alive(ctx, ws->app_cards[i])) continue;
        bool is_sel     = (sel_kind == 0 && (int32_t)i == sel);
        bool is_dragged = (ws->drag_app_idx == (int32_t)i);
        ig_style_t st = *ig_node_get_style(ctx, ws->app_cards[i]);
        st.opacity      = is_dragged ? 0.52f : 1.0f;
        st.bg_kind      = IG_BG_SOLID;
        st.border_tok   = IG_TOK_NONE;
        st.elev         = IG_ELEV_1;
        st.inner_rim    = 0.14f;
        if (is_sel) {
            st.bg_tok       = IG_TOK_NONE;
            st.bg_color     = ig_rgba_mix(tok->surface_card, tok->accent, tok->is_dark ? 0.14f : 0.08f);
            st.border_color = ig_wcag_adapt_fg(tok->accent, tok->surface_base, th, 4.5f);
            st.border_w     = 2.0f;
        } else {
            st.bg_tok       = IG_TOK_SURFACE_CARD;
            st.border_w     = 0.0f;
        }
        ig_node_set_style(ctx, ws->app_cards[i], &st);
        ig_a11y_set_states(ctx, ws->app_cards[i], IG_A11Y_STATE_SELECTED, is_sel);
    }
}

static int32_t ex_mc_hit_drop_target(const ig_ctx_t *ctx, const ex_mc_ws_t *ws, float x, float y) {
    if (!ctx || !ws) return -1;
    ig_node_t targets[4] = { ws->card_rtx, ws->card_apu, ws->card_ccd1, ws->card_ccd2 };
    for (int i = 0; i < 4; i++) {
        if (!ig_node_is_alive(ctx, targets[i])) continue;
        ig_rect_t r = ig_node_rect(ctx, targets[i]);
        if (r.w > 1.0f && r.h > 1.0f && x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h) {
            return i;
        }
    }
    return -1;
}

static const char *ex_mc_drop_hint_str(int32_t target_id) {
    switch (target_id) {
        case 0:  return "Drop -> RTX 5060";
        case 1:  return "Drop -> Radeon 610M";
        case 2:  return "Drop -> CCD 0 (Group 1)";
        case 3:  return "Drop -> CCD 1 (Group 2)";
        default: return "Drag to GPU or CCD";
    }
}

static void ex_mc_update_drag_pill_pos(ig_ctx_t *ctx, ex_mc_rt_t *rt, float px, float py, int32_t target_id) {
    if (!ctx || !rt || !ig_node_is_alive(ctx, rt->drag_pill) || !ig_node_is_alive(ctx, rt->root_box)) return;
    ig_rect_t rr = ig_node_rect(ctx, rt->root_box);
    ig_rect_t pr = ig_node_rect(ctx, rt->drag_pill);
    float max_x = fmaxf(4.0f, rr.w - pr.w - 4.0f);
    float max_y = fmaxf(4.0f, rr.h - pr.h - 4.0f);
    float tx = ig_clampf((px - rr.x) + 14.0f, 4.0f, max_x);
    float ty = ig_clampf((py - rr.y) - 18.0f, 4.0f, max_y);
    ig_affine2d_t tf = ig_affine_identity();
    tf.tx = tx;
    tf.ty = ty;
    ig_node_set_transform(ctx, rt->drag_pill, tf);
    if (ig_node_is_alive(ctx, rt->drag_pill_hint)) {
        ig_node_set_text_paint_only(ctx, rt->drag_pill_hint, ex_mc_drop_hint_str(target_id));
    }
}

static void ex_mc_apply_app_drop(ig_ctx_t *ctx, ex_mc_ws_t *ws, int32_t app_idx, int32_t target_id) {
    if (!ctx || !ws || !ws->app || !ws->rt) return;
    if (app_idx < 0 || (uint32_t)app_idx >= EX_MC_APP_COUNT) return;
    if (target_id < 0 || target_id > 3) return;
    site_app_t *app = ws->app;
    ex_mc_rt_t *rt  = ws->rt;
    char msg[112];
    if (target_id == 0 || target_id == 1) {
        app->ex_mc_app_gpu[app_idx] = target_id;
        snprintf(msg, sizeof(msg), "Routed %s -> %s",
                 k_mc_apps[app_idx].name, target_id == 0 ? "RTX 5060" : "Radeon 610M");
        ex_mc_recompute_signals(ctx, rt, false);
        ex_mc_push_toast(ctx, app, msg, target_id == 0 ? IG_TONE_SUCCESS : IG_TONE_ACCENT);
    } else {
        int32_t ccd = target_id - 2;
        app->ex_mc_app_ccd[app_idx] = ccd;
        snprintf(msg, sizeof(msg), "Pinned %s -> CCD %d", k_mc_apps[app_idx].name, ccd);
        bool refresh_ccd = (ig_sig_get_i32(ctx, app->ex_mc_sel_kind) == 1);
        ex_mc_recompute_signals(ctx, rt, refresh_ccd);
        ex_mc_push_toast(ctx, app, msg, IG_TONE_ACCENT);
    }
}

static void ex_mc_on_app_drag_start(ig_ev_t *ev, void *ud) {
    ex_mc_app_dnd_ud_t *du = (ex_mc_app_dnd_ud_t *)ud;
    if (!du || !du->ws || !du->ws->rt) return;
    ex_mc_ws_t *ws = du->ws;
    ex_mc_rt_t *rt = ws->rt;
    ws->drag_app_idx     = (int32_t)du->app_idx;
    ws->drag_over_target = ex_mc_hit_drop_target(ev->ctx, ws, ev->x, ev->y);
    if (ig_node_is_alive(ev->ctx, rt->drag_pill_title)) {
        ig_node_set_text_paint_only(ev->ctx, rt->drag_pill_title, k_mc_apps[du->app_idx].name);
    }
    ex_mc_update_drag_pill_pos(ev->ctx, rt, ev->x, ev->y, ws->drag_over_target);
    if (ig_node_is_alive(ev->ctx, rt->drag_pill)) {
        ig_node_set_opacity(ev->ctx, rt->drag_pill, 0.96f);
    }
    ex_mc_sync_card_visuals(ev->ctx, ws);
    ex_mc_sync_ribbons(ev->ctx, ws);
}

static void ex_mc_on_drag_pointer_move(ig_ev_t *ev, void *ud) {
    ex_mc_ws_t *ws = (ex_mc_ws_t *)ud;
    if (!ws || !ws->rt || ws->drag_app_idx < 0) return;
    int32_t over = ex_mc_hit_drop_target(ev->ctx, ws, ev->x, ev->y);
    ex_mc_update_drag_pill_pos(ev->ctx, ws->rt, ev->x, ev->y, over);
    if (over != ws->drag_over_target) {
        ws->drag_over_target = over;
        ex_mc_sync_card_visuals(ev->ctx, ws);
    }
}

static void ex_mc_on_drop_target_over(ig_ev_t *ev, void *ud) {
    ex_mc_drop_ud_t *du = (ex_mc_drop_ud_t *)ud;
    if (!du || !du->ws || ev->drag_type != EX_MC_DRAG_APP_TYPE) return;
    int32_t tid = (du->drop_kind == 1) ? du->target_idx : (2 + du->target_idx);
    if (du->ws->drag_over_target != tid) {
        du->ws->drag_over_target = tid;
        ex_mc_sync_card_visuals(ev->ctx, du->ws);
    }
    ex_mc_update_drag_pill_pos(ev->ctx, du->ws->rt, ev->x, ev->y, tid);
}

static void ex_mc_on_drop_target_drop(ig_ev_t *ev, void *ud) {
    ex_mc_drop_ud_t *du = (ex_mc_drop_ud_t *)ud;
    if (!du || !du->ws || ev->drag_type != EX_MC_DRAG_APP_TYPE) return;
    int32_t app_idx = du->ws->drag_app_idx;
    if (app_idx < 0 && ev->drag_payload) {
        ex_mc_app_dnd_ud_t *src = (ex_mc_app_dnd_ud_t *)ev->drag_payload;
        app_idx = (int32_t)src->app_idx;
    }
    int32_t tid = (du->drop_kind == 1) ? du->target_idx : (2 + du->target_idx);
    ex_mc_apply_app_drop(ev->ctx, du->ws, app_idx, tid);
    ev->drop_accepted = true;
}

static void ex_mc_hide_drag_pill(ig_ctx_t *ctx, ex_mc_rt_t *rt) {
    if (!ctx || !rt || !ig_node_is_alive(ctx, rt->drag_pill)) return;
    ig_node_set_opacity(ctx, rt->drag_pill, 0.0f);
    ig_affine2d_t off = ig_affine_identity();
    off.tx = -9999.0f;
    off.ty = -9999.0f;
    ig_node_set_transform(ctx, rt->drag_pill, off);
}

static void ex_mc_on_app_drag_end(ig_ev_t *ev, void *ud) {
    ex_mc_app_dnd_ud_t *du = (ex_mc_app_dnd_ud_t *)ud;
    if (!du || !du->ws || !du->ws->rt) return;
    ex_mc_ws_t *ws = du->ws;
    ex_mc_rt_t *rt = ws->rt;
    int32_t app_idx = ws->drag_app_idx;
    if (!ev->drop_accepted && app_idx >= 0) {
        int32_t hit = ex_mc_hit_drop_target(ev->ctx, ws, ev->x, ev->y);
        if (hit >= 0) {
            ex_mc_apply_app_drop(ev->ctx, ws, app_idx, hit);
        }
    }
    ws->drag_app_idx     = -1;
    ws->drag_over_target = -1;
    ex_mc_hide_drag_pill(ev->ctx, rt);
    ex_mc_sync_card_visuals(ev->ctx, ws);
    ex_mc_sync_ribbons(ev->ctx, ws);
}

static void ex_mc_on_card_enter(ig_ev_t *ev, void *ud) {
    ex_mc_select_ud_t *su = (ex_mc_select_ud_t *)ud;
    if (!su || !su->rt || !su->rt->active_ws) return;
    ex_mc_ws_t *ws = su->rt->active_ws;
    if (ws->hover_kind != su->kind || ws->hover_idx != su->idx) {
        ws->hover_kind = su->kind;
        ws->hover_idx  = su->idx;
        ex_mc_sync_ribbons(ev->ctx, ws);
    }
}

static void ex_mc_on_card_leave(ig_ev_t *ev, void *ud) {
    ex_mc_select_ud_t *su = (ex_mc_select_ud_t *)ud;
    if (!su || !su->rt || !su->rt->active_ws) return;
    ex_mc_ws_t *ws = su->rt->active_ws;
    if (ws->hover_kind == su->kind && ws->hover_idx == su->idx) {
        ws->hover_kind = -1;
        ws->hover_idx  = -1;
        ex_mc_sync_ribbons(ev->ctx, ws);
    }
}

static void ex_mc_ws_cleanup(void *ud) {
    ex_mc_ws_t *ws = (ex_mc_ws_t *)ud;
    if (!ws || !ws->rt) return;
    if (ws->rt->active_ws == ws) ws->rt->active_ws = NULL;
    if (ws->rt->app && ws->rt->app->ctx) {
        ex_mc_hide_drag_pill(ws->rt->app->ctx, ws->rt);
    }
}

static void ex_mc_on_topo_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node;
    (void)rect;
    ex_mc_ws_t *ws = (ex_mc_ws_t *)ud;
    if (!ctx || !ws) return;
    ex_mc_sync_ribbons(ctx, ws);
}

static void ex_mc_chrome_sync_effect(ig_ctx_t *ctx, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app) return;
    site_app_t *app = rt->app;

    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    bool    db       = ig_sig_get_bool(ctx, app->ex_mc_direct_bypass);
    int32_t mode     = ig_sig_get_i32(ctx, rt->mode_sig);
    bool    insp_on  = ig_sig_get_bool(ctx, rt->drawer_open_sig);

    const ig_theme_t  *th  = ig_ctx_theme(ctx);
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
    int32_t flt      = ig_sig_get_i32(ctx, app->ex_mc_filter);
    (void)ig_sig_get_bool(ctx, app->ex_mc_direct_bypass);
    float f_rtx  = ig_sig_get_f32(ctx, app->ex_mc_rtx_frac);
    float f_apu  = ig_sig_get_f32(ctx, app->ex_mc_apu_frac);
    float f_ccd1 = ig_sig_get_f32(ctx, app->ex_mc_ccd1_frac);
    float f_ccd2 = ig_sig_get_f32(ctx, app->ex_mc_ccd2_frac);
    float f_ram  = ig_sig_get_f32(ctx, rt->ram_frac);

    const ig_theme_t  *th  = ig_ctx_theme(ctx);
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    if (!th || !tok) return;

    ig_rgba_t c_cyan    = ex_col_cyan(th);
    ig_rgba_t c_green   = th->green;
    ig_rgba_t c_crimson = th->crimson;
    ig_rgba_t c_amber   = th->amber;
    ig_rgba_t c_purple  = th->purple;

    /* 1. Progress bars (paint-only!) */
    ex_mc_set_bar_paint(ctx, ws->bar_ccd1, f_ccd1, c_purple);
    ex_mc_set_bar_paint(ctx, ws->bar_ccd2, f_ccd2, c_purple);
    ex_mc_set_bar_paint(ctx, ws->bar_ram,  f_ram,  c_cyan);
    ex_mc_set_bar_paint(ctx, ws->bar_rtx,  f_rtx,  c_green);
    ex_mc_set_bar_paint(ctx, ws->bar_apu,  f_apu,  c_cyan);

    /* 1b. Hardware & App card selection + drag drop-zone styling (paint-only!) */
    ex_mc_sync_card_visuals(ctx, ws);

    /* 2. App cards visibility filter & status/GPU/CCD/flags badges */
    bool any_bypass = false;
    for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
        bool vis     = ex_mc_app_visible_in_filter(rt, app, flt, i);
        bool bypass  = ex_mc_app_is_direct_bypass(rt, app, ctx, i);
        bool cross   = ex_mc_app_is_cross_gpu(app, i);
        bool on_dgpu = (app->ex_mc_app_gpu[i] == 0);
        int32_t ccd  = app->ex_mc_app_ccd[i];

        if (bypass) any_bypass = true;

        if (ig_node_is_alive(ctx, ws->app_cards[i])) {
            ig_layout_in_t li = *ig_node_get_layout(ctx, ws->app_cards[i]);
            ig_display_t want_disp = vis ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE;
            if (li.display != want_disp) {
                li.display = want_disp;
                ig_node_set_layout(ctx, ws->app_cards[i], &li);
            }
        }

        if (bypass) {
            ex_mc_style_tag(ctx, ws->app_tag_status[i], ws->app_tag_status_txt[i],
                            th, tok, c_crimson, "Direct Bypass", true);
        } else if (cross) {
            ex_mc_style_tag(ctx, ws->app_tag_status[i], ws->app_tag_status_txt[i],
                            th, tok, c_amber, "Cross-GPU", true);
        } else {
            ex_mc_style_tag(ctx, ws->app_tag_status[i], ws->app_tag_status_txt[i],
                            th, tok, tok->fg_tertiary, "Native", true);
        }

        ex_mc_style_tag(ctx, ws->app_tag_gpu[i], ws->app_tag_gpu_txt[i],
                        th, tok, on_dgpu ? c_green : c_cyan,
                        on_dgpu ? "RTX 5060" : "Radeon 610M", true);

        ex_mc_style_tag(ctx, ws->app_tag_ccd[i], ws->app_tag_ccd_txt[i],
                        th, tok, ccd < 2 ? c_purple : tok->fg_tertiary,
                        ccd == 0 ? "CCD 0" : (ccd == 1 ? "CCD 1" : "Auto"), true);

        if (ig_node_is_alive(ctx, ws->app_tag_flags[i])) {
            bool gm = rt->app_game_mode[i];
            bool fx = rt->app_post_fx[i];
            bool rm = rt->app_remember_rule[i];
            bool any_flag = gm || fx || rm;
            ig_layout_in_t fli = *ig_node_get_layout(ctx, ws->app_tag_flags[i]);
            ig_display_t wd = any_flag ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE;
            if (fli.display != wd) {
                fli.display = wd;
                ig_node_set_layout(ctx, ws->app_tag_flags[i], &fli);
            }
            if (any_flag) {
                char fb[36] = "";
                size_t fo = 0u;
                if (gm) { fo += (size_t)snprintf(fb + fo, sizeof(fb) - fo, "Game"); }
                if (fx) { fo += (size_t)snprintf(fb + fo, sizeof(fb) - fo, "%sFX", fo ? " \xC2\xB7 " : ""); }
                if (rm) { (void)snprintf(fb + fo, sizeof(fb) - fo, "%sRule", fo ? " \xC2\xB7 " : ""); }
                ex_mc_style_tag(ctx, ws->app_tag_flags[i], ws->app_tag_flags_txt[i],
                                th, tok, gm ? c_crimson : (fx ? tok->accent : c_amber), fb, true);
            }
        }
    }

    /* 3. Monitor Live Scale / VRR / Direct Bypass badges & Right Overview Callouts */
    ex_mc_style_tag(ctx, ws->mon_bypass_pill, ws->mon_bypass_txt,
                    th, tok, any_bypass ? c_crimson : tok->fg_tertiary,
                    any_bypass ? "Direct Bypass" : "Composited", true);
    ex_mc_style_tag(ctx, ws->mon_ext_vrr_pill, ws->mon_ext_vrr_txt,
                    th, tok, rt->mon_vrr[0] ? c_green : tok->fg_tertiary,
                    rt->mon_vrr[0] ? "VRR On" : "VRR Off", true);
    ex_mc_style_tag(ctx, ws->mon_ext_scale_pill, ws->mon_ext_scale_txt,
                    th, tok, c_cyan, ex_mc_scale_str(rt->mon_scale[0]), true);
    ex_mc_style_tag(ctx, ws->mon_int_scale_pill, ws->mon_int_scale_txt,
                    th, tok, c_cyan, ex_mc_scale_str(rt->mon_scale[1]), true);
    ex_mc_style_tag(ctx, ws->mon_int_vrr_pill, ws->mon_int_vrr_txt,
                    th, tok, rt->mon_vrr[1] ? c_green : tok->fg_tertiary,
                    rt->mon_vrr[1] ? "VRR On" : "VRR Off", true);

    if (ig_node_is_alive(ctx, ws->ov_bypass_box)) {
        ig_rgba_t tint = any_bypass ? c_green : c_amber;
        ig_rgba_t bg   = ig_rgba_mix(tok->surface_card, tint, tok->is_dark ? 0.10f : 0.08f);
        ig_style_t st  = *ig_node_get_style(ctx, ws->ov_bypass_box);
        st.bg_kind      = IG_BG_SOLID;
        st.bg_tok       = IG_TOK_NONE;
        st.bg_color     = bg;
        st.border_tok   = IG_TOK_NONE;
        st.border_w     = 0.0f;
        st.elev         = IG_ELEV_1;
        st.inner_rim    = 0.14f;
        ig_node_set_style(ctx, ws->ov_bypass_box, &st);
        if (ig_node_is_alive(ctx, ws->ov_bypass_title)) {
            ig_node_set_fg_color(ctx, ws->ov_bypass_title, ig_wcag_adapt_fg(tint, bg, th, 4.8f));
        }
    }
    if (ig_node_is_alive(ctx, ws->ov_saving_box)) {
        ig_rgba_t bg   = ig_rgba_mix(tok->surface_card, c_cyan, tok->is_dark ? 0.10f : 0.08f);
        ig_style_t st  = *ig_node_get_style(ctx, ws->ov_saving_box);
        st.bg_kind      = IG_BG_SOLID;
        st.bg_tok       = IG_TOK_NONE;
        st.bg_color     = bg;
        st.border_tok   = IG_TOK_NONE;
        st.border_w     = 0.0f;
        st.elev         = IG_ELEV_1;
        st.inner_rim    = 0.14f;
        ig_node_set_style(ctx, ws->ov_saving_box, &st);
        if (ig_node_is_alive(ctx, ws->ov_saving_title)) {
            ig_node_set_fg_color(ctx, ws->ov_saving_title, ig_wcag_adapt_fg(c_cyan, bg, th, 4.8f));
        }
    }
    if (ig_node_is_alive(ctx, ws->sum_bypass_dot)) {
        ig_node_set_bg_color(ctx, ws->sum_bypass_dot, any_bypass ? c_green : c_amber);
    }

    /* 4. Legend indicator dots */
    if (ig_node_is_alive(ctx, ws->leg_dot_bypass)) ig_node_set_bg_color(ctx, ws->leg_dot_bypass, c_crimson);
    if (ig_node_is_alive(ctx, ws->leg_dot_dgpu))   ig_node_set_bg_color(ctx, ws->leg_dot_dgpu,   c_green);
    if (ig_node_is_alive(ctx, ws->leg_dot_apu))    ig_node_set_bg_color(ctx, ws->leg_dot_apu,    c_cyan);
    if (ig_node_is_alive(ctx, ws->leg_dot_cross))  ig_node_set_bg_color(ctx, ws->leg_dot_cross,  c_amber);

    /* 5. Geometry-anchored Bezier Ribbons (Wide & Medium connected 4-column graph) */
    ex_mc_sync_ribbons(ctx, ws);
}

static ig_node_t ex_mc_mount_chrome_pill(ig_ctx_t *ctx, void *cb_ud, ig_icon_t icon,
                                          const char *static_lbl, ig_sig_t lbl_sig,
                                          const char *a11y_label, ig_ev_fn on_click,
                                          ig_node_t *out_txt) {
    ig_node_t btn = ig_build_box(ctx, &(ig_box_t){
        .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.35f),
                    .pad = ig_pad_xy_rem(0.62f, 0.34f), .min_h = ig_rem(2.05f),
                    .max_w = ig_pct(100.0f), .no_shrink = true, .cursor = IG_CURSOR_POINTER },
        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                    .border_w = 0.0f, .radius_rem = 0.50f,
                    .elev = IG_ELEV_1, .inner_rim = 0.14f },
        .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = a11y_label,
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
    ig_a11y_set_states(ctx, btn, IG_A11Y_STATE_FOCUSABLE, true);
    ig_node_on(ctx, btn, IG_EV_CLICK, false, on_click, cb_ud);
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
            }) {
                fill = ig_builder_parent(ctx);
            }
        }
    }
    return fill;
}

static void ex_mc_mount_tag_pill(ig_ctx_t *ctx, const char *init_lbl, bool fixed_box,
                                 ig_node_t *out_box, ig_node_t *out_txt) {
    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_BOX(&(ig_box_t){
            .layout = { .pad = ig_pad_xy_rem(0.42f, 0.14f), .align_y = IG_CENTER,
                        .max_w = ig_pct(100.0f) },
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
    su->rt   = ws->rt;
    su->app  = ws->app;
    su->kind = kind;
    su->idx  = idx;
    ig_a11y_set_states(ctx, card, IG_A11Y_STATE_FOCUSABLE, true);
    ig_node_on(ctx, card, IG_EV_CLICK,         false, ex_mc_on_node_click, su);
    ig_node_on(ctx, card, IG_EV_KEY_DOWN,      false, ex_mc_on_node_key,   su);
    ig_node_on(ctx, card, IG_EV_POINTER_ENTER, false, ex_mc_on_card_enter, su);
    ig_node_on(ctx, card, IG_EV_POINTER_LEAVE, false, ex_mc_on_card_leave, su);
}

static void ex_mc_wire_drop_target(ig_ctx_t *ctx, ex_mc_ws_t *ws, ig_node_t card, int32_t drop_kind, int32_t target_idx) {
    if (ig_node_is_null(card) || !ws) return;
    ex_mc_drop_ud_t *du = (ex_mc_drop_ud_t *)ig_scope_alloc(ctx, sizeof(ex_mc_drop_ud_t));
    if (!du) return;
    du->ws         = ws;
    du->drop_kind  = drop_kind;
    du->target_idx = target_idx;
    ig_node_on(ctx, card, IG_EV_DRAG_OVER, false, ex_mc_on_drop_target_over, du);
    ig_node_on(ctx, card, IG_EV_DROP,      false, ex_mc_on_drop_target_drop, du);
}

static void ex_mc_wire_draggable_app(ig_ctx_t *ctx, ex_mc_ws_t *ws, ig_node_t card, uint32_t app_idx) {
    if (ig_node_is_null(card) || !ws) return;
    ex_mc_app_dnd_ud_t *du = (ex_mc_app_dnd_ud_t *)ig_scope_alloc(ctx, sizeof(ex_mc_app_dnd_ud_t));
    if (!du) return;
    du->ws      = ws;
    du->app_idx = app_idx;
    ig_node_set_draggable(ctx, card, true, EX_MC_DRAG_APP_TYPE, du);
    ig_node_on(ctx, card, IG_EV_DRAG_START, false, ex_mc_on_app_drag_start, du);
    ig_node_on(ctx, card, IG_EV_DRAG_END,   false, ex_mc_on_app_drag_end,   du);
}
#endif /* IGNI_FLAGSHIP_SITE_EX_TOPO_GRAPH_H */
