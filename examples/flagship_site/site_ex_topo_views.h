#ifndef IGNI_FLAGSHIP_SITE_EX_TOPO_VIEWS_H
#define IGNI_FLAGSHIP_SITE_EX_TOPO_VIEWS_H

static ex_mc_select_ud_t *ex_mc_make_sel_ud(ig_ctx_t *ctx, ex_mc_ws_t *ws, int32_t kind, int32_t idx) {
    ex_mc_select_ud_t *su = (ex_mc_select_ud_t *)ig_scope_alloc(ctx, sizeof(ex_mc_select_ud_t));
    if (su) { su->rt = ws->rt; su->app = ws->app; su->kind = kind; su->idx = idx; }
    return su;
}

static void ex_mc_mount_proc_cards(ig_ctx_t *ctx, site_app_t *app, ex_mc_ws_t *ws) {
    ex_mc_rt_t *rt = ws->rt;
    MOUNT(ctx, ig_builder_parent(ctx)) {
        BOX(
            .dir = IG_DIR_COL, .gap = rem(0.36f), .pad = pad_xy_rem(0.72f, 0.62f),
                        .w = pct(100.0f), .no_shrink = true,
            .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.65f, .elev = IG_ELEV_1, .inner_rim = 0.14f,
            .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = "Inspect Core Group 1 CPU domain",
            .interactive = true, .on_click = ex_mc_on_node_click, .ud = ex_mc_make_sel_ud(ctx, ws, 1, 0)
        ) {
            ws->card_ccd1 = ig_builder_parent(ctx);
            ROW(.align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = rem(0.30f), .w = pct(100.0f)) {
                TEXT("Core Group 1", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true);
                TEXT_BIND(app->ex_mc_ccd1_pct, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .fixed_box = true, .no_shrink = true, .non_selectable = true);
            }
            ws->bar_ccd1 = ex_mc_mount_bar(ctx);
            TEXT("CCD 0 \xC2\xB7 Cores 0-7 \xC2\xB7 16-23", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true, .non_selectable = true);
        }
        ex_mc_wire_card(ctx, ws, ws->card_ccd1, 1, 0);
        ex_mc_wire_drop_target(ctx, ws, ws->card_ccd1, 2, 0);

        BOX(
            .dir = IG_DIR_COL, .gap = rem(0.36f), .pad = pad_xy_rem(0.72f, 0.62f),
                        .w = pct(100.0f), .no_shrink = true,
            .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.65f, .elev = IG_ELEV_1, .inner_rim = 0.14f,
            .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = "Inspect Core Group 2 CPU domain",
            .interactive = true, .on_click = ex_mc_on_node_click, .ud = ex_mc_make_sel_ud(ctx, ws, 1, 1)
        ) {
            ws->card_ccd2 = ig_builder_parent(ctx);
            ROW(.align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = rem(0.30f), .w = pct(100.0f)) {
                TEXT("Core Group 2", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true);
                TEXT_BIND(app->ex_mc_ccd2_pct, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .fixed_box = true, .no_shrink = true, .non_selectable = true);
            }
            ws->bar_ccd2 = ex_mc_mount_bar(ctx);
            TEXT("CCD 1 \xC2\xB7 Cores 8-15 \xC2\xB7 24-31", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true, .non_selectable = true);
        }
        ex_mc_wire_card(ctx, ws, ws->card_ccd2, 1, 1);
        ex_mc_wire_drop_target(ctx, ws, ws->card_ccd2, 2, 1);

        BOX(
            .dir = IG_DIR_COL, .gap = rem(0.36f), .pad = pad_xy_rem(0.72f, 0.62f),
                        .w = pct(100.0f), .no_shrink = true,
            .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.65f, .elev = IG_ELEV_1, .inner_rim = 0.14f,
            .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = "Inspect System RAM usage",
            .interactive = true, .on_click = ex_mc_on_node_click, .ud = ex_mc_make_sel_ud(ctx, ws, 2, 0)
        ) {
            ws->card_ram = ig_builder_parent(ctx);
            ROW(.align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = rem(0.30f), .w = pct(100.0f)) {
                TEXT("System RAM", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true);
                TEXT_BIND(rt->ram_pct_txt, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .fixed_box = true, .no_shrink = true, .non_selectable = true);
            }
            ws->bar_ram = ex_mc_mount_bar(ctx);
            TEXT_BIND(rt->ram_sub_txt, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true, .wrap = true, .max_lines = 2u, .non_selectable = true);
        }
        ex_mc_wire_card(ctx, ws, ws->card_ram, 2, 0);
    }
}

static void ex_mc_mount_proc_col(ig_ctx_t *ctx, site_app_t *app, ex_mc_ws_t *ws, bool stretch_center, bool horizontal_cards) {
    MOUNT(ctx, ig_builder_parent(ctx)) {
        BOX(
            .dir = IG_DIR_COL, .gap = rem(0.55f), .w = pct(100.0f),
                        .min_h = stretch_center ? pct(100.0f) : ig_auto(),
                        .align_y = stretch_center ? IG_CENTER : IG_START
        ) {
            TEXT("PROCESSOR & MEMORY", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true, .no_shrink = true);
            if (horizontal_cards) {
                GRID(.cols = "repeat(auto-fit, minmax(11.0rem, 1fr))", .gap = rem(0.65f)) {
                    ex_mc_mount_proc_cards(ctx, app, ws);
                }
            } else {
                ex_mc_mount_proc_cards(ctx, app, ws);
            }
        }
    }
}

static void ex_mc_mount_apps_col(ig_ctx_t *ctx, site_app_t *app, ex_mc_ws_t *ws, bool keep_min_h) {
    static const char *const k_filters[3] = { "All", "Games", "Cross-GPU" };
    MOUNT(ctx, ig_builder_parent(ctx)) {
        BOX(
            .dir = IG_DIR_COL, .gap = rem(0.48f), .w = pct(100.0f),
                        .min_h = keep_min_h ? rem(25.5f) : ig_auto()
        ) {
            ROW(.align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .w = pct(100.0f)) {
                TEXT("OPEN APPS", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY);
                TEXT_BIND(app->ex_mc_open_lbl,
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true,
                    .overflow = IG_TEXT_ELLIPSIS, .fixed_box = true
                );
            }
            SEGMENTED(
                .labels = k_filters, .count = 3u, .active = app->ex_mc_filter,
                .a11y_label = "Filter open applications",
                .on_change = ex_mc_on_filter_change, .ud = ws->rt
            );
            for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
                char a11y[96];
                snprintf(a11y, sizeof(a11y), "Select %s for GPU and CPU routing", k_mc_apps[i].name);
                ig_node_t card = ig_build_box(ctx, &(const ig_box_t){
                    .dir = IG_DIR_COL, .gap = ig_rem(0.38f),
                                .pad = ig_pad_xy_rem(0.75f, 0.58f), .w = ig_pct(100.0f),
                                .min_h = ig_rem(4.0f), .cursor = IG_CURSOR_GRAB,
                    .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.65f, .elev = IG_ELEV_1, .inner_rim = 0.14f,
                    .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = a11y,
                    .interactive = true, .on_click = ex_mc_on_node_click, .ud = ex_mc_make_sel_ud(ctx, ws, 0, (int32_t)i),
                });
                INTO(card) {
                    ROW( .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                        .gap = rem(0.40f), .w = pct(100.0f) ) {
                        BOX(
                            .dir = IG_DIR_ROW, .gap = rem(0.40f), .align_y = IG_CENTER,
                                        .w = grow(1.0f), .min_w = px(0.0f)
                        ) {
                            ICON(k_mc_apps[i].icon, .size_rem = 0.85f, .fg_tok = IG_TOK_ACCENT_FG);
                            TEXT(k_mc_apps[i].name,
                                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY,
                                .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true
                            );
                        }
                        TEXT(k_mc_apps[i].mem_str,
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                            .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .no_shrink = true, .non_selectable = true
                        );
                    }
                    ROW(.gap = rem(0.32f), .wrap = true, .align_y = IG_CENTER) {
                        ex_mc_mount_tag_pill(ctx, "Direct Bypass", true,  &ws->app_tag_status[i], &ws->app_tag_status_txt[i]);
                        ex_mc_mount_tag_pill(ctx, "Radeon 610M",   true,  &ws->app_tag_gpu[i],    &ws->app_tag_gpu_txt[i]);
                        ex_mc_mount_tag_pill(ctx, "CCD 0",         true,  &ws->app_tag_ccd[i],    &ws->app_tag_ccd_txt[i]);
                        ex_mc_mount_tag_pill(ctx, "Game",          false, &ws->app_tag_flags[i],  &ws->app_tag_flags_txt[i]);
                    }
                }
                ex_mc_wire_card(ctx, ws, card, 0, (int32_t)i);
                ex_mc_wire_draggable_app(ctx, ws, card, i);
                ws->app_cards[i] = card;
            }
        }
    }
}

static void ex_mc_mount_gpu_cards(ig_ctx_t *ctx, site_app_t *app, ex_mc_ws_t *ws) {
    MOUNT(ctx, ig_builder_parent(ctx)) {
        BOX(
            .dir = IG_DIR_COL, .gap = rem(0.42f), .pad = pad_xy_rem(0.76f, 0.68f), .w = pct(100.0f),
            .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.65f, .elev = IG_ELEV_1, .inner_rim = 0.14f,
            .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = "Inspect RTX 5060 Gaming GPU",
            .interactive = true, .on_click = ex_mc_on_node_click, .ud = ex_mc_make_sel_ud(ctx, ws, 3, 0)
        ) {
            ws->card_rtx = ig_builder_parent(ctx);
            ROW(.align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = rem(0.30f), .wrap = true, .w = pct(100.0f)) {
                TEXT("RTX 5060", .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true);
                BADGE(.text = "Gaming", .tone = IG_TONE_SUCCESS);
            }
            ROW(.align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = rem(0.25f), .wrap = true, .w = pct(100.0f)) {
                TEXT("VRAM", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .non_selectable = true);
                TEXT_BIND(app->ex_mc_rtx_vram, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .fixed_box = true, .no_shrink = true, .non_selectable = true);
            }
            ws->bar_rtx = ex_mc_mount_bar(ctx);
            TEXT_BIND(app->ex_mc_rtx_stats, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true, .wrap = true, .max_lines = 2u, .non_selectable = true);
        }
        ex_mc_wire_card(ctx, ws, ws->card_rtx, 3, 0);
        ex_mc_wire_drop_target(ctx, ws, ws->card_rtx, 1, 0);

        BOX(
            .dir = IG_DIR_COL, .gap = rem(0.42f), .pad = pad_xy_rem(0.76f, 0.68f), .w = pct(100.0f),
            .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.65f, .elev = IG_ELEV_1, .inner_rim = 0.14f,
            .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = "Inspect Radeon 610M Integrated GPU",
            .interactive = true, .on_click = ex_mc_on_node_click, .ud = ex_mc_make_sel_ud(ctx, ws, 3, 1)
        ) {
            ws->card_apu = ig_builder_parent(ctx);
            ROW(.align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = rem(0.30f), .wrap = true, .w = pct(100.0f)) {
                TEXT("Radeon 610M", .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true);
                BADGE(.text = "Integrated", .tone = IG_TONE_ACCENT);
            }
            ROW(.align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = rem(0.25f), .wrap = true, .w = pct(100.0f)) {
                TEXT("VRAM", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .non_selectable = true);
                TEXT_BIND(app->ex_mc_apu_vram, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .fixed_box = true, .no_shrink = true, .non_selectable = true);
            }
            ws->bar_apu = ex_mc_mount_bar(ctx);
            TEXT_BIND(app->ex_mc_apu_stats, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true, .wrap = true, .max_lines = 2u, .non_selectable = true);
        }
        ex_mc_wire_card(ctx, ws, ws->card_apu, 3, 1);
        ex_mc_wire_drop_target(ctx, ws, ws->card_apu, 1, 1);
    }
}

static void ex_mc_mount_gpu_col(ig_ctx_t *ctx, site_app_t *app, ex_mc_ws_t *ws, bool stretch_center, bool horizontal_cards) {
    MOUNT(ctx, ig_builder_parent(ctx)) {
        BOX(
            .dir = IG_DIR_COL, .gap = rem(0.62f), .w = pct(100.0f),
                        .min_h = stretch_center ? pct(100.0f) : ig_auto(),
                        .align_y = stretch_center ? IG_CENTER : IG_START
        ) {
            TEXT("GRAPHICS", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY);
            if (horizontal_cards) {
                GRID(.cols = "1fr 1fr", .gap = rem(0.65f)) { ex_mc_mount_gpu_cards(ctx, app, ws); }
            } else {
                ex_mc_mount_gpu_cards(ctx, app, ws);
            }
        }
    }
}

static void ex_mc_mount_monitor_cards(ig_ctx_t *ctx, ex_mc_ws_t *ws) {
    MOUNT(ctx, ig_builder_parent(ctx)) {
        BOX(
            .dir = IG_DIR_COL, .gap = rem(0.34f), .pad = pad_xy_rem(0.72f, 0.62f), .w = pct(100.0f),
            .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.65f, .elev = IG_ELEV_1, .inner_rim = 0.14f,
            .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = "Inspect DISP-EXT-1 External Monitor",
            .interactive = true, .on_click = ex_mc_on_node_click, .ud = ex_mc_make_sel_ud(ctx, ws, 4, 0)
        ) {
            ws->card_ext = ig_builder_parent(ctx);
            TEXT("DISP-EXT-1", .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true);
            TEXT("2560\xC3\x97" "1440 \xC2\xB7 144 Hz", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true, .wrap = true, .non_selectable = true);
            ROW(.gap = rem(0.30f), .wrap = true, .align_y = IG_CENTER) {
                ex_mc_mount_tag_pill(ctx, "VRR On",        false, &ws->mon_ext_vrr_pill,   &ws->mon_ext_vrr_txt);
                ex_mc_mount_tag_pill(ctx, "100%",          false, &ws->mon_ext_scale_pill, &ws->mon_ext_scale_txt);
                ex_mc_mount_tag_pill(ctx, "Direct Bypass", true,  &ws->mon_bypass_pill,    &ws->mon_bypass_txt);
            }
        }
        ex_mc_wire_card(ctx, ws, ws->card_ext, 4, 0);

        BOX(
            .dir = IG_DIR_COL, .gap = rem(0.34f), .pad = pad_xy_rem(0.72f, 0.62f), .w = pct(100.0f),
            .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.65f, .elev = IG_ELEV_1, .inner_rim = 0.14f,
            .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = "Inspect DISP-INT-1 Internal Display",
            .interactive = true, .on_click = ex_mc_on_node_click, .ud = ex_mc_make_sel_ud(ctx, ws, 4, 1)
        ) {
            ws->card_int = ig_builder_parent(ctx);
            TEXT("DISP-INT-1", .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true);
            TEXT("2560\xC3\x97" "1600 \xC2\xB7 165 Hz", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true, .wrap = true, .non_selectable = true);
            ROW(.gap = rem(0.30f), .wrap = true, .align_y = IG_CENTER) {
                ex_mc_mount_tag_pill(ctx, "125%",   false, &ws->mon_int_scale_pill, &ws->mon_int_scale_txt);
                ex_mc_mount_tag_pill(ctx, "VRR Off", false, &ws->mon_int_vrr_pill,  &ws->mon_int_vrr_txt);
            }
        }
        ex_mc_wire_card(ctx, ws, ws->card_int, 4, 1);
    }
}

static void ex_mc_mount_monitors_col(ig_ctx_t *ctx, ex_mc_ws_t *ws, bool stretch_center, bool horizontal_cards) {
    MOUNT(ctx, ig_builder_parent(ctx)) {
        BOX(
            .dir = IG_DIR_COL, .gap = rem(0.62f), .w = pct(100.0f),
                        .min_h = stretch_center ? pct(100.0f) : ig_auto(),
                        .align_y = stretch_center ? IG_CENTER : IG_START
        ) {
            TEXT("MONITORS", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY);
            if (horizontal_cards) {
                GRID(.cols = "1fr 1fr", .gap = rem(0.65f)) { ex_mc_mount_monitor_cards(ctx, ws); }
            } else {
                ex_mc_mount_monitor_cards(ctx, ws);
            }
        }
    }
}

/* ---- Split Reactive Per-Node Inspector Sub-Views (<= 55 lines each, IG_LIST_ITEM rows) ---- */

static void ex_mc_mount_insp_gpu(ig_ctx_t *ctx, ex_mc_rt_t *rt, int32_t hw_idx) {
    static const char *const k_policies[3] = { "Balanced", "dGPU Only", "APU Eco" };
    site_app_t *app = rt->app;
    MOUNT(ctx, ig_builder_parent(ctx)) {
        COL(.gap = rem(0.55f), .w = pct(100.0f)) {
            TEXT_BIND(app->ex_mc_insp_body, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
            COL(.gap = rem(0.24f), .w = pct(100.0f)) {
                TEXT("Desktop Policy", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
                SEGMENTED(
                    .labels = k_policies, .count = 3u, .active = rt->gpu_policy_sig,
                    .a11y_label = "Desktop GPU routing policy", .on_change = ex_mc_on_gpu_policy, .ud = rt
                );
            }
            COL(.gap = rem(0.28f), .w = pct(100.0f)) {
                SLIDER(
                    .label = "Auto Memory Saver", .a11y_label = "Auto Memory Saver VRAM threshold",
                    .variant = IG_SLIDER_SLIM, .show_value = true,
                    .value = rt->mem_saver_sig, .min_val = 50.0f, .max_val = 95.0f, .step = 5.0f
                );
                ROW(.align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = rem(0.35f), .wrap = true, .w = pct(100.0f)) {
                    TEXT_BIND(rt->mem_saver_txt, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .fixed_box = true);
                    BADGE(.label_sig = rt->mem_warn_lbl, .tone_sig = rt->mem_warn_tone);
                }
            }
            if (hw_idx != 1) {
                TOGGLE_SWITCH(
                    .label = "Direct Bypass", .sublabel = "Zero-copy DISP-EXT-1 scanout",
                    .checked = app->ex_mc_direct_bypass, .on_change = ex_mc_on_bypass_switch, .ud = rt
                );
            }
        }
    }
}

static void ex_mc_mount_insp_mon(ig_ctx_t *ctx, ex_mc_rt_t *rt) {
    static const char *const k_scales[3] = { "100%", "125%", "150%" };
    MOUNT(ctx, ig_builder_parent(ctx)) {
        COL(.gap = rem(0.55f), .w = pct(100.0f)) {
            TEXT_BIND(rt->app->ex_mc_insp_body, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
            COL(.gap = rem(0.24f), .w = pct(100.0f)) {
                TEXT("Display Scale", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
                SEGMENTED(
                    .labels = k_scales, .count = 3u, .active = rt->mon_scale_sig,
                    .a11y_label = "Display scaling factor", .on_change = ex_mc_on_mon_scale, .ud = rt
                );
            }
            TOGGLE_SWITCH(
                .label = "VRR / Adaptive Sync", .sublabel = "Sync panel refresh to frame pacing",
                .checked = rt->mon_vrr_sig, .on_change = ex_mc_on_mon_vrr, .ud = rt
            );
        }
    }
}

static void ex_mc_mount_insp_ram(ig_ctx_t *ctx, ex_mc_rt_t *rt) {
    site_app_t *app = rt->app;
    uint32_t order[EX_MC_APP_COUNT];
    float    mibs[EX_MC_APP_COUNT];
    for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) { order[i] = i; mibs[i] = ex_mc_app_live_ram_mib(rt, i); }
    for (uint32_t i = 1u; i < EX_MC_APP_COUNT; i++) {
        uint32_t k = order[i]; float km = mibs[k]; uint32_t j = i;
        while (j > 0u && mibs[order[j - 1u]] < km) { order[j] = order[j - 1u]; j--; }
        order[j] = k;
    }
    MOUNT(ctx, ig_builder_parent(ctx)) {
        COL(.gap = rem(0.35f), .w = pct(100.0f)) {
            TEXT_BIND(app->ex_mc_insp_body, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
            TEXT("Top Memory Consumers", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true);
            for (uint32_t r = 0u; r < EX_MC_APP_COUNT; r++) {
                uint32_t ai = order[r];
                char mem_lbl[24], a11y[96];
                if (mibs[ai] >= 1024.0f) snprintf(mem_lbl, sizeof(mem_lbl), "%.2f GiB", (double)(mibs[ai] / 1024.0f));
                else                     snprintf(mem_lbl, sizeof(mem_lbl), "%.0f MiB", (double)mibs[ai]);
                snprintf(a11y, sizeof(a11y), "Inspect %s memory details", k_mc_apps[ai].name);
                ex_mc_select_ud_t *su = (ex_mc_select_ud_t *)ig_scope_alloc(ctx, sizeof(ex_mc_select_ud_t));
                if (su) { su->rt = rt; su->app = app; su->kind = 0; su->idx = (int32_t)ai; }
                LIST_ITEM(
                    .leading_icon = k_mc_apps[ai].icon, .leading_icon_tok = IG_TOK_ACCENT_FG,
                    .title = k_mc_apps[ai].name,
                    .subtitle = app->ex_mc_app_gpu[ai] == 0 ? "RTX 5060" : "Radeon 610M",
                    .meta = mem_lbl, .compact = true,
                    .on_click = ex_mc_on_node_click, .ud = su, .a11y_label = a11y
                );
            }
        }
    }
}

static void ex_mc_ccd_trailing_btn(ig_ctx_t *ctx, void *ud) {
    ex_mc_migrate_ud_t *mu = (ex_mc_migrate_ud_t *)ud;
    if (!mu) return;
    char lbl[24], a11y[96];
    snprintf(lbl, sizeof(lbl), "CCD %d", mu->dst_ccd);
    snprintf(a11y, sizeof(a11y), "Move %s to CCD %d", k_mc_apps[mu->app_idx].name, mu->dst_ccd);
    MOUNT(ctx, ig_builder_parent(ctx)) {
        BUTTON(
            .label = lbl, .a11y_label = a11y, .variant = IG_BTN_TINTED,
            .on_click = ex_mc_on_migrate_ccd, .ud = mu
        );
    }
}

static void ex_mc_mount_insp_cpu(ig_ctx_t *ctx, ex_mc_rt_t *rt, int32_t hw_idx) {
    int32_t ci = (hw_idx == 1) ? 1 : 0;
    int32_t dst = 1 - ci;
    MOUNT(ctx, ig_builder_parent(ctx)) {
        COL(.gap = rem(0.35f), .w = pct(100.0f)) {
            TEXT_BIND(rt->app->ex_mc_insp_body, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
            TEXT("Pinned Workloads", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true);
            uint32_t pinned_cnt = 0u;
            for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
                if (rt->app->ex_mc_app_ccd[i] != ci) continue;
                pinned_cnt++;
                char load_lbl[16];
                snprintf(load_lbl, sizeof(load_lbl), "%.0f%% CPU", (double)k_mc_apps[i].cpu_load_pct);
                ex_mc_migrate_ud_t *mu = (ex_mc_migrate_ud_t *)ig_scope_alloc(ctx, sizeof(ex_mc_migrate_ud_t));
                if (mu) { mu->rt = rt; mu->app_idx = i; mu->dst_ccd = dst; }
                LIST_ITEM(
                    .leading_icon = IG_ICON_CPU, .leading_icon_tok = IG_TOK_ACCENT_FG,
                    .title = k_mc_apps[i].name, .subtitle = load_lbl,
                    .mount_trailing = ex_mc_ccd_trailing_btn, .ud = mu,
                    .compact = true, .a11y_label = k_mc_apps[i].name
                );
            }
            if (pinned_cnt == 0u) {
                TEXT("No apps pinned to this CCD. Drag any app card onto this Core Group to pin it.",
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true
                );
            }
        }
    }
}

static void ex_mc_mount_insp_app(ig_ctx_t *ctx, ex_mc_rt_t *rt) {
    static const char *const k_gpu_opts[2] = { "RTX 5060", "Radeon 610M" };
    static const char *const k_ccd_opts[3] = { "CCD 0", "CCD 1", "Auto" };
    site_app_t *app = rt->app;
    MOUNT(ctx, ig_builder_parent(ctx)) {
        COL(.gap = rem(0.50f), .w = pct(100.0f)) {
            COL(.gap = rem(0.22f), .w = pct(100.0f)) {
                TEXT("GPU Target", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
                SEGMENTED(
                    .labels = k_gpu_opts, .count = 2u, .active = app->ex_mc_gpu_sel,
                    .a11y_label = "Assign app GPU target", .on_change = ex_mc_on_gpu_change, .ud = rt
                );
            }
            COL(.gap = rem(0.22f), .w = pct(100.0f)) {
                TEXT("CPU Affinity", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
                SEGMENTED(
                    .labels = k_ccd_opts, .count = 3u, .active = app->ex_mc_ccd_sel,
                    .a11y_label = "Assign app CPU affinity", .on_change = ex_mc_on_ccd_change, .ud = rt
                );
            }
            TOGGLE_SWITCH(.label = "Game Mode", .sublabel = "Direct Bypass & low-latency pacing", .checked = rt->app_game_mode_sig, .on_change = ex_mc_on_app_game_mode, .ud = rt);
            TOGGLE_SWITCH(.label = "Post-FX", .sublabel = "Linear-light shader pass (+48 MiB)", .checked = rt->app_post_fx_sig, .on_change = ex_mc_on_app_post_fx, .ud = rt);
            TOGGLE_SWITCH(.label = "Remember Rule", .sublabel = "Persist GPU & CCD rule on launch", .checked = rt->app_remember_sig, .on_change = ex_mc_on_app_remember, .ud = rt);
        }
    }
}

/* ig-lint-ok: selection-driven inspector (non-streaming) */
static void ex_mc_mount_inspector_slot(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app) return;
    int32_t sel_kind = ig_sig_get_i32(ctx, rt->app->ex_mc_sel_kind);
    int32_t hw_idx   = ig_sig_get_i32(ctx, rt->app->ex_mc_sel_hw_idx);
    MOUNT(ctx, parent) {
        if (sel_kind == 3)      ex_mc_mount_insp_gpu(ctx, rt, hw_idx);
        else if (sel_kind == 4) ex_mc_mount_insp_mon(ctx, rt);
        else if (sel_kind == 2) ex_mc_mount_insp_ram(ctx, rt);
        else if (sel_kind == 1) ex_mc_mount_insp_cpu(ctx, rt, hw_idx);
        else                    ex_mc_mount_insp_app(ctx, rt);
    }
}

static void ex_mc_mount_overview_and_smooth(ig_ctx_t *ctx, site_app_t *app, ex_mc_ws_t *ws, bool docked_rail) {
    (void)docked_rail;
    MOUNT(ctx, ig_builder_parent(ctx)) {
        COL(.align_y = IG_START, .gap = rem(0.90f), .w = pct(100.0f)) {
            COL(.gap = rem(0.62f), .w = pct(100.0f)) {
                TEXT("SYSTEM OVERVIEW", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true);
                BOX(
                    .dir = IG_DIR_COL, .gap = rem(0.25f), .pad = pad_xy_rem(0.75f, 0.65f), .w = pct(100.0f), .no_shrink = true,
                    .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.65f, .elev = IG_ELEV_1, .inner_rim = 0.14f
                ) {
                    ws->ov_bypass_box = ig_builder_parent(ctx);
                    ws->ov_bypass_title = TEXT_BIND(app->ex_mc_bypass_title, .role = IG_TYPE_BODY, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true);
                    TEXT_BIND(app->ex_mc_bypass_desc, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
                }
                BOX(
                    .dir = IG_DIR_COL, .gap = rem(0.25f), .pad = pad_xy_rem(0.75f, 0.65f), .w = pct(100.0f), .no_shrink = true,
                    .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.65f, .elev = IG_ELEV_1, .inner_rim = 0.14f
                ) {
                    ws->ov_saving_box = ig_builder_parent(ctx);
                    ws->ov_saving_title = TEXT_BIND(app->ex_mc_saving_title, .role = IG_TYPE_BODY, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true);
                    TEXT_BIND(app->ex_mc_saving_desc, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true);
                }
                BOX(
                    .dir = IG_DIR_COL, .gap = rem(0.50f), .pad = pad_xy_rem(0.75f, 0.68f), .w = pct(100.0f), .no_shrink = true,
                    .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.65f, .elev = IG_ELEV_1, .inner_rim = 0.14f,
                    .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Selected hardware and app routing inspector"
                ) {
                    TEXT_BIND(app->ex_mc_insp_kicker, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true);
                    TEXT_BIND(app->ex_mc_insp_name, .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true);
                    TEXT_BIND(app->ex_mc_insp_meta, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true, .wrap = true);
                    IG_REACTIVE_SLOT(ws->rt->insp_slot_sig, ex_mc_mount_inspector_slot, ws->rt);
                }
            }
            COL(.gap = rem(0.32f), .w = pct(100.0f)) {
                ROW(.gap = rem(0.50f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .w = pct(100.0f)) {
                    TEXT("LIVE GPU & CPU TELEMETRY", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true);
                    TEXT("RTX 5060 / CCD 0", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true);
                }
                TEXT_BIND(app->ex_mc_smooth_stats, .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true, .wrap = true);
                static const char *const k_mc_ticks[8] = { "7s", "6s", "5s", "4s", "3s", "2s", "1s", "Now" };
                ig_chart_series_t mc_series[2] = {
                    { "RTX 5060", ws->rt->chart_gpu, 8u, IG_TONE_SUCCESS, ig_rgba(0, 0, 0, 0), false },
                    { "CCD 0",    ws->rt->chart_cpu, 8u, IG_TONE_ACCENT,  ig_rgba(0, 0, 0, 0), false },
                };
                CHART(
                    .series = mc_series, .series_count = 2u, .x_labels = k_mc_ticks, .x_label_count = 8u,
                    .mode = IG_CHART_AREA, .version_sig = ws->rt->chart_ver_sig, .y_unit = "%",
                    .fixed_range = true, .y_min = 0.0f, .y_max = 100.0f, .y_ticks = 3u,
                    .hide_legend = true, .h = rem(7.8f),
                    .a11y_label = "RTX 5060 GPU and CCD 0 CPU load telemetry chart"
                );
            }
        }
    }
}

static void ex_mc_mount_legend(ig_ctx_t *ctx, ex_mc_ws_t *ws) {
    MOUNT(ctx, ig_builder_parent(ctx)) {
        ROW(.gap = rem(1.10f), .wrap = true, .align_y = IG_CENTER, .w = pct(100.0f)) {
            ROW(.gap = rem(0.35f), .align_y = IG_CENTER) {
                BOX(.w = rem(0.46f), .h = rem(0.46f), .no_shrink = true, .bg_tok = IG_TOK_DANGER_FG, .radius_rem = 0.25f) { ws->leg_dot_bypass = ig_builder_parent(ctx); }
                TEXT("Game / Direct Bypass", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY);
            }
            ROW(.gap = rem(0.35f), .align_y = IG_CENTER) {
                BOX(.w = rem(0.46f), .h = rem(0.46f), .no_shrink = true, .bg_tok = IG_TOK_SUCCESS_FG, .radius_rem = 0.25f) { ws->leg_dot_dgpu = ig_builder_parent(ctx); }
                TEXT("Gaming GPU", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY);
            }
            ROW(.gap = rem(0.35f), .align_y = IG_CENTER) {
                BOX(.w = rem(0.46f), .h = rem(0.46f), .no_shrink = true, .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.25f) { ws->leg_dot_apu = ig_builder_parent(ctx); }
                TEXT("Integrated GPU", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY);
            }
            ROW(.gap = rem(0.35f), .align_y = IG_CENTER) {
                BOX(.w = rem(0.75f), .h = rem(0.18f), .no_shrink = true, .bg_tok = IG_TOK_WARNING_FG, .radius_rem = 0.10f) { ws->leg_dot_cross = ig_builder_parent(ctx); }
                TEXT("Cross-GPU Offload", .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY);
            }
        }
    }
}

static ig_node_t ex_mc_add_abs_vec(ig_ctx_t *ctx, ig_node_t parent) {
    ig_node_t v = ig_node_create(ctx, IG_NODE_VECTOR);
    ig_node_append(ctx, parent, v);
    ig_layout_in_t li = ig_layout_in_default();
    li.pos = IG_POS_ABSOLUTE; li.inset_x = ig_px(0.0f); li.inset_y = ig_px(0.0f);
    li.width = ig_pct(100.0f); li.height = ig_pct(100.0f);
    ig_node_set_layout(ctx, v, &li);
    ig_node_set_pointer_events(ctx, v, IG_PE_NONE);
    return v;
}

static void ex_mc_mount_4col_graph(ig_ctx_t *ctx, site_app_t *app, ex_mc_ws_t *ws, bool medium_tracks) {
    ws->has_ribbons = true;
    const char *cols = medium_tracks
        ? "minmax(8.0rem, 0.76fr) 2.05rem minmax(11.4rem, 1.44fr) 2.05rem minmax(10.2rem, 1.06fr) 2.05rem minmax(8.0rem, 0.80fr)"
        : "minmax(8.5rem, 0.76fr) 2.05rem minmax(12.2rem, 1.48fr) 2.15rem minmax(10.4rem, 1.00fr) 2.05rem minmax(8.5rem, 0.84fr)";

    MOUNT(ctx, ig_builder_parent(ctx)) {
        GRID(.cols = cols, .gap_x = px(0.0f), .gap_y = rem(0.45f)) {
            ex_mc_mount_proc_col(ctx, app, ws, true, false);
            ws->chan_cpu_cv = CANVAS_2D(
                .w = pct(100.0f), .h = pct(100.0f),
                .min_w = px(24.0f), /* ig-lint-ok: WCAG 2.5.8 24px minimum target */
                .no_clip = true,
                .watch_sig = app->ex_mc_rev,
                .on_paint = ex_mc_paint_chan_cpu, .on_hit = ex_mc_on_cable_hit, .ud = ws,
                .a11y_label = "CPU CCD to Open Apps affinity Bezier routing cables"
            );
            ex_mc_mount_apps_col(ctx, app, ws, true);
            ws->chan_gpu_cv = CANVAS_2D(
                .w = pct(100.0f), .h = pct(100.0f),
                .min_w = px(24.0f), /* ig-lint-ok: WCAG 2.5.8 24px minimum target */
                .no_clip = true,
                .watch_sig = app->ex_mc_rev,
                .on_paint = ex_mc_paint_chan_gpu, .on_hit = ex_mc_on_cable_hit, .ud = ws,
                .a11y_label = "Open Apps to GPU affinity Bezier routing cables"
            );
            ex_mc_mount_gpu_col(ctx, app, ws, true, false);
            ws->chan_mon_cv = CANVAS_2D(
                .w = pct(100.0f), .h = pct(100.0f),
                .min_w = px(24.0f), /* ig-lint-ok: WCAG 2.5.8 24px minimum target */
                .no_clip = true,
                .watch_sig = app->ex_mc_rev,
                .on_paint = ex_mc_paint_chan_mon, .on_hit = ex_mc_on_cable_hit, .ud = ws,
                .a11y_label = "GPU to Monitor Direct Scanout and PRIME bridge cables"
            );
            ex_mc_mount_monitors_col(ctx, ws, true, false);
        }
    }

    ig_node_on_layout(ctx, ws->chan_cpu_cv, ex_mc_on_topo_layout, ws);
    ig_node_on_layout(ctx, ws->chan_gpu_cv, ex_mc_on_topo_layout, ws);
    ig_node_on_layout(ctx, ws->chan_mon_cv, ex_mc_on_topo_layout, ws);
    ig_node_on_layout(ctx, ws->card_ccd1,   ex_mc_on_topo_layout, ws);
    ig_node_on_layout(ctx, ws->card_ccd2,   ex_mc_on_topo_layout, ws);
    ig_node_on_layout(ctx, ws->card_rtx,    ex_mc_on_topo_layout, ws);
    ig_node_on_layout(ctx, ws->card_apu,    ex_mc_on_topo_layout, ws);
    ig_node_on_layout(ctx, ws->card_ext,    ex_mc_on_topo_layout, ws);
    ig_node_on_layout(ctx, ws->card_int,    ex_mc_on_topo_layout, ws);
    for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
        ig_node_on_layout(ctx, ws->app_cards[i], ex_mc_on_topo_layout, ws);
    }
}

#endif /* IGNI_FLAGSHIP_SITE_EX_TOPO_VIEWS_H */
