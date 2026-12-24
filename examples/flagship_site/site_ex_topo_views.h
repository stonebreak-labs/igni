#ifndef IGNI_FLAGSHIP_SITE_EX_TOPO_VIEWS_H
#define IGNI_FLAGSHIP_SITE_EX_TOPO_VIEWS_H

static void ex_mc_mount_proc_cards(ig_ctx_t *ctx, site_app_t *app, ex_mc_ws_t *ws) {
    ex_mc_rt_t *rt = ws->rt;
    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        /* Core Group 1 (CCD 0 — valid drag drop zone!) */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.36f), .pad = ig_pad_xy_rem(0.72f, 0.62f),
                        .w = ig_pct(100.0f), .no_shrink = true, .cursor = IG_CURSOR_POINTER },
            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.65f,
                        .elev = IG_ELEV_1, .inner_rim = 0.14f },
            .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = "Inspect Core Group 1 CPU domain",
        }) {
            ws->card_ccd1 = ig_builder_parent(ctx);
            IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.30f), .w = ig_pct(100.0f) }) {
                IG_TEXT("Core Group 1", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true });
                IG_TEXT_BIND(app->ex_mc_ccd1_pct, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .fixed_box = true, .no_shrink = true, .non_selectable = true });
            }
            ws->bar_ccd1 = ex_mc_mount_bar(ctx);
            IG_TEXT("CCD 0 \xC2\xB7 Cores 0-7 \xC2\xB7 16-23", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true, .non_selectable = true });
        }
        ex_mc_wire_card(ctx, ws, ws->card_ccd1, 1, 0);
        ex_mc_wire_drop_target(ctx, ws, ws->card_ccd1, 2, 0);

        /* Core Group 2 (CCD 1 — valid drag drop zone!) */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.36f), .pad = ig_pad_xy_rem(0.72f, 0.62f),
                        .w = ig_pct(100.0f), .no_shrink = true, .cursor = IG_CURSOR_POINTER },
            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.65f,
                        .elev = IG_ELEV_1, .inner_rim = 0.14f },
            .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = "Inspect Core Group 2 CPU domain",
        }) {
            ws->card_ccd2 = ig_builder_parent(ctx);
            IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.30f), .w = ig_pct(100.0f) }) {
                IG_TEXT("Core Group 2", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true });
                IG_TEXT_BIND(app->ex_mc_ccd2_pct, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .fixed_box = true, .no_shrink = true, .non_selectable = true });
            }
            ws->bar_ccd2 = ex_mc_mount_bar(ctx);
            IG_TEXT("CCD 1 \xC2\xB7 Cores 8-15 \xC2\xB7 24-31", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true, .non_selectable = true });
        }
        ex_mc_wire_card(ctx, ws, ws->card_ccd2, 1, 1);
        ex_mc_wire_drop_target(ctx, ws, ws->card_ccd2, 2, 1);

        /* System RAM (32 GB DDR5) */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.36f), .pad = ig_pad_xy_rem(0.72f, 0.62f),
                        .w = ig_pct(100.0f), .no_shrink = true, .cursor = IG_CURSOR_POINTER },
            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.65f,
                        .elev = IG_ELEV_1, .inner_rim = 0.14f },
            .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = "Inspect System RAM usage",
        }) {
            ws->card_ram = ig_builder_parent(ctx);
            IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.30f), .w = ig_pct(100.0f) }) {
                IG_TEXT("System RAM", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true });
                IG_TEXT_BIND(rt->ram_pct_txt, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .fixed_box = true, .no_shrink = true, .non_selectable = true });
            }
            ws->bar_ram = ex_mc_mount_bar(ctx);
            IG_TEXT_BIND(rt->ram_sub_txt, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true, .wrap = true, .max_lines = 2u, .non_selectable = true });
        }
        ex_mc_wire_card(ctx, ws, ws->card_ram, 2, 0);
    }
}

static void ex_mc_mount_proc_col(ig_ctx_t *ctx, site_app_t *app, ex_mc_ws_t *ws, bool stretch_center, bool horizontal_cards) {
    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.55f), .w = ig_pct(100.0f),
                        .min_h = stretch_center ? ig_pct(100.0f) : ig_auto(),
                        .align_y = stretch_center ? IG_CENTER : IG_START },
        }) {
            IG_TEXT("PROCESSOR & MEMORY", &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true, .no_shrink = true,
            });
            if (horizontal_cards) {
                IG_GRID(&(ig_grid_t){ .cols = "repeat(auto-fit, minmax(11.0rem, 1fr))", .gap = ig_rem(0.65f) }) {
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
    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.48f), .w = ig_pct(100.0f),
                        .min_h = keep_min_h ? ig_rem(25.5f) : ig_auto() },
        }) {
            IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .w = ig_pct(100.0f) }) {
                IG_TEXT("OPEN APPS", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY });
                IG_TEXT_BIND(app->ex_mc_open_lbl, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true,
                    .overflow = IG_TEXT_ELLIPSIS, .fixed_box = true,
                });
            }
            IG_SEGMENTED(&(ig_segmented_t){
                .labels = k_filters, .count = 3u, .active = app->ex_mc_filter,
                .a11y_label = "Filter open applications",
                .on_change = ex_mc_on_filter_change, .ud = ws->rt,
            });
            for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
                char a11y[96];
                snprintf(a11y, sizeof(a11y), "Select %s for GPU and CPU routing", k_mc_apps[i].name);

                ig_node_t card = ig_build_box(ctx, &(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.38f),
                                .pad = ig_pad_xy_rem(0.75f, 0.58f), .w = ig_pct(100.0f),
                                .min_h = ig_rem(4.0f), .cursor = IG_CURSOR_GRAB },
                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.65f,
                                .elev = IG_ELEV_1, .inner_rim = 0.14f },
                    .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = a11y,
                });
                IG_INTO(card) {
                    IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                          .gap = ig_rem(0.40f), .w = ig_pct(100.0f) }) {
                        IG_BOX(&(ig_box_t){
                            .layout = { .dir = IG_DIR_ROW, .gap = ig_rem(0.40f), .align_y = IG_CENTER,
                                        .w = ig_grow(1.0f), .min_w = ig_px(0.0f) },
                        }) {
                            IG_ICON(k_mc_apps[i].icon, &(ig_icon_spec_t){ .size_rem = 0.85f, .fg_tok = IG_TOK_ACCENT_FG });
                            IG_TEXT(k_mc_apps[i].name, &(ig_text_t){
                                .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY,
                                .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                            });
                        }
                        IG_TEXT(k_mc_apps[i].mem_str, &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                            .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .no_shrink = true, .non_selectable = true,
                        });
                    }
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.32f), .wrap = true, .align_y = IG_CENTER }) {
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
    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        /* RTX 5060 (valid drag drop zone!) */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.42f), .pad = ig_pad_xy_rem(0.76f, 0.68f),
                        .w = ig_pct(100.0f), .cursor = IG_CURSOR_POINTER },
            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.65f,
                        .elev = IG_ELEV_1, .inner_rim = 0.14f },
            .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = "Inspect RTX 5060 Gaming GPU",
        }) {
            ws->card_rtx = ig_builder_parent(ctx);
            IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.30f), .wrap = true, .w = ig_pct(100.0f) }) {
                IG_TEXT("RTX 5060", &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true });
                IG_BADGE(&(ig_badge_t){ .text = "Gaming", .tone = IG_TONE_SUCCESS });
            }
            IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.25f), .wrap = true, .w = ig_pct(100.0f) }) {
                IG_TEXT("VRAM", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .non_selectable = true });
                IG_TEXT_BIND(app->ex_mc_rtx_vram, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .fixed_box = true, .no_shrink = true, .non_selectable = true });
            }
            ws->bar_rtx = ex_mc_mount_bar(ctx);
            IG_TEXT_BIND(app->ex_mc_rtx_stats, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true, .wrap = true, .max_lines = 2u, .non_selectable = true });
        }
        ex_mc_wire_card(ctx, ws, ws->card_rtx, 3, 0);
        ex_mc_wire_drop_target(ctx, ws, ws->card_rtx, 1, 0);

        /* Radeon 610M (valid drag drop zone!) */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.42f), .pad = ig_pad_xy_rem(0.76f, 0.68f),
                        .w = ig_pct(100.0f), .cursor = IG_CURSOR_POINTER },
            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.65f,
                        .elev = IG_ELEV_1, .inner_rim = 0.14f },
            .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = "Inspect Radeon 610M Integrated GPU",
        }) {
            ws->card_apu = ig_builder_parent(ctx);
            IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.30f), .wrap = true, .w = ig_pct(100.0f) }) {
                IG_TEXT("Radeon 610M", &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true });
                IG_BADGE(&(ig_badge_t){ .text = "Integrated", .tone = IG_TONE_ACCENT });
            }
            IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .gap = ig_rem(0.25f), .wrap = true, .w = ig_pct(100.0f) }) {
                IG_TEXT("VRAM", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .non_selectable = true });
                IG_TEXT_BIND(app->ex_mc_apu_vram, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .fixed_box = true, .no_shrink = true, .non_selectable = true });
            }
            ws->bar_apu = ex_mc_mount_bar(ctx);
            IG_TEXT_BIND(app->ex_mc_apu_stats, &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true, .wrap = true, .max_lines = 2u, .non_selectable = true });
        }
        ex_mc_wire_card(ctx, ws, ws->card_apu, 3, 1);
        ex_mc_wire_drop_target(ctx, ws, ws->card_apu, 1, 1);
    }
}

static void ex_mc_mount_gpu_col(ig_ctx_t *ctx, site_app_t *app, ex_mc_ws_t *ws, bool stretch_center, bool horizontal_cards) {
    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.62f), .w = ig_pct(100.0f),
                        .min_h = stretch_center ? ig_pct(100.0f) : ig_auto(),
                        .align_y = stretch_center ? IG_CENTER : IG_START },
        }) {
            IG_TEXT("GRAPHICS", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY });
            if (horizontal_cards) {
                IG_GRID(&(ig_grid_t){ .cols = "1fr 1fr", .gap = ig_rem(0.65f) }) {
                    ex_mc_mount_gpu_cards(ctx, app, ws);
                }
            } else {
                ex_mc_mount_gpu_cards(ctx, app, ws);
            }
        }
    }
}

static void ex_mc_mount_monitor_cards(ig_ctx_t *ctx, ex_mc_ws_t *ws) {
    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        /* DISP-EXT-1 */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.34f), .pad = ig_pad_xy_rem(0.72f, 0.62f),
                        .w = ig_pct(100.0f), .cursor = IG_CURSOR_POINTER },
            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.65f,
                        .elev = IG_ELEV_1, .inner_rim = 0.14f },
            .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = "Inspect DISP-EXT-1 External Monitor",
        }) {
            ws->card_ext = ig_builder_parent(ctx);
            IG_TEXT("DISP-EXT-1", &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true });
            IG_TEXT("2560\xC3\x97" "1440 \xC2\xB7 144 Hz", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true, .wrap = true, .non_selectable = true });
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.30f), .wrap = true, .align_y = IG_CENTER }) {
                ex_mc_mount_tag_pill(ctx, "VRR On",        false, &ws->mon_ext_vrr_pill,   &ws->mon_ext_vrr_txt);
                ex_mc_mount_tag_pill(ctx, "100%",          false, &ws->mon_ext_scale_pill, &ws->mon_ext_scale_txt);
                ex_mc_mount_tag_pill(ctx, "Direct Bypass", true,  &ws->mon_bypass_pill,    &ws->mon_bypass_txt);
            }
        }
        ex_mc_wire_card(ctx, ws, ws->card_ext, 4, 0);

        /* DISP-INT-1 */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.34f), .pad = ig_pad_xy_rem(0.72f, 0.62f),
                        .w = ig_pct(100.0f), .cursor = IG_CURSOR_POINTER },
            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                        .border_w = 0.0f, .radius_rem = 0.65f,
                        .elev = IG_ELEV_1, .inner_rim = 0.14f },
            .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = "Inspect DISP-INT-1 Internal Display",
        }) {
            ws->card_int = ig_builder_parent(ctx);
            IG_TEXT("DISP-INT-1", &(ig_text_t){ .role = IG_TYPE_BODY, .fg_tok = IG_TOK_FG_PRIMARY, .non_selectable = true });
            IG_TEXT("2560\xC3\x97" "1600 \xC2\xB7 165 Hz", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .monospace = true, .wrap = true, .non_selectable = true });
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.30f), .wrap = true, .align_y = IG_CENTER }) {
                ex_mc_mount_tag_pill(ctx, "125%",   false, &ws->mon_int_scale_pill, &ws->mon_int_scale_txt);
                ex_mc_mount_tag_pill(ctx, "VRR Off", false, &ws->mon_int_vrr_pill,  &ws->mon_int_vrr_txt);
            }
        }
        ex_mc_wire_card(ctx, ws, ws->card_int, 4, 1);
    }
}

static void ex_mc_mount_monitors_col(ig_ctx_t *ctx, ex_mc_ws_t *ws, bool stretch_center, bool horizontal_cards) {
    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.62f), .w = ig_pct(100.0f),
                        .min_h = stretch_center ? ig_pct(100.0f) : ig_auto(),
                        .align_y = stretch_center ? IG_CENTER : IG_START },
        }) {
            IG_TEXT("MONITORS", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY });
            if (horizontal_cards) {
                IG_GRID(&(ig_grid_t){ .cols = "1fr 1fr", .gap = ig_rem(0.65f) }) {
                    ex_mc_mount_monitor_cards(ctx, ws);
                }
            } else {
                ex_mc_mount_monitor_cards(ctx, ws);
            }
        }
    }
}

/* Reactive Per-Node Inspector Panel (5 full interactive node views!) */
static void ex_mc_mount_inspector_slot(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app) return;
    site_app_t *app = rt->app;
    int32_t sel_kind = ig_sig_get_i32(ctx, app->ex_mc_sel_kind);
    int32_t hw_idx   = ig_sig_get_i32(ctx, app->ex_mc_sel_hw_idx);

    IG_MOUNT(ctx, parent) {
        if (sel_kind == 3) {
            /* 1. GPU Node Inspector (RTX 5060 / Radeon 610M) */
            static const char *const k_policies[3] = { "Balanced", "dGPU Only", "APU Eco" };
            int gi = (hw_idx == 1) ? 1 : 0;
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.55f), .w = ig_pct(100.0f) }) {
                IG_TEXT_BIND(app->ex_mc_insp_body, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                });
                IG_COL(&(ig_col_t){ .gap = ig_rem(0.24f), .w = ig_pct(100.0f) }) {
                    IG_TEXT("Desktop Policy", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                    IG_SEGMENTED(&(ig_segmented_t){
                        .labels = k_policies, .count = 3u, .active = rt->gpu_policy_sig,
                        .a11y_label = "Desktop GPU routing policy",
                        .on_change = ex_mc_on_gpu_policy, .ud = rt,
                    });
                }
                IG_COL(&(ig_col_t){ .gap = ig_rem(0.28f), .w = ig_pct(100.0f) }) {
                    IG_SLIDER(&(ig_slider_t){
                        .label = "Auto Memory Saver",
                        .value = rt->mem_saver_sig,
                        .min_val = 50.0f, .max_val = 95.0f, .step = 5.0f,
                    });
                    IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                          .gap = ig_rem(0.35f), .wrap = true, .w = ig_pct(100.0f) }) {
                        IG_TEXT_BIND(rt->mem_saver_txt, &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true, .fixed_box = true,
                        });
                        IG_BADGE(&(ig_badge_t){
                            .label_sig = rt->mem_warn_lbl,
                            .tone_sig  = rt->mem_warn_tone,
                        });
                    }
                }
                if (gi == 0) {
                    IG_TOGGLE_SWITCH(&(ig_switch_t){
                        .label     = "Direct Bypass",
                        .sublabel  = "Zero-copy DISP-EXT-1 scanout",
                        .checked   = app->ex_mc_direct_bypass,
                        .on_change = ex_mc_on_bypass_switch,
                        .ud        = rt,
                    });
                }
            }
        } else if (sel_kind == 4) {
            /* 2. Monitor Node Inspector (DISP-EXT-1 / DISP-INT-1) */
            static const char *const k_scales[3] = { "100%", "125%", "150%" };
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.55f), .w = ig_pct(100.0f) }) {
                IG_TEXT_BIND(app->ex_mc_insp_body, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                });
                IG_COL(&(ig_col_t){ .gap = ig_rem(0.24f), .w = ig_pct(100.0f) }) {
                    IG_TEXT("Display Scale", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                    IG_SEGMENTED(&(ig_segmented_t){
                        .labels = k_scales, .count = 3u, .active = rt->mon_scale_sig,
                        .a11y_label = "Display scaling factor",
                        .on_change = ex_mc_on_mon_scale, .ud = rt,
                    });
                }
                IG_TOGGLE_SWITCH(&(ig_switch_t){
                    .label     = "VRR / Adaptive Sync",
                    .sublabel  = "Sync panel refresh to frame pacing",
                    .checked   = rt->mon_vrr_sig,
                    .on_change = ex_mc_on_mon_vrr,
                    .ud        = rt,
                });
            }
        } else if (sel_kind == 2) {
            /* 3. RAM Node Inspector (32 GB DDR5 — live sorted Top Memory Consumers!) */
            uint32_t order[EX_MC_APP_COUNT];
            float    mibs[EX_MC_APP_COUNT];
            for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
                order[i] = i;
                mibs[i]  = ex_mc_app_live_ram_mib(rt, i);
            }
            for (uint32_t i = 1u; i < EX_MC_APP_COUNT; i++) {
                uint32_t k = order[i];
                float km = mibs[k];
                uint32_t j = i;
                while (j > 0u && mibs[order[j - 1u]] < km) {
                    order[j] = order[j - 1u];
                    j--;
                }
                order[j] = k;
            }
            float max_mib = mibs[order[0]] > 1.0f ? mibs[order[0]] : 1.0f;

            IG_COL(&(ig_col_t){ .gap = ig_rem(0.45f), .w = ig_pct(100.0f) }) {
                IG_TEXT_BIND(app->ex_mc_insp_body, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                });
                IG_TEXT("Top Memory Consumers", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true,
                });
                for (uint32_t r = 0u; r < EX_MC_APP_COUNT; r++) {
                    uint32_t ai = order[r];
                    float frac = ig_clampf(mibs[ai] / max_mib, 0.08f, 1.0f);
                    char mem_lbl[24], a11y[96];
                    if (mibs[ai] >= 1024.0f) {
                        snprintf(mem_lbl, sizeof(mem_lbl), "%.2f GiB", (double)(mibs[ai] / 1024.0f));
                    } else {
                        snprintf(mem_lbl, sizeof(mem_lbl), "%.0f MiB", (double)mibs[ai]);
                    }
                    snprintf(a11y, sizeof(a11y), "Inspect %s memory details", k_mc_apps[ai].name);

                    ig_node_t row = ig_build_box(ctx, &(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.24f),
                                    .pad = ig_pad_xy_rem(0.55f, 0.42f),
                                    .w = ig_pct(100.0f), .min_h = ig_rem(2.50f),
                                    .cursor = IG_CURSOR_POINTER },
                        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                                    .border_w = 0.0f, .radius_rem = 0.50f,
                                    .elev = IG_ELEV_1, .inner_rim = 0.14f },
                        .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = a11y,
                    });
                    IG_INTO(row) {
                        IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                              .gap = ig_rem(0.35f), .w = ig_pct(100.0f) }) {
                            IG_TEXT(k_mc_apps[ai].name, &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
                                .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                            });
                            IG_TEXT(mem_lbl, &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                                .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .no_shrink = true, .non_selectable = true,
                            });
                        }
                        ig_node_t bar = ex_mc_mount_bar(ctx);
                        if (ig_node_is_alive(ctx, bar)) {
                            ig_style_t bst = *ig_node_get_style(ctx, bar);
                            bst.bg_kind        = IG_BG_SOLID;
                            bst.bg_tok         = (app->ex_mc_app_gpu[ai] == 0) ? IG_TOK_SUCCESS_FG : IG_TOK_ACCENT;
                            bst.use_paint_frac = true;
                            bst.paint_w_frac   = frac;
                            bst.paint_h_frac   = 1.0f;
                            ig_node_set_style(ctx, bar, &bst);
                        }
                    }
                    ex_mc_select_ud_t *su = (ex_mc_select_ud_t *)ig_scope_alloc(ctx, sizeof(ex_mc_select_ud_t));
                    if (su) {
                        su->rt = rt; su->app = app; su->kind = 0; su->idx = (int32_t)ai;
                        ig_a11y_set_states(ctx, row, IG_A11Y_STATE_FOCUSABLE, true);
                        ig_node_on(ctx, row, IG_EV_CLICK,    false, ex_mc_on_node_click, su);
                        ig_node_on(ctx, row, IG_EV_KEY_DOWN, false, ex_mc_on_node_key,   su);
                    }
                }
            }
        } else if (sel_kind == 1) {
            /* 4. CPU Core Group Inspector (CCD 0 / CCD 1 — pinned apps + 1-click migrate!) */
            int32_t ci  = (hw_idx == 1) ? 1 : 0;
            int32_t dst = 1 - ci;
            char btn_lbl[24];
            snprintf(btn_lbl, sizeof(btn_lbl), "Move to CCD %d", dst);

            IG_COL(&(ig_col_t){ .gap = ig_rem(0.45f), .w = ig_pct(100.0f) }) {
                IG_TEXT_BIND(app->ex_mc_insp_body, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                });
                IG_TEXT("Pinned Workloads", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true,
                });
                uint32_t pinned_cnt = 0u;
                for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
                    if (app->ex_mc_app_ccd[i] != ci) continue;
                    pinned_cnt++;
                    char load_lbl[16], a11y[96];
                    snprintf(load_lbl, sizeof(load_lbl), "%.0f%% CPU", (double)k_mc_apps[i].cpu_load_pct);
                    snprintf(a11y, sizeof(a11y), "Move %s to CCD %d", k_mc_apps[i].name, dst);
                    ex_mc_migrate_ud_t *mu = (ex_mc_migrate_ud_t *)ig_scope_alloc(ctx, sizeof(ex_mc_migrate_ud_t));
                    if (mu) { mu->rt = rt; mu->app_idx = i; mu->dst_ccd = dst; }

                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.32f),
                                    .pad = ig_pad_xy_rem(0.55f, 0.45f), .w = ig_pct(100.0f) },
                        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                                    .border_w = 0.0f, .radius_rem = 0.50f,
                                    .elev = IG_ELEV_1, .inner_rim = 0.14f },
                    }) {
                        IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                              .gap = ig_rem(0.30f), .w = ig_pct(100.0f) }) {
                            IG_TEXT(k_mc_apps[i].name, &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
                                .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                            });
                            IG_TEXT(load_lbl, &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                                .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .no_shrink = true, .non_selectable = true,
                            });
                        }
                        IG_BUTTON(&(ig_btn_t){
                            .label      = btn_lbl,
                            .a11y_label = a11y,
                            .variant    = IG_BTN_TINTED,
                            .on_click   = ex_mc_on_migrate_ccd,
                            .ud         = mu,
                        });
                    }
                }
                if (pinned_cnt == 0u) {
                    IG_TEXT("No apps pinned to this CCD. Drag any app card onto this Core Group to pin it.", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true,
                    });
                }
            }
        } else {
            /* 5. App Node Inspector (GPU Target, CPU Affinity, Game Mode, Post-FX, Remember Rule) */
            static const char *const k_gpu_opts[2] = { "RTX 5060", "Radeon 610M" };
            static const char *const k_ccd_opts[3] = { "CCD 0", "CCD 1", "Auto" };
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.50f), .w = ig_pct(100.0f) }) {
                IG_COL(&(ig_col_t){ .gap = ig_rem(0.22f), .w = ig_pct(100.0f) }) {
                    IG_TEXT("GPU Target", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                    IG_SEGMENTED(&(ig_segmented_t){
                        .labels = k_gpu_opts, .count = 2u, .active = app->ex_mc_gpu_sel,
                        .a11y_label = "Assign app GPU target",
                        .on_change = ex_mc_on_gpu_change, .ud = rt,
                    });
                }
                IG_COL(&(ig_col_t){ .gap = ig_rem(0.22f), .w = ig_pct(100.0f) }) {
                    IG_TEXT("CPU Affinity", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true });
                    IG_SEGMENTED(&(ig_segmented_t){
                        .labels = k_ccd_opts, .count = 3u, .active = app->ex_mc_ccd_sel,
                        .a11y_label = "Assign app CPU affinity",
                        .on_change = ex_mc_on_ccd_change, .ud = rt,
                    });
                }
                IG_TOGGLE_SWITCH(&(ig_switch_t){
                    .label     = "Game Mode",
                    .sublabel  = "Direct Bypass & low-latency pacing",
                    .checked   = rt->app_game_mode_sig,
                    .on_change = ex_mc_on_app_game_mode,
                    .ud        = rt,
                });
                IG_TOGGLE_SWITCH(&(ig_switch_t){
                    .label     = "Post-FX",
                    .sublabel  = "Linear-light shader pass (+48 MiB)",
                    .checked   = rt->app_post_fx_sig,
                    .on_change = ex_mc_on_app_post_fx,
                    .ud        = rt,
                });
                IG_TOGGLE_SWITCH(&(ig_switch_t){
                    .label     = "Remember Rule",
                    .sublabel  = "Persist GPU & CCD rule on launch",
                    .checked   = rt->app_remember_sig,
                    .on_change = ex_mc_on_app_remember,
                    .ud        = rt,
                });
            }
        }
    }
}

static void ex_mc_mount_overview_and_smooth(ig_ctx_t *ctx, site_app_t *app, ex_mc_ws_t *ws, bool docked_rail) {
    (void)docked_rail;

    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .align_y = IG_START,
                        .gap = ig_rem(0.90f), .w = ig_pct(100.0f) },
        }) {
            /* Top: SYSTEM OVERVIEW + Selected Per-Node Inspector */
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.62f), .w = ig_pct(100.0f) }) {
                IG_TEXT("SYSTEM OVERVIEW", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true });

                /* Callout 1: Direct Bypass Active */
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.25f), .pad = ig_pad_xy_rem(0.75f, 0.65f),
                                .w = ig_pct(100.0f), .no_shrink = true },
                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.65f,
                                .elev = IG_ELEV_1, .inner_rim = 0.14f },
                }) {
                    ws->ov_bypass_box = ig_builder_parent(ctx);
                    ws->ov_bypass_title = IG_TEXT_BIND(app->ex_mc_bypass_title, &(ig_text_t){
                        .role = IG_TYPE_BODY, .fg_tok = IG_TOK_SUCCESS_FG, .wrap = true,
                    });
                    IG_TEXT_BIND(app->ex_mc_bypass_desc, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                    });
                }

                /* Callout 2: N Apps Saving Gaming GPU */
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.25f), .pad = ig_pad_xy_rem(0.75f, 0.65f),
                                .w = ig_pct(100.0f), .no_shrink = true },
                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.65f,
                                .elev = IG_ELEV_1, .inner_rim = 0.14f },
                }) {
                    ws->ov_saving_box = ig_builder_parent(ctx);
                    ws->ov_saving_title = IG_TEXT_BIND(app->ex_mc_saving_title, &(ig_text_t){
                        .role = IG_TYPE_BODY, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true,
                    });
                    IG_TEXT_BIND(app->ex_mc_saving_desc, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                    });
                }

                /* Live Hardware & App Routing Inspector (per-node reactive controls!) */
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.50f), .pad = ig_pad_xy_rem(0.75f, 0.68f),
                                .w = ig_pct(100.0f), .no_shrink = true },
                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.65f,
                                .elev = IG_ELEV_1, .inner_rim = 0.14f },
                    .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Selected hardware and app routing inspector",
                }) {
                    IG_TEXT_BIND(app->ex_mc_insp_kicker, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true,
                    });
                    IG_TEXT_BIND(app->ex_mc_insp_name, &(ig_text_t){
                        .role = IG_TYPE_H3, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true,
                    });
                    IG_TEXT_BIND(app->ex_mc_insp_meta, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true, .wrap = true,
                    });

                    IG_REACTIVE_SLOT(ws->rt->insp_slot_sig, ex_mc_mount_inspector_slot, ws->rt);
                }
            }

            /* Bottom: LIVE GPU / CPU LOAD TELEMETRY (Multi-Series IG_CHART with Hover Crosshair) */
            IG_COL(&(ig_col_t){ .gap = ig_rem(0.32f), .w = ig_pct(100.0f) }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.50f), .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER, .wrap = true, .w = ig_pct(100.0f) }) {
                    IG_TEXT("LIVE GPU & CPU TELEMETRY", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true });
                    IG_TEXT("RTX 5060 / CCD 0", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG, .monospace = true });
                }
                IG_TEXT_BIND(app->ex_mc_smooth_stats, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .monospace = true, .wrap = true,
                });
                static const char *const k_mc_ticks[8] = { "7s", "6s", "5s", "4s", "3s", "2s", "1s", "Now" };
                ig_chart_series_t mc_series[2] = {
                    { "RTX 5060", ws->rt->chart_gpu, 8u, IG_TONE_SUCCESS, ig_rgba(0, 0, 0, 0), false },
                    { "CCD 0",    ws->rt->chart_cpu, 8u, IG_TONE_ACCENT,  ig_rgba(0, 0, 0, 0), false },
                };
                IG_CHART(&(ig_chart_t){
                    .series        = mc_series,
                    .series_count  = 2u,
                    .x_labels      = k_mc_ticks,
                    .x_label_count = 8u,
                    .mode          = IG_CHART_AREA,
                    .version_sig   = ws->rt->chart_ver_sig,
                    .y_unit        = "%",
                    .fixed_range   = true,
                    .y_min         = 0.0f,
                    .y_max         = 100.0f,
                    .y_ticks       = 3u,
                    .hide_legend   = true,
                    .h             = ig_rem(7.8f),
                    .a11y_label    = "RTX 5060 GPU and CCD 0 CPU load telemetry chart",
                });
            }
        }
    }
}

static void ex_mc_mount_legend(ig_ctx_t *ctx, ex_mc_ws_t *ws) {
    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_ROW(&(ig_row_t){ .gap = ig_rem(1.10f), .wrap = true, .align_y = IG_CENTER, .w = ig_pct(100.0f) }) {
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .align_y = IG_CENTER }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .w = ig_rem(0.46f), .h = ig_rem(0.46f), .no_shrink = true },
                    .style  = { .bg_tok = IG_TOK_DANGER_FG, .radius_rem = 0.25f },
                }) { ws->leg_dot_bypass = ig_builder_parent(ctx); }
                IG_TEXT("Game / Direct Bypass", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY });
            }
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .align_y = IG_CENTER }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .w = ig_rem(0.46f), .h = ig_rem(0.46f), .no_shrink = true },
                    .style  = { .bg_tok = IG_TOK_SUCCESS_FG, .radius_rem = 0.25f },
                }) { ws->leg_dot_dgpu = ig_builder_parent(ctx); }
                IG_TEXT("Gaming GPU", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY });
            }
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .align_y = IG_CENTER }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .w = ig_rem(0.46f), .h = ig_rem(0.46f), .no_shrink = true },
                    .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.25f },
                }) { ws->leg_dot_apu = ig_builder_parent(ctx); }
                IG_TEXT("Integrated GPU", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY });
            }
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.35f), .align_y = IG_CENTER }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .w = ig_rem(0.75f), .h = ig_rem(0.18f), .no_shrink = true },
                    .style  = { .bg_tok = IG_TOK_WARNING_FG, .radius_rem = 0.10f },
                }) { ws->leg_dot_cross = ig_builder_parent(ctx); }
                IG_TEXT("Cross-GPU Offload", &(ig_text_t){ .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY });
            }
        }
    }
}

static ig_node_t ex_mc_add_abs_vec(ig_ctx_t *ctx, ig_node_t parent) {
    ig_node_t v = ig_node_create(ctx, IG_NODE_VECTOR);
    ig_node_append(ctx, parent, v);
    ig_layout_in_t li = ig_layout_in_default();
    li.pos     = IG_POS_ABSOLUTE;
    li.inset_x = ig_px(0.0f);
    li.inset_y = ig_px(0.0f);
    li.width   = ig_pct(100.0f);
    li.height  = ig_pct(100.0f);
    ig_node_set_layout(ctx, v, &li);
    ig_node_set_pointer_events(ctx, v, IG_PE_NONE);
    return v;
}

static void ex_mc_mount_4col_graph(ig_ctx_t *ctx, site_app_t *app, ex_mc_ws_t *ws, bool medium_tracks) {
    ws->has_ribbons = true;
    const char *cols = medium_tracks
        ? "minmax(8.5rem, 0.76fr) 1.30rem minmax(12.0rem, 1.44fr) 1.55rem minmax(10.8rem, 1.06fr) 1.30rem minmax(8.5rem, 0.80fr)"
        : "minmax(8.8rem, 0.76fr) 1.50rem minmax(12.6rem, 1.48fr) 1.85rem minmax(10.8rem, 1.00fr) 1.50rem minmax(9.0rem, 0.84fr)";

    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        /* 7-Track Connected Topology Grid (4 hardware columns + 3 geometry-anchored Bezier channels) */
        IG_GRID(&(ig_grid_t){
            .cols = cols,
            .gap_x = ig_px(0.0f), .gap_y = ig_rem(0.45f),
        }) {
            /* Col 1: Processor & Memory */
            ex_mc_mount_proc_col(ctx, app, ws, true, false);

            /* Channel 1: CPU -> Apps Purple Bezier Ribbons (dim layer + spotlight hi layer) */
            IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .h = ig_pct(100.0f) } }) {
                ws->chan_cpu    = ig_builder_parent(ctx);
                ws->rib_cpu_dim = ex_mc_add_abs_vec(ctx, ws->chan_cpu);
                ws->rib_cpu_hi  = ex_mc_add_abs_vec(ctx, ws->chan_cpu);
            }

            /* Col 2: Open Apps */
            ex_mc_mount_apps_col(ctx, app, ws, true);

            /* Channel 2: Apps -> Graphics Multi-Color Bezier Ribbons (dim layers beneath spotlight hi layers) */
            IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .h = ig_pct(100.0f) } }) {
                ws->chan_gpu       = ig_builder_parent(ctx);
                ws->rib_gpu_cy_dim = ex_mc_add_abs_vec(ctx, ws->chan_gpu);
                ws->rib_gpu_am_dim = ex_mc_add_abs_vec(ctx, ws->chan_gpu);
                ws->rib_gpu_gr_dim = ex_mc_add_abs_vec(ctx, ws->chan_gpu);
                ws->rib_gpu_cr_dim = ex_mc_add_abs_vec(ctx, ws->chan_gpu);
                ws->rib_gpu_cy_hi  = ex_mc_add_abs_vec(ctx, ws->chan_gpu);
                ws->rib_gpu_am_hi  = ex_mc_add_abs_vec(ctx, ws->chan_gpu);
                ws->rib_gpu_gr_hi  = ex_mc_add_abs_vec(ctx, ws->chan_gpu);
                ws->rib_gpu_cr_hi  = ex_mc_add_abs_vec(ctx, ws->chan_gpu);
            }

            /* Col 3: Graphics */
            ex_mc_mount_gpu_col(ctx, app, ws, true, false);

            /* Channel 3: Graphics -> Monitors Solid & Dashed Bezier Ribbons (dim + hi layers) */
            IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .h = ig_pct(100.0f) } }) {
                ws->chan_mon          = ig_builder_parent(ctx);
                ws->rib_mon_cross_dim = ex_mc_add_abs_vec(ctx, ws->chan_mon);
                ws->rib_mon_apu_dim   = ex_mc_add_abs_vec(ctx, ws->chan_mon);
                ws->rib_mon_dgpu_dim  = ex_mc_add_abs_vec(ctx, ws->chan_mon);
                ws->rib_mon_cross_hi  = ex_mc_add_abs_vec(ctx, ws->chan_mon);
                ws->rib_mon_apu_hi    = ex_mc_add_abs_vec(ctx, ws->chan_mon);
                ws->rib_mon_dgpu_hi   = ex_mc_add_abs_vec(ctx, ws->chan_mon);
            }

            /* Col 4: Monitors */
            ex_mc_mount_monitors_col(ctx, ws, true, false);
        }
    }

    /* Wire post-layout observers so ribbons lock 100% to live card geometry across any height, font, or filter */
    ig_node_on_layout(ctx, ws->chan_cpu,  ex_mc_on_topo_layout, ws);
    ig_node_on_layout(ctx, ws->chan_gpu,  ex_mc_on_topo_layout, ws);
    ig_node_on_layout(ctx, ws->chan_mon,  ex_mc_on_topo_layout, ws);
    ig_node_on_layout(ctx, ws->card_ccd1, ex_mc_on_topo_layout, ws);
    ig_node_on_layout(ctx, ws->card_ccd2, ex_mc_on_topo_layout, ws);
    ig_node_on_layout(ctx, ws->card_rtx,  ex_mc_on_topo_layout, ws);
    ig_node_on_layout(ctx, ws->card_apu,  ex_mc_on_topo_layout, ws);
    ig_node_on_layout(ctx, ws->card_ext,  ex_mc_on_topo_layout, ws);
    ig_node_on_layout(ctx, ws->card_int,  ex_mc_on_topo_layout, ws);
    for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
        ig_node_on_layout(ctx, ws->app_cards[i], ex_mc_on_topo_layout, ws);
    }
}
#endif /* IGNI_FLAGSHIP_SITE_EX_TOPO_VIEWS_H */
