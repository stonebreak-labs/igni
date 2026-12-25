#ifndef IGNI_FLAGSHIP_SITE_EX_MUSIC_MOUNT_H
#define IGNI_FLAGSHIP_SITE_EX_MUSIC_MOUNT_H

/* ---- Modular Mount Helpers (<= 110 lines each, 0 FUNCTION_TOO_LARGE) ---- */

static void ex_swamp_init_keymap(ig_ctx_t *ctx, ex_swamp_rt_t *rt) {
    rt->keymap = ig_keymap_create(ctx, rt->app->win);
    if (!rt->keymap) return;
    ig_keymap_add(rt->keymap, &(ig_cmd_spec_t){
        .id = EX_SWAMP_CMD_PLAY, .category = "Music Player", .label = "Play / Pause",
        .chord = "P", .icon = IG_ICON_PLAY, .on_exec = ex_swamp_on_cmd, .ud = rt,
    });
    ig_keymap_add(rt->keymap, &(ig_cmd_spec_t){
        .id = EX_SWAMP_CMD_NEXT, .category = "Music Player", .label = "Next Track",
        .chord = "N", .icon = IG_ICON_SKIP_NEXT, .on_exec = ex_swamp_on_cmd, .ud = rt,
    });
    ig_keymap_add(rt->keymap, &(ig_cmd_spec_t){
        .id = EX_SWAMP_CMD_QUEUE, .category = "Music Player", .label = "Toggle Play Queue",
        .chord = "Q", .icon = IG_ICON_QUEUE, .on_exec = ex_swamp_on_cmd, .ud = rt,
    });
    ig_keymap_add(rt->keymap, &(ig_cmd_spec_t){
        .id = EX_SWAMP_CMD_LYRICS, .category = "Music Player", .label = "Toggle Synced Lyrics",
        .chord = "L", .icon = IG_ICON_LYRICS, .on_exec = ex_swamp_on_cmd, .ud = rt,
    });
    ig_keymap_add(rt->keymap, &(ig_cmd_spec_t){
        .id = EX_SWAMP_CMD_RADIO, .category = "Music Player", .label = "Start Track Radio",
        .chord = "R", .icon = IG_ICON_RADIO, .on_exec = ex_swamp_on_cmd, .ud = rt,
    });
    ig_keymap_sync_palette(rt->keymap);
}

static void ex_swamp_mount_topbar(ig_ctx_t *ctx, ex_swamp_rt_t *rt) {
    site_app_t *app = rt->app;
    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                        .w = ig_pct(100.0f), .wrap = true, .gap = ig_rem(0.45f),
                        .pad = ig_pad_xy_rem(0.85f, 0.48f), .no_shrink = true },
        }) {
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .gap = ig_rem(0.45f), .align_y = IG_CENTER,
                            .w = ig_grow(1.0f), .min_w = ig_px(0.0f) },
            }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .w = ig_rem(0.50f), .h = ig_rem(0.50f), .no_shrink = true },
                    .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.25f },
                }) {}
                IG_TEXT("MUSIC PLAYER", &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
                    .heading_level = 1u, .no_shrink = true,
                });
                IG_TEXT_BIND(app->ex_swamp_viz_txt, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                    .overflow = IG_TEXT_ELLIPSIS, .fixed_box = true, .no_shrink = true,
                    .show_from_bp = IG_FROM_BP(IG_BP_SM),
                });
                IG_BOX(&(ig_box_t){
                    .layout = { .w = ig_grow(1.0f), .min_w = ig_px(0.0f), .max_w = ig_rem(16.0f),
                                .show_from_bp = IG_FROM_BP(IG_BP_MD) },
                }) {
                    IG_TEXT_BIND(rt->radio_status_sig, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_ACCENT_FG,
                        .overflow = IG_TEXT_ELLIPSIS,
                    });
                }
            }
            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.38f), .align_y = IG_CENTER }) {
                IG_ICON_BUTTON(&(ig_icon_btn_t){
                    .icon = IG_ICON_LAYERS, .shape = IG_BTN_CIRCLE, .size_rem = 2.15f,
                    .variant = IG_BTN_SURFACE, .active_sig = app->ex_swamp_coverflow,
                    .a11y_label = "Toggle CD Wheel and Cover Flow view",
                    .tooltip = "Switch CD Wheel / Cover Flow",
                    .on_click = ex_swamp_on_toggle_coverflow, .ud = rt,
                });
                IG_ICON_BUTTON(&(ig_icon_btn_t){
                    .icon = IG_ICON_SPARKLES, .shape = IG_BTN_CIRCLE, .size_rem = 2.15f,
                    .variant = IG_BTN_SURFACE,
                    .a11y_label = "Open music player quick actions",
                    .tooltip = "Command Palette (Ctrl+K)",
                    .on_click = ex_swamp_on_quick_actions, .ud = rt,
                });
            }
        }
    }
}

static void ex_swamp_art_menu_play(ig_ctx_t *ctx, void *ud)  { ex_swamp_on_cmd(ctx, EX_SWAMP_CMD_PLAY, ud); }
static void ex_swamp_art_menu_radio(ig_ctx_t *ctx, void *ud) { ex_swamp_on_cmd(ctx, EX_SWAMP_CMD_RADIO, ud); }
static void ex_swamp_art_menu_fav(ig_ctx_t *ctx, void *ud) {
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    if (rt && rt->app) ex_swamp_toggle_fav_track(ctx, rt, ig_sig_get_i32(ctx, rt->app->ex_swamp_track));
}

static void ex_swamp_mount_cd_stage(ig_ctx_t *ctx, ex_swamp_rt_t *rt, int32_t init_ti) {
    const ig_menu_item_t art_menu[3] = {
        { .label = "Play Now",          .shortcut = "P", .icon = IG_ICON_PLAY,  .on_select = ex_swamp_art_menu_play,  .ud = rt },
        { .label = "Start Track Radio", .shortcut = "R", .icon = IG_ICON_RADIO, .on_select = ex_swamp_art_menu_radio, .ud = rt },
        { .label = "Toggle Favorite",                    .icon = IG_ICON_HEART, .on_select = ex_swamp_art_menu_fav,   .ud = rt },
    };
    float init_ap[IG_SHADER_MAX_PARAMS];
    site_viz_pack_art_xfade(1.0f, init_ap);

    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER,
                        .gap = ig_rem(0.62f), .w = ig_pct(100.0f) },
        }) {
            rt->cd_stage = ig_builder_parent(ctx);
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_rem(9.4f), .h = ig_rem(9.4f), .clip_overflow = true },
                .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.65f,
                            .elev = IG_ELEV_3, .inner_rim = 0.14f },
                .menu_items = art_menu, .menu_count = 3u,
                .tooltip = "Right-click for Play, Track Radio & Favorite",
                .a11y_label = "Active track album artwork",
            }) {
                rt->art_box = ig_builder_parent(ctx);
                rt->art_canvas = IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){
                    .shader              = rt->viz_shader,
                    .image               = rt->album_imgs[init_ti],
                    .image_b             = rt->album_imgs[init_ti],
                    .position            = IG_POS_ABSOLUTE,
                    .inset_left          = ig_px(0.0f),
                    .inset_top           = ig_px(0.0f),
                    .w                   = ig_pct(100.0f),
                    .h                   = ig_pct(100.0f),
                    .radius_rem          = 0.65f,
                    .animate_sig         = rt->art_xfade_anim,
                    .on_frame            = ex_swamp_on_art_xfade_frame,
                    .on_frame_ud         = rt,
                    .initial_params      = init_ap,
                    .initial_param_count = IG_SHADER_MAX_PARAMS,
                    .decorative          = true,
                });
            }

            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.50f), .align_x = IG_CENTER, .align_y = IG_CENTER, .wrap = true }) {
                static const char *const k_slot_a11y[EX_SWAMP_TRACK_COUNT] = {
                    "Select previous-2 disc in CD wheel", "Select previous disc in CD wheel",
                    "Active center disc in CD wheel", "Select next disc in CD wheel",
                    "Select next-2 disc in CD wheel",
                };
                for (uint32_t d = 0u; d < EX_SWAMP_TRACK_COUNT; d++) {
                    ex_swamp_slot_ud_t *su = (ex_swamp_slot_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(ex_swamp_slot_ud_t));
                    if (!su) continue;
                    su->rt  = rt;
                    su->idx = (int32_t)d;
                    float drem = (d == 2u) ? 2.85f : ((d == 1u || d == 3u) ? 2.35f : 2.05f);
                    ig_node_t db = ig_build_box(ctx, &(ig_box_t){
                        .layout = { .w = ig_rem(drem), .h = ig_rem(drem), .clip_overflow = true },
                        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 1.50f,
                                    .elev = IG_ELEV_1, .inner_rim = 0.14f },
                        .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = k_slot_a11y[d],
                        .interactive = true, .on_click = ex_swamp_on_wheel_slot_click, .ud = su,
                    });
                    rt->disc_btns[d] = db;
                    rt->disc_l0[d]   = ex_mc_add_abs_vec(ctx, db);
                    rt->disc_l1[d]   = ex_mc_add_abs_vec(ctx, db);
                    rt->disc_l2[d]   = ex_mc_add_abs_vec(ctx, db);
                }
            }
        }
    }
}

static void ex_swamp_mount_showcase_stage(ig_ctx_t *ctx, ex_swamp_rt_t *rt, int32_t init_ti) {
    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER, .align_y = IG_CENTER,
                        .w = ig_pct(100.0f), .max_w = ig_rem(34.0f),
                        .h = ig_rem(12.5f), .clip_overflow = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.65f, .elev = IG_ELEV_2,
                        .inner_rim = 0.14f, .backdrop_blur = 14.0f },
        }) {
            rt->showcase_stage = ig_builder_parent(ctx);
            rt->showcase_shader = IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){
                .shader      = rt->viz_shader,
                .position    = IG_POS_ABSOLUTE,
                .inset_left  = ig_px(0.0f),
                .inset_top   = ig_px(0.0f),
                .w           = ig_pct(100.0f),
                .h           = ig_pct(100.0f),
                .radius_rem  = 0.65f,
                .a11y_label  = "Showcase GPU Audio Visualizer (click to cycle Spectrum, Waveform, Radial)",
                .on_click    = ex_swamp_on_cycle_stage_viz,
                .on_click_ud = rt,
            });
            IG_BOX(&(ig_box_t){
                .layout = { .w = ig_rem(5.4f), .h = ig_rem(5.4f), .clip_overflow = true },
                .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_BORDER_STRONG,
                            .border_w = 1.5f, .radius_rem = 2.7f, .elev = IG_ELEV_3,
                            .pointer_events = IG_PE_NONE },
            }) {
                rt->radial_disc = ig_builder_parent(ctx);
                rt->radial_img_node = IG_IMAGE(rt->album_imgs[init_ti], &(ig_image_spec_t){
                    .w = ig_pct(100.0f), .h = ig_pct(100.0f), .fit = IG_FIT_COVER,
                    .radius_rem = 2.7f, .pointer_events = IG_PE_NONE, .decorative = true,
                });
            }
        }
    }
}

static void ex_swamp_mount_transport(ig_ctx_t *ctx, ex_swamp_rt_t *rt) {
    site_app_t *app = rt->app;
    char tip_play[48], tip_next[48], tip_radio[48];
    ig_keymap_format_tooltip(rt->keymap, EX_SWAMP_CMD_PLAY,  tip_play,  sizeof(tip_play));
    ig_keymap_format_tooltip(rt->keymap, EX_SWAMP_CMD_NEXT,  tip_next,  sizeof(tip_next));
    ig_keymap_format_tooltip(rt->keymap, EX_SWAMP_CMD_RADIO, tip_radio, sizeof(tip_radio));

    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.18f), .align_x = IG_CENTER, .w = ig_pct(100.0f) }) {
            IG_TEXT_BIND(app->ex_swamp_title_txt, &(ig_text_t){
                .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true, .fixed_box = true,
            });
            IG_TEXT_BIND(app->ex_swamp_artist_txt, &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true, .fixed_box = true,
            });
        }

        /* Sleek IG_SLIDER_SLIM Seek Bar with .buffered_sig + .on_input / .on_commit */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.24f),
                        .w = ig_pct(100.0f), .max_w = ig_rem(34.0f) },
        }) {
            IG_SLIDER(&(ig_slider_t){
                .a11y_label   = "Playback seek scrubber",
                .variant      = IG_SLIDER_SLIM,
                .w            = ig_pct(100.0f),
                .value        = rt->seek_frac_sig,
                .buffered_sig = rt->seek_buf_sig,
                .min_val      = 0.0f, .max_val = 1.0f, .step = 0.04f,
                .on_input     = ex_swamp_on_seek_input,
                .on_commit    = ex_swamp_on_seek_commit,
                .ud           = rt,
            });
            IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                .gap = ig_rem(0.40f), .wrap = true, .w = ig_pct(100.0f) }) {
                IG_TEXT_BIND(app->ex_swamp_cur_txt, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                    .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .fixed_box = true,
                });
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.32f), .align_y = IG_CENTER }) {
                    IG_BOX(&(ig_box_t){
                        .layout = { .pad = ig_pad_xy_rem(0.46f, 0.14f), .align_y = IG_CENTER },
                        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.50f,
                                    .elev = IG_ELEV_1, .inner_rim = 0.14f },
                    }) {
                        rt->codec_pill = ig_builder_parent(ctx);
                        rt->codec_txt  = IG_TEXT_BIND(app->ex_swamp_codec_txt, &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
                            .overflow = IG_TEXT_ELLIPSIS, .fixed_box = true,
                        });
                    }
                    IG_BOX(&(ig_box_t){
                        .layout = { .pad = ig_pad_xy_rem(0.46f, 0.14f), .align_y = IG_CENTER },
                        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .radius_rem = 0.50f,
                                    .elev = IG_ELEV_1, .inner_rim = 0.14f },
                    }) {
                        rt->offline_pill = ig_builder_parent(ctx);
                        rt->offline_txt  = IG_TEXT("OFFLINE", &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_SUCCESS_FG,
                        });
                    }
                }
                IG_TEXT_BIND(app->ex_swamp_dur_txt, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                    .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .fixed_box = true,
                });
            }
        }

        /* Circular IG_BTN_CIRCLE Media Transport Controls */
        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.65f), .align_x = IG_CENTER, .align_y = IG_CENTER, .wrap = true }) {
            IG_ICON_BUTTON(&(ig_icon_btn_t){
                .icon = IG_ICON_SHUFFLE, .shape = IG_BTN_CIRCLE, .size_rem = 2.25f,
                .variant = IG_BTN_SURFACE, .active_sig = app->ex_swamp_shuffle,
                .a11y_label = "Toggle shuffle playback", .tooltip = "Shuffle",
                .on_click = ex_swamp_on_shuffle, .ud = rt,
            });
            IG_ICON_BUTTON(&(ig_icon_btn_t){
                .icon = IG_ICON_SKIP_PREV, .shape = IG_BTN_CIRCLE, .size_rem = 2.25f,
                .variant = IG_BTN_SURFACE, .a11y_label = "Previous track", .tooltip = "Previous Track",
                .on_click = ex_swamp_on_prev, .ud = rt,
            });
            IG_ICON_BUTTON(&(ig_icon_btn_t){
                .icon_sig = rt->play_icon_sig, .shape = IG_BTN_CIRCLE, .size_rem = 3.0f, .icon_rem = 1.30f,
                .variant = IG_BTN_SOLID, .tone = IG_TONE_ACCENT,
                .a11y_label = "Play or pause music playback", .tooltip = tip_play,
                .on_click = ex_swamp_on_play_toggle, .ud = rt,
            });
            IG_ICON_BUTTON(&(ig_icon_btn_t){
                .icon = IG_ICON_SKIP_NEXT, .shape = IG_BTN_CIRCLE, .size_rem = 2.25f,
                .variant = IG_BTN_SURFACE, .a11y_label = "Next track", .tooltip = tip_next,
                .on_click = ex_swamp_on_next, .ud = rt,
            });
            IG_ICON_BUTTON(&(ig_icon_btn_t){
                .icon = IG_ICON_REPEAT, .shape = IG_BTN_CIRCLE, .size_rem = 2.25f,
                .variant = IG_BTN_SURFACE, .active_sig = app->ex_swamp_repeat,
                .a11y_label = "Toggle repeat track", .tooltip = "Repeat Track",
                .on_click = ex_swamp_on_repeat, .ud = rt,
            });
        }

        /* Slim Volume Slider + Mute, Track Radio & Favorite Circle Buttons */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.50f),
                        .w = ig_pct(100.0f), .max_w = ig_rem(34.0f) },
        }) {
            IG_ICON_BUTTON(&(ig_icon_btn_t){
                .icon_sig = rt->vol_icon_sig, .shape = IG_BTN_CIRCLE, .size_rem = 2.0f,
                .variant = IG_BTN_GHOST, .a11y_label = "Mute or unmute volume", .tooltip = "Mute / Unmute",
                .on_click = ex_swamp_on_mute_toggle, .ud = rt,
            });
            IG_SLIDER(&(ig_slider_t){
                .a11y_label = "Master volume slider",
                .variant    = IG_SLIDER_SLIM,
                .w          = ig_grow(1.0f),
                .value      = app->ex_swamp_vol,
                .min_val    = 0.0f, .max_val = 1.0f, .step = 0.05f,
                .on_input   = ex_swamp_on_vol_input,
                .ud         = rt,
            });
            IG_TEXT_BIND(app->ex_swamp_vol_txt, &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .no_shrink = true, .fixed_box = true,
            });
            IG_ICON_BUTTON(&(ig_icon_btn_t){
                .icon = IG_ICON_RADIO, .shape = IG_BTN_CIRCLE, .size_rem = 2.15f,
                .variant = IG_BTN_SURFACE, .active_sig = rt->radio_active_sig,
                .a11y_label = "Start track radio from active track", .tooltip = tip_radio,
                .on_click = ex_swamp_on_radio_btn, .ud = rt,
            });
            IG_ICON_BUTTON(&(ig_icon_btn_t){
                .icon_sig = rt->heart_icon_sig, .shape = IG_BTN_CIRCLE, .size_rem = 2.15f,
                .variant = IG_BTN_SURFACE, .active_sig = rt->heart_active_sig,
                .a11y_label = "Like current track", .tooltip = "Favorite Track",
                .on_click = ex_swamp_on_like_cur, .ud = rt,
            });
        }
    }
}

static void ex_swamp_mount_dock(ig_ctx_t *ctx, ex_swamp_rt_t *rt) {
    char tip_q[48], tip_l[48];
    ig_keymap_format_tooltip(rt->keymap, EX_SWAMP_CMD_QUEUE,  tip_q, sizeof(tip_q));
    ig_keymap_format_tooltip(rt->keymap, EX_SWAMP_CMD_LYRICS, tip_l, sizeof(tip_l));
    static const char *const k_dock_lbls[5] = { "EQ", "Sleep", "Output", "Queue", "Lyrics" };
    static const char *const k_dock_a11y[5] = {
        "Toggle EQ equalizer drawer", "Toggle Sleep timer drawer",
        "Toggle Audio Output drawer", "Toggle Play Queue drawer",
        "Toggle Synced Lyrics drawer"
    };
    static const ig_icon_t k_dock_icons[5] = {
        IG_ICON_SLIDERS, IG_ICON_MOON, IG_ICON_VOLUME, IG_ICON_QUEUE, IG_ICON_LYRICS
    };
    const char *dock_tips[5] = { "3-Band Parametric EQ", "Sleep Timer", "Audio Output", tip_q, tip_l };

    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER,
                        .w = ig_pct(100.0f), .no_shrink = true,
                        .pad = ig_pad_xy_rem(0.65f, 0.45f) },
            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .elev = IG_ELEV_1, .inner_rim = 0.14f },
            .role   = IG_A11Y_ROLE_TOOLBAR, .a11y_label = "Music player utility drawers",
        }) {
            IG_BOX(&(ig_box_t){ .layout = { .w = ig_pct(100.0f), .max_w = ig_rem(35.0f) } }) {
                IG_GRID(&(ig_grid_t){ .cols = "repeat(auto-fit, minmax(6.2rem, 1fr))", .gap = ig_rem(0.38f) }) {
                    for (uint32_t k = 0u; k < 5u; k++) {
                        ex_swamp_slot_ud_t *ku = (ex_swamp_slot_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(ex_swamp_slot_ud_t));
                        if (!ku) continue;
                        ku->rt  = rt;
                        ku->idx = (int32_t)(k + 1u);
                        ig_node_t db = ig_build_box(ctx, &(ig_box_t){
                            .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                                        .gap = ig_rem(0.32f), .pad = ig_pad_xy_rem(0.50f, 0.40f),
                                        .w = ig_pct(100.0f), .min_h = ig_rem(2.15f) },
                            .style  = { .bg_tok = IG_TOK_SURFACE_POPOVER, .radius_rem = 0.50f,
                                        .elev = IG_ELEV_1, .inner_rim = 0.14f, .backdrop_blur = 14.0f },
                            .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = k_dock_a11y[k],
                            .tooltip = dock_tips[k], .interactive = true,
                            .on_click = ex_swamp_on_drawer_toggle, .ud = ku,
                        });
                        IG_INTO(db) {
                            IG_BOX(&(ig_box_t){
                                .layout = { .align_x = IG_CENTER, .align_y = IG_CENTER, .no_shrink = true,
                                            .show_from_bp = IG_FROM_BP(IG_BP_SM) },
                            }) {
                                IG_ICON(k_dock_icons[k], &(ig_icon_spec_t){ .size_rem = 0.85f, .fg_tok = IG_TOK_FG_SECONDARY });
                            }
                            rt->dock_txts[k] = IG_TEXT(k_dock_lbls[k], &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
                                .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                            });
                        }
                        rt->dock_btns[k] = db;
                    }
                }
            }
        }
    }
}

static void ex_swamp_init_rt(ig_ctx_t *ctx, site_app_t *app, ex_swamp_rt_t *rt, int32_t init_ti) {
    rt->app              = app;
    rt->viz_shader       = site_music_viz_register(ctx);
    rt->last_sim_track   = init_ti;
    rt->prev_art_track   = init_ti;
    rt->art_xfade_t      = 1.0f;
    rt->art_xfade_anim   = ig_sig_bool(ctx, false);
    rt->play_pos_sec     = ig_sig_get_f32(ctx, app->ex_swamp_pos_sec);
    rt->last_disp_sec    = (int)rt->play_pos_sec;
    rt->prev_vol_unmuted = ig_sig_get_f32(ctx, app->ex_swamp_vol);
    if (rt->prev_vol_unmuted < 0.05f) rt->prev_vol_unmuted = 0.72f;

    float dur  = k_swamp_tracks[init_ti].dur_sec;
    float frac = ig_clampf(dur > 0.0f ? rt->play_pos_sec / dur : 0.0f, 0.0f, 1.0f);
    rt->seek_frac_sig    = ig_sig_f32(ctx, frac);
    rt->seek_buf_sig     = ig_sig_f32(ctx, ig_clampf(frac + 0.28f, 0.34f, 1.0f));
    rt->play_icon_sig    = ig_sig_i32(ctx, (int32_t)(ig_sig_get_bool(ctx, app->ex_swamp_playing) ? IG_ICON_PAUSE : IG_ICON_PLAY));
    rt->vol_icon_sig     = ig_sig_i32(ctx, (int32_t)IG_ICON_VOLUME);
    rt->radio_active_sig = ig_sig_bool(ctx, false);
    rt->radio_status_sig = ig_sig_str(ctx, "");
    rt->mix_title_sig    = ig_sig_str(ctx, "Late Night Mix");
    rt->queue_ver_sig    = ig_sig_i32(ctx, 1);
    rt->queue_meta_sig   = ig_sig_str(ctx, "5 tracks \xC2\xB7 Drag or Alt+Up/Down");
    int32_t init_drw     = ig_sig_get_i32(ctx, app->ex_swamp_drawer);
    rt->drawer_open_sig  = ig_sig_bool(ctx, init_drw >= 1 && init_drw <= 5);
    site_viz_init_frozen_pose(&rt->sim, init_ti, 1.0f);

    for (uint32_t i = 0u; i < EX_SWAMP_TRACK_COUNT; i++) {
        rt->album_imgs[i]            = site_art_create_album_cover(ctx, (int32_t)i);
        rt->queue_order[i]           = (int32_t)i;
        rt->track_fav[i]             = ((int32_t)i == init_ti && ig_sig_get_i32(ctx, app->ex_swamp_liked) == 1);
        rt->track_sel_sigs[i]        = ig_sig_bool(ctx, (int32_t)i == init_ti);
        rt->track_fav_icon_sigs[i]   = ig_sig_i32(ctx, (int32_t)(rt->track_fav[i] ? IG_ICON_HEART_FILL : IG_ICON_HEART));
        rt->track_fav_active_sigs[i] = ig_sig_bool(ctx, rt->track_fav[i]);
    }
    rt->heart_icon_sig   = ig_sig_i32(ctx, (int32_t)(rt->track_fav[init_ti] ? IG_ICON_HEART_FILL : IG_ICON_HEART));
    rt->heart_active_sig = ig_sig_bool(ctx, rt->track_fav[init_ti]);
    ex_swamp_init_keymap(ctx, rt);
}

static void ex_mount_swampbox(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ex_cleanup_all_timers(app);
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(ex_swamp_rt_t));
    if (!rt) return;

    int32_t init_ti = ig_sig_get_i32(ctx, app->ex_swamp_track);
    if (init_ti < 0 || (uint32_t)init_ti >= EX_SWAMP_TRACK_COUNT) init_ti = 0;
    ex_swamp_init_rt(ctx, app, rt, init_ti);

    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .fill = true, .w = ig_pct(100.0f), .h = ig_grow(1.0f),
                        .clip_overflow = true, .portal_root = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Full-Bleed Desktop Music Player",
        }) {
            rt->canvas = ig_builder_parent(ctx);

            /* Background Layer 0: Declarative .pos = IG_POS_ABSOLUTE blurred GPU artwork */
            rt->backdrop_img = IG_IMAGE(rt->album_imgs[init_ti], &(ig_image_spec_t){
                .pos = IG_POS_ABSOLUTE, .inset = ig_pad_px(0.0f),
                .w = ig_pct(100.0f), .h = ig_pct(100.0f),
                .fit = IG_FIT_COVER, .dimmed = true, .blur_px = 28.0f,
                .saturation = 1.25f, .has_saturation = true,
                .pointer_events = IG_PE_NONE, .decorative = true,
            });

            /* Background Layer 1: Full-Bleed GPU Ambient Audio Visualizer (0% idle when paused) */
            rt->ambient_shader = IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){
                .shader = rt->viz_shader, .position = IG_POS_ABSOLUTE,
                .inset_left = ig_px(0.0f), .inset_top = ig_px(0.0f),
                .w = ig_pct(100.0f), .h = ig_pct(100.0f), .z_index = 0,
                .animate_sig = app->ex_swamp_playing,
                .on_frame = ex_swamp_on_frame, .on_frame_ud = rt, .decorative = true,
            });

            ex_swamp_mount_topbar(ctx, rt);

            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER,
                            .w = ig_pct(100.0f), .h = ig_grow(1.0f), .min_h = ig_px(0.0f),
                            .pad = ig_pad_xy_rem(0.75f, 0.35f),
                            .scroll_y = true, .clip_overflow = true, .auto_gutter = true },
            }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER, .gap = ig_rem(0.62f),
                                .w = ig_pct(100.0f), .max_w = ig_rem(38.0f), .pad = ig_pad_xy_rem(0.20f, 0.30f) },
                }) {
                    static const char *const k_stage_lbls[2]  = { "CD Wheel", "Visualizer" };
                    static const char *const k_viz_wide[4]    = { "Spectrum", "Waveform", "Radial", "Off" };
                    static const char *const k_viz_compact[4] = { "Spec", "Wave", "Radial", "Off" };
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_x = IG_CENTER, .align_y = IG_CENTER, .wrap = true }) {
                        IG_SEGMENTED(&(ig_segmented_t){
                            .labels = k_stage_lbls, .count = 2u, .active = app->ex_swamp_stage_mode,
                            .a11y_label = "Switch player stage between CD Wheel and GPU Visualizer",
                        });
                        IG_BOX(&(ig_box_t){ .layout = { .show_from_bp = IG_FROM_BP(IG_BP_MD) } }) {
                            IG_SEGMENTED(&(ig_segmented_t){
                                .labels = k_viz_wide, .count = 4u, .active = app->ex_swamp_viz_mode,
                                .a11y_label = "Select GPU visualizer mode (Spectrum, Waveform, Radial, Off)",
                            });
                        }
                        IG_BOX(&(ig_box_t){ .layout = { .show_until_bp = IG_UNTIL_BP(IG_BP_SM) } }) {
                            IG_SEGMENTED(&(ig_segmented_t){
                                .labels = k_viz_compact, .count = 4u, .active = app->ex_swamp_viz_mode,
                                .a11y_label = "Select GPU visualizer mode compact",
                            });
                        }
                    }
                    ex_swamp_mount_cd_stage(ctx, rt, init_ti);
                    ex_swamp_mount_showcase_stage(ctx, rt, init_ti);
                    ex_swamp_mount_transport(ctx, rt);
                }
            }

            ex_swamp_mount_dock(ctx, rt);

            IG_DRAWER(&(ig_drawer_t){ .title = "Audio Controls", .open = rt->drawer_open_sig, .width = ig_rem(22.0f) }) {
                rt->drawer_dlg = ig_node_parent(ctx, ig_builder_parent(ctx));
                IG_REACTIVE_SLOT(app->ex_swamp_drawer, ex_swamp_mount_drawer_slot, rt);
            }
        }
    }

    (void)ig_effect_create(ctx, ex_swamp_drawer_close_watch, rt);
    (void)ig_effect_create(ctx, ex_swamp_sync_effect, rt);
}

#endif /* IGNI_FLAGSHIP_SITE_EX_MUSIC_MOUNT_H */
