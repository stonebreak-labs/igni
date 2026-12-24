#ifndef IGNI_FLAGSHIP_SITE_EX_TOPO_MOUNT_H
#define IGNI_FLAGSHIP_SITE_EX_TOPO_MOUNT_H

static ex_mc_ws_t *ex_mc_ws_init(ig_ctx_t *ctx, ex_mc_rt_t *rt) {
    ex_mc_ws_t *ws = (ex_mc_ws_t *)ig_scope_calloc(ctx, 1u, sizeof(ex_mc_ws_t));
    if (!ws) return NULL;
    ws->rt               = rt;
    ws->app              = rt->app;
    ws->hover_kind       = -1;
    ws->hover_idx        = -1;
    ws->drag_app_idx     = -1;
    ws->drag_over_target = -1;
    rt->active_ws        = ws;
    ig_on_cleanup(ctx, ex_mc_ws_cleanup, ws);
    /* Scope-owned capture listener moves floating drag pill smoothly with 0 layout passes! */
    ig_node_t wroot = ig_win_root(ctx, rt->app->win);
    if (!ig_node_is_null(wroot)) {
        ig_node_on(ctx, wroot, IG_EV_POINTER_MOVE, true, ex_mc_on_drag_pointer_move, ws);
    }
    return ws;
}

static void ex_mc_mount_ws_wide(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    site_app_t *app = rt->app;
    ex_mc_ws_t *ws = ex_mc_ws_init(ctx, rt);
    if (!ws) return;

    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .w = ig_pct(100.0f), .h = ig_grow(1.0f),
                        .clip_overflow = true },
        }) {
            /* Left + Center: 4-Column Connected Topology Stage + Bottom Legend */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .align_y = IG_SPACE_BETWEEN,
                            .gap = ig_rem(0.55f), .pad = ig_pad_xy_rem(0.90f, 0.78f),
                            .w = ig_grow(1.0f), .h = ig_pct(100.0f),
                            .scroll_y = true, .auto_gutter = true },
            }) {
                ex_mc_mount_4col_graph(ctx, app, ws, false);
                ex_mc_mount_legend(ctx, ws);
            }

            /* Docked Right Rail: SYSTEM OVERVIEW + Interactive Per-Node Inspector + FRAME SMOOTHNESS */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .w = ig_rem(18.5f), .h = ig_pct(100.0f),
                            .pad = ig_pad_xy_rem(0.85f, 0.78f),
                            .no_shrink = true, .scroll_y = true, .auto_gutter = true },
                .style  = { .bg_tok = IG_TOK_SURFACE_BASE, .border_tok = IG_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f },
            }) {
                ex_mc_mount_overview_and_smooth(ctx, app, ws, true);
            }
        }
    }
    (void)ig_effect_create(ctx, ex_mc_ws_sync_effect, ws);
}

static void ex_mc_mount_ws_medium(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    site_app_t *app = rt->app;
    ex_mc_ws_t *ws = ex_mc_ws_init(ctx, rt);
    if (!ws) return;

    IG_MOUNT(ctx, parent) {
        /* Full-Width 4-Column Connected Bezier Graph + Legend + 1-Line Summary Bar */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .align_y = IG_SPACE_BETWEEN,
                        .gap = ig_rem(0.65f), .pad = ig_pad_xy_rem(0.75f, 0.72f),
                        .w = ig_pct(100.0f), .h = ig_grow(1.0f),
                        .scroll_y = true, .auto_gutter = true },
        }) {
            ex_mc_mount_4col_graph(ctx, app, ws, true);

            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.55f), .w = ig_pct(100.0f), .no_shrink = true },
            }) {
                ex_mc_mount_legend(ctx, ws);

                /* Sleek 1-Line Summary Metrics Bar + Quick Inspector Action */
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                .wrap = true, .gap = ig_rem(0.65f),
                                .pad = ig_pad_xy_rem(0.78f, 0.48f), .w = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.65f,
                                .elev = IG_ELEV_1, .inner_rim = 0.14f },
                }) {
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.50f), .align_y = IG_CENTER, .wrap = true }) {
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_ROW, .gap = ig_rem(0.35f), .align_y = IG_CENTER,
                                        .min_w = ig_px(0.0f), .max_w = ig_pct(100.0f) },
                        }) {
                            IG_BOX(&(ig_box_t){
                                .layout = { .w = ig_rem(0.45f), .h = ig_rem(0.45f), .no_shrink = true },
                                .style  = { .bg_tok = IG_TOK_SUCCESS_FG, .radius_rem = 0.25f },
                            }) { ws->sum_bypass_dot = ig_builder_parent(ctx); }
                            IG_TEXT_BIND(app->ex_mc_bypass_title, &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
                                .overflow = IG_TEXT_ELLIPSIS,
                            });
                        }
                        IG_TEXT("\xC2\xB7", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .non_selectable = true });
                        IG_TEXT_BIND(app->ex_mc_saving_title, &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                            .overflow = IG_TEXT_ELLIPSIS,
                        });
                        IG_TEXT("\xC2\xB7", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .non_selectable = true });
                        IG_TEXT_BIND(app->ex_mc_smooth_stats, &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true,
                            .overflow = IG_TEXT_ELLIPSIS,
                        });
                    }

                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.55f), .align_y = IG_CENTER, .wrap = true }) {
                        IG_TEXT_BIND(app->ex_mc_insp_name, &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
                            .overflow = IG_TEXT_ELLIPSIS,
                        });
                        IG_BUTTON(&(ig_btn_t){
                            .label = "Edit Routing",
                            .a11y_label = "Open Hardware Inspector to edit app routing",
                            .icon = IG_ICON_SLIDERS,
                            .variant = IG_BTN_TINTED,
                            .on_click = ex_mc_on_open_inspector,
                            .ud = rt,
                        });
                    }
                }
            }
        }

        /* Toggleable Frosted Hardware Inspector Drawer (Esc or scrim dismisses) */
        IG_DRAWER(&(ig_drawer_t){
            .title = "Hardware Inspector",
            .open  = rt->drawer_open_sig,
            .width = ig_rem(21.0f),
        }) {
            ex_mc_mount_overview_and_smooth(ctx, app, ws, true);
        }
    }
    (void)ig_effect_create(ctx, ex_mc_ws_sync_effect, ws);
}

static void ex_mc_mount_ws_tablet(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    site_app_t *app = rt->app;
    ex_mc_ws_t *ws = ex_mc_ws_init(ctx, rt);
    if (!ws) return;
    ws->has_ribbons = false;

    IG_MOUNT(ctx, parent) {
        IG_SCROLL(&(ig_scroll_t){
            .scroll_y = true, .fill = true,
            .pad = ig_pad_xy_rem(0.80f, 0.72f),
        }) {
            /* Real Multicast Tablet / Short Layout: side-by-side hardware rows + vertical scroll, legend hidden */
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.90f), .w = ig_pct(100.0f) }) {
                ex_mc_mount_proc_col(ctx, app, ws, false, true);
                ex_mc_mount_apps_col(ctx, app, ws, false);
                ex_mc_mount_gpu_col(ctx, app, ws, false, true);
                ex_mc_mount_monitors_col(ctx, ws, false, true);
            }
        }
        IG_DRAWER(&(ig_drawer_t){
            .title = "Hardware Inspector",
            .open  = rt->drawer_open_sig,
            .width = ig_rem(21.0f),
        }) {
            ex_mc_mount_overview_and_smooth(ctx, app, ws, true);
        }
    }
    (void)ig_effect_create(ctx, ex_mc_ws_sync_effect, ws);
}

static void ex_mc_mount_ws_mobile(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    site_app_t *app = rt->app;
    ex_mc_ws_t *ws = ex_mc_ws_init(ctx, rt);
    if (!ws) return;
    ws->has_ribbons = false;

    IG_MOUNT(ctx, parent) {
        IG_SCROLL(&(ig_scroll_t){
            .scroll_y = true, .fill = true,
            .pad = ig_pad_xy_rem(0.65f, 0.65f),
        }) {
            /* Real Multicast Phone Layout: clean 1-column stack + floating sticky-header Inspector drawer */
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.85f), .w = ig_pct(100.0f) }) {
                ex_mc_mount_proc_col(ctx, app, ws, false, false);
                ex_mc_mount_apps_col(ctx, app, ws, false);
                ex_mc_mount_gpu_col(ctx, app, ws, false, false);
                ex_mc_mount_monitors_col(ctx, ws, false, false);
            }
        }
        IG_DRAWER(&(ig_drawer_t){
            .title = "Hardware Inspector",
            .open  = rt->drawer_open_sig,
            .width = ig_rem(20.0f),
        }) {
            ex_mc_mount_overview_and_smooth(ctx, app, ws, true);
        }
    }
    (void)ig_effect_create(ctx, ex_mc_ws_sync_effect, ws);
}

static int32_t ex_mc_compute_mode(ig_ctx_t *ctx, site_app_t *app, ig_node_t host) {
    float bp_w_rem = ig_node_is_alive(ctx, host)
        ? ig_node_bp_width_rem(ctx, host)
        : ig_win_width_rem(ctx, app->win);
    float win_w = 1280.0f, win_h = 800.0f;
    ig_win_size(ctx, app->win, &win_w, &win_h);
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    float rem_px = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 15.0f;

    float w_rem = bp_w_rem;
    /* Before first layout, reserve ~6.5rem for site navbar + switcher chrome; once laid out, use real workspace rect */
    float h_rem = fmaxf(1.0f, (win_h - 6.5f * rem_px) / rem_px);
    if (ig_node_is_alive(ctx, host)) {
        ig_rect_t hr = ig_node_rect(ctx, host);
        if (hr.w > 1.0f) {
            float host_w_rem = hr.w / rem_px;
            if (host_w_rem < w_rem) w_rem = host_w_rem;
        }
        if (hr.h > 1.0f) {
            h_rem = hr.h / rem_px;
        }
    }

    /* Proven Multicast dual width+height thresholds:
     * 4-column Bezier schematic requires w >= 58rem AND h >= 29rem; docked rail requires w >= 80rem */
    if (w_rem >= 80.0f && h_rem >= 29.0f) return 0; /* Wide Desktop: 4-col Bezier graph + docked rail */
    if (w_rem >= 58.0f && h_rem >= 29.0f) return 1; /* Medium: full-width 4-col Bezier graph + floating drawer */
    if (w_rem >= 34.0f)                   return 2; /* Tablet / Short: vertical scroll + side-by-side hardware cards */
    return 3;                                       /* Phone: 1-column stack + floating drawer */
}

static void ex_mc_sync_mode_now(ig_ctx_t *ctx, ex_mc_rt_t *rt) {
    if (!ctx || !rt || !rt->app) return;
    int32_t want = ex_mc_compute_mode(ctx, rt->app, rt->root_box);
    if (want != ig_sig_get_i32(ctx, rt->mode_sig)) {
        IG_BATCH(ctx) {
            if (want == 0) ig_sig_set_bool(ctx, rt->drawer_open_sig, false);
            ig_sig_set_i32(ctx, rt->mode_sig, want);
        }
    }
}

static void ex_mc_on_root_layout(ig_ctx_t *ctx, ig_node_t node, ig_rect_t rect, void *ud) {
    (void)node;
    (void)rect;
    ex_mc_sync_mode_now(ctx, (ex_mc_rt_t *)ud);
}

static void ex_mc_bp_watch_effect(ig_ctx_t *ctx, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app) return;
    (void)ig_sig_get_i32(ctx, ig_win_size_signal(ctx, rt->app->win));
    (void)ig_sig_get_i32(ctx, ig_win_bp_signal(ctx, rt->app->win));
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    ex_mc_sync_mode_now(ctx, rt);
}

static void ex_mount_multicast(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ex_cleanup_all_timers(app);

    ex_mc_rt_t *rt = (ex_mc_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(ex_mc_rt_t));
    if (!rt) return;
    rt->app             = app;
    rt->drawer_open_sig = ig_sig_bool(ctx, false);

    for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
        rt->app_game_mode[i]     = k_mc_apps[i].is_game;
        rt->app_post_fx[i]       = (i == 0u || i == 1u);
        rt->app_remember_rule[i] = (i == 0u || i == 1u);
    }
    rt->app_game_mode_sig = ig_sig_bool(ctx, rt->app_game_mode[0]);
    rt->app_post_fx_sig   = ig_sig_bool(ctx, rt->app_post_fx[0]);
    rt->app_remember_sig  = ig_sig_bool(ctx, rt->app_remember_rule[0]);

    rt->gpu_policy_sig = ig_sig_i32(ctx, 0);
    rt->mem_saver_sig  = ig_sig_f32(ctx, 75.0f);
    rt->chart_ver_sig  = ig_sig_i32(ctx, 1);
    rt->mem_saver_txt  = ig_sig_str(ctx, "Limit 75% \xC2\xB7 VRAM 30%");
    rt->mem_warn_lbl   = ig_sig_str(ctx, "Headroom OK");
    rt->mem_warn_tone  = ig_sig_i32(ctx, (int32_t)IG_TONE_SUCCESS);

    rt->mon_scale[0] = 0; rt->mon_vrr[0] = true;
    rt->mon_scale[1] = 1; rt->mon_vrr[1] = false;
    rt->mon_scale_sig = ig_sig_i32(ctx, 0);
    rt->mon_vrr_sig   = ig_sig_bool(ctx, true);

    rt->ram_pct_txt = ig_sig_str(ctx, "37%");
    rt->ram_sub_txt = ig_sig_str(ctx, "11.8 / 32.0 GB DDR5");
    rt->ram_frac    = ig_sig_f32(ctx, 0.37f);

    rt->insp_last_kind = -1;
    rt->insp_last_hw   = -1;
    rt->insp_slot_sig  = ig_sig_i32(ctx, 0);

    ex_mc_recompute_signals(ctx, rt, true);

    int32_t init_mode = ex_mc_compute_mode(ctx, app, parent);
    rt->mode_sig = ig_sig_i32(ctx, init_mode);

    IG_MOUNT(ctx, parent) {
        /* Full-Bleed Multicast Root Shell (portal root contains Inspector drawer & Drag Pill strictly inside Topology!) */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .fill = true, .w = ig_pct(100.0f), .h = ig_grow(1.0f),
                        .clip_overflow = true, .portal_root = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Hardware Topology Control Center",
        }) {
            rt->root_box = ig_builder_parent(ctx);
            ig_node_set_portal_root(ctx, rt->root_box, true);

            /* ── Compact Top Chrome Bar ── */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                            .wrap = true, .gap = ig_rem(0.45f),
                            .pad = ig_pad_xy_rem(0.75f, 0.42f),
                            .w = ig_pct(100.0f), .no_shrink = true },
                .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                            .border_w = 0.0f, .elev = IG_ELEV_1, .inner_rim = 0.14f },
                .role   = IG_A11Y_ROLE_TOOLBAR, .a11y_label = "Hardware topology scanout controls",
            }) {
                /* Left: Emblem + HARDWARE TOPOLOGY + responsive hardware telemetry */
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.55f), .align_y = IG_CENTER }) {
                    IG_BOX(&(ig_box_t){
                        .layout = { .w = ig_rem(1.85f), .h = ig_rem(1.85f),
                                    .align_x = IG_CENTER, .align_y = IG_CENTER, .no_shrink = true,
                                    .show_from_bp = IG_FROM_BP(IG_BP_SM) },
                        .style  = { .bg_tok = IG_TOK_SURFACE_TINTED, .border_tok = IG_TOK_NONE,
                                    .border_w = 0.0f, .radius_rem = 0.50f, .inner_rim = 0.14f },
                    }) {
                        IG_ICON(IG_ICON_LAYERS, &(ig_icon_spec_t){ .size_rem = 0.95f, .fg_tok = IG_TOK_ACCENT_FG });
                    }
                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.06f) }) {
                        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.40f), .align_y = IG_CENTER, .wrap = true }) {
                            ig_node_t h1 = IG_TEXT("HARDWARE TOPOLOGY", &(ig_text_t){
                                .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                            });
                            ig_a11y_set_role(ctx, h1, IG_A11Y_ROLE_HEADING);
                            ig_a11y_set_heading_level(ctx, h1, 1u);
                            IG_BADGE(&(ig_badge_t){
                                .text = "Live Graph", .tone = IG_TONE_ACCENT,
                                .show_from_bp = IG_FROM_BP(IG_BP_MD),
                            });
                        }
                        IG_TEXT("AMD Ryzen 9 8940HX \xC2\xB7 32 threads \xC2\xB7 32 GB DDR5 \xC2\xB7 Drag apps to GPU or CCD", &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true, .wrap = true,
                            .show_from_bp = IG_FROM_BP(IG_BP_LG),
                        });
                    }
                }

                /* Right: Hardware Scanout Toggle, Medium-Mode Inspector Drawer Toggle & Reset */
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.40f), .wrap = true, .align_y = IG_CENTER }) {
                    rt->pill_bypass = ex_mc_mount_chrome_pill(ctx, rt, IG_ICON_ZAP, NULL,
                                                              app->ex_mc_bypass_pill,
                                                              "Toggle Direct Bypass scanout mode",
                                                              ex_mc_on_toggle_bypass, &rt->pill_bypass_txt);
                    rt->pill_inspector = ex_mc_mount_chrome_pill(ctx, rt, IG_ICON_INFO, "Inspector", IG_SIG_NULL,
                                                                 "Toggle Hardware Inspector drawer",
                                                                 ex_mc_on_toggle_inspector, &rt->pill_inspector_txt);
                    rt->pill_reset  = ex_mc_mount_chrome_pill(ctx, rt, IG_ICON_SLIDERS, "Reset Routing", IG_SIG_NULL,
                                                              "Reset all GPU and CPU topology assignments",
                                                              ex_mc_on_reset_topology, &rt->pill_reset_txt);
                }
            }

            /* ── Live Responsive Main Workspace (re-mounts cleanly on OS resize & Workbench XS/SM/MD/LG toggles!) ── */
            IG_SWITCH(rt->mode_sig) {
                IG_MATCH(0, ex_mc_mount_ws_wide,   rt);
                IG_MATCH(1, ex_mc_mount_ws_medium, rt);
                IG_MATCH(2, ex_mc_mount_ws_tablet, rt);
                IG_MATCH(3, ex_mc_mount_ws_mobile, rt);
            }

            /* ── Zero-Layout Floating Drag Pill (z_index = 900, IG_PE_NONE, transform + opacity only!) ── */
            {
                ig_node_t pill = ig_node_create(ctx, IG_NODE_BOX);
                ig_node_append(ctx, rt->root_box, pill);
                ig_layout_in_t pli = ig_layout_in_default();
                pli.pos           = IG_POS_ABSOLUTE;
                pli.inset_x       = ig_px(0.0f);
                pli.inset_y       = ig_px(0.0f);
                pli.dir           = IG_DIR_ROW;
                pli.align_items   = IG_CENTER;
                pli.gap_x         = ig_rem(0.45f);
                pli.pad           = ig_pad_xy_rem(0.75f, 0.42f);
                pli.width         = ig_rem(14.8f);
                pli.max_w         = ig_pct(90.0f);
                pli.clip_overflow = true;
                ig_node_set_layout(ctx, pill, &pli);

                ig_style_t pst = ig_style_default();
                pst.bg_kind        = IG_BG_SOLID;
                pst.bg_tok         = IG_TOK_SURFACE_ELEVATED;
                pst.border_tok     = IG_TOK_ACCENT;
                pst.border_w       = 1.5f;
                pst.radius         = ig_radii_all(8.0f);
                pst.elev           = IG_ELEV_3;
                pst.opacity        = 0.0f;
                pst.z_index        = 900;
                pst.pointer_events = IG_PE_NONE;
                pst.has_transform  = true;
                pst.transform      = ig_affine_identity();
                pst.transform.tx   = -9999.0f;
                pst.transform.ty   = -9999.0f;
                ig_node_set_style(ctx, pill, &pst);
                rt->drag_pill = pill;

                IG_INTO(pill) {
                    ig_node_t pic = IG_ICON(IG_ICON_LAYERS, &(ig_icon_spec_t){ .size_rem = 0.90f, .fg_tok = IG_TOK_ACCENT_FG });
                    ig_node_set_pointer_events(ctx, pic, IG_PE_NONE);
                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.05f), .w = ig_grow(1.0f) }) {
                        ig_node_set_pointer_events(ctx, ig_builder_parent(ctx), IG_PE_NONE);
                        rt->drag_pill_title = IG_TEXT("Dragging App", &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
                            .overflow = IG_TEXT_ELLIPSIS, .fixed_box = true, .non_selectable = true,
                        });
                        rt->drag_pill_hint = IG_TEXT("Drag to GPU or CCD", &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                            .overflow = IG_TEXT_ELLIPSIS, .fixed_box = true, .non_selectable = true,
                        });
                        ig_node_set_pointer_events(ctx, rt->drag_pill_title, IG_PE_NONE);
                        ig_node_set_pointer_events(ctx, rt->drag_pill_hint,  IG_PE_NONE);
                    }
                }
            }
        }
    }

    ig_node_on_layout(ctx, rt->root_box, ex_mc_on_root_layout, rt);
    (void)ig_effect_create(ctx, ex_mc_bp_watch_effect, rt);
    (void)ig_effect_create(ctx, ex_mc_chrome_sync_effect, rt);
    (void)ig_effect_create(ctx, ex_mc_mem_saver_effect, rt);
}

#endif /* IGNI_FLAGSHIP_SITE_EX_TOPO_MOUNT_H */
