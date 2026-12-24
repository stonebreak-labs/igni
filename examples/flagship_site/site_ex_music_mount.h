#ifndef IGNI_FLAGSHIP_SITE_EX_MUSIC_MOUNT_H
#define IGNI_FLAGSHIP_SITE_EX_MUSIC_MOUNT_H
static void ex_mount_swampbox(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ex_cleanup_all_timers(app);

    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(ex_swamp_rt_t));
    if (!rt) return;
    rt->app             = app;
    rt->viz_shader      = site_music_viz_register(ctx);
    rt->last_sim_track  = ig_sig_get_i32(ctx, app->ex_swamp_track);
    rt->play_pos_sec    = ig_sig_get_f32(ctx, app->ex_swamp_pos_sec);
    rt->last_disp_sec   = (int)rt->play_pos_sec;
    int32_t init_drw    = ig_sig_get_i32(ctx, app->ex_swamp_drawer);
    rt->drawer_open_sig = ig_sig_bool(ctx, init_drw >= 1 && init_drw <= 5);
    site_viz_init_frozen_pose(&rt->sim, rt->last_sim_track, 1.0f);
    for (uint32_t i = 0u; i < EX_SWAMP_TRACK_COUNT; i++) {
        rt->album_imgs[i] = site_art_create_album_cover(ctx, (int32_t)i);
    }

    IG_MOUNT(ctx, parent) {
        /* Clean 3-Band Flex Column (Top Bar | Scrollable Center Stage | Bottom Utility Dock) — ZERO overlap! */
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .fill = true, .w = ig_pct(100.0f), .h = ig_grow(1.0f),
                        .clip_overflow = true, .portal_root = true },
            .style  = { .bg_tok = IG_TOK_SURFACE_BASE },
            .role   = IG_A11Y_ROLE_REGION, .a11y_label = "Full-Bleed Desktop Music Player",
        }) {
            rt->canvas = ig_builder_parent(ctx);
            ig_node_set_portal_root(ctx, rt->canvas, true);

            /* ── Background Layer 0: Hardware Blurred & Tinted GPU Album-Art Backdrop ── */
            rt->backdrop_img = IG_IMAGE(rt->album_imgs[rt->last_sim_track >= 0 && (uint32_t)rt->last_sim_track < EX_SWAMP_TRACK_COUNT ? rt->last_sim_track : 0], &(ig_image_spec_t){
                .w              = ig_pct(100.0f),
                .h              = ig_pct(100.0f),
                .fit            = IG_FIT_COVER,
                .dimmed         = true,
                .blur_px        = 28.0f,
                .saturation     = 1.25f,
                .has_saturation = true,
                .alt            = "Blurred album artwork backdrop",
            });
            if (!ig_node_is_null(rt->backdrop_img)) {
                ig_layout_in_t bli = *ig_node_get_layout(ctx, rt->backdrop_img);
                bli.pos     = IG_POS_ABSOLUTE;
                bli.inset_x = ig_px(0.0f);
                bli.inset_y = ig_px(0.0f);
                ig_node_set_layout(ctx, rt->backdrop_img, &bli);
                ig_node_set_pointer_events(ctx, rt->backdrop_img, IG_PE_NONE);
                ig_a11y_set_role(ctx, rt->backdrop_img, IG_A11Y_ROLE_NONE);
            }

            /* ── Background Layer 1: Full-Bleed GPU Ambient Audio Visualizer (0% idle when paused) ── */
            rt->ambient_shader = IG_SHADER_CANVAS(&(ig_shader_canvas_spec_t){
                .shader      = rt->viz_shader,
                .position    = IG_POS_ABSOLUTE,
                .inset_left  = ig_px(0.0f),
                .inset_top   = ig_px(0.0f),
                .w           = ig_pct(100.0f),
                .h           = ig_pct(100.0f),
                .z_index     = 0,
                .animate_sig = app->ex_swamp_playing,
                .on_frame    = ex_swamp_on_frame,
                .on_frame_ud = rt,
                .decorative  = true,
            });

            /* ── Band 1: Pinned Top Bar (.no_shrink = true) ── */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                            .w = ig_pct(100.0f), .wrap = true, .gap = ig_rem(0.45f),
                            .pad = ig_pad_xy_rem(0.85f, 0.48f), .no_shrink = true },
            }) {
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_y = IG_CENTER }) {
                    IG_BOX(&(ig_box_t){
                        .layout = { .w = ig_rem(0.50f), .h = ig_rem(0.50f), .no_shrink = true },
                        .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.25f },
                    }) {}
                    ig_node_t h1 = IG_TEXT("MUSIC PLAYER", &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
                    });
                    ig_a11y_set_role(ctx, h1, IG_A11Y_ROLE_HEADING);
                    ig_a11y_set_heading_level(ctx, h1, 1u);
                    IG_TEXT_BIND(app->ex_swamp_viz_txt, &(ig_text_t){
                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .fixed_box = true,
                        .show_from_bp = IG_FROM_BP(IG_BP_SM),
                    });
                }
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.38f), .align_y = IG_CENTER }) {
                    rt->cf_btn    = ex_swamp_round_icon_btn(ctx, app, IG_ICON_LAYERS,
                                                            "Toggle CD Wheel and Cover Flow view",
                                                            "Switch CD Wheel / Cover Flow",
                                                            ex_swamp_on_toggle_coverflow);
                    rt->quick_btn = ex_swamp_round_icon_btn(ctx, app, IG_ICON_SPARKLES,
                                                            "Open music player quick actions",
                                                            "Cycle Ambient GPU Visualizer",
                                                            ex_swamp_on_quick_actions);
                }
            }

            /* ── Band 2: Scrollable Center Stage (.h = ig_grow(1.0f), .min_h = 0, scrolls cleanly ABOVE bottom dock!) ── */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER,
                            .w = ig_pct(100.0f), .h = ig_grow(1.0f), .min_h = ig_px(0.0f),
                            .pad = ig_pad_xy_rem(0.75f, 0.35f),
                            .scroll_y = true, .clip_overflow = true, .auto_gutter = true },
            }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER,
                                .gap = ig_rem(0.62f),
                                .w = ig_pct(100.0f), .max_w = ig_rem(38.0f),
                                .pad = ig_pad_xy_rem(0.20f, 0.30f) },
                }) {
                    /* Stage & GPU Visualizer Mode Controls */
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.45f), .align_x = IG_CENTER, .align_y = IG_CENTER, .wrap = true }) {
                        static const char *const k_stage_lbls[2]   = { "CD Wheel", "Visualizer" };
                        static const char *const k_viz_wide[4]     = { "Spectrum", "Waveform", "Radial", "Off" };
                        static const char *const k_viz_compact[4]  = { "Spec", "Wave", "Radial", "Off" };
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

                    /* Stage Option A: Bespoke Album Cover Art + 5-Disc CD Wheel */
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER,
                                    .gap = ig_rem(0.62f), .w = ig_pct(100.0f) },
                    }) {
                        rt->cd_stage = ig_builder_parent(ctx);
                        IG_BOX(&(ig_box_t){
                            .layout = { .w = ig_rem(9.4f), .h = ig_rem(9.4f), .clip_overflow = true },
                            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                        .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_3,
                                        .inner_rim = 0.14f },
                        }) {
                            rt->art_box = ig_builder_parent(ctx);
                            rt->art_img_node = IG_IMAGE(rt->album_imgs[rt->last_sim_track >= 0 && (uint32_t)rt->last_sim_track < EX_SWAMP_TRACK_COUNT ? rt->last_sim_track : 0], &(ig_image_spec_t){
                                .w          = ig_pct(100.0f),
                                .h          = ig_pct(100.0f),
                                .fit        = IG_FIT_COVER,
                                .radius_rem = 0.65f,
                                .alt        = "Active track GPU album artwork",
                            });
                        }

                        /* Interactive 5-Disc Rotating CD Wheel / Cover Flow Strip (slot 2 = active center!) */
                        IG_ROW(&(ig_row_t){ .gap = ig_rem(0.50f),
                                              .align_x = IG_CENTER, .align_y = IG_CENTER, .wrap = true }) {
                            static const char *const k_slot_a11y[EX_SWAMP_TRACK_COUNT] = {
                                "Select previous-2 disc in CD wheel",
                                "Select previous disc in CD wheel",
                                "Active center disc in CD wheel",
                                "Select next disc in CD wheel",
                                "Select next-2 disc in CD wheel",
                            };
                            for (uint32_t d = 0u; d < EX_SWAMP_TRACK_COUNT; d++) {
                                ex_swamp_idx_ud_t *du = (ex_swamp_idx_ud_t *)ig_scope_alloc(ctx, sizeof(ex_swamp_idx_ud_t));
                                if (!du) continue;
                                du->app = app;
                                du->idx = (int32_t)d;
                                float drem = (d == 2u) ? 2.85f : ((d == 1u || d == 3u) ? 2.35f : 2.05f);
                                ig_node_t db = ig_build_box(ctx, &(ig_box_t){
                                    .layout = { .w = ig_rem(drem), .h = ig_rem(drem),
                                                .clip_overflow = true, .cursor = IG_CURSOR_POINTER },
                                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                                .border_w = 0.0f, .radius_rem = 1.50f,
                                                .elev = IG_ELEV_1, .inner_rim = 0.14f },
                                    .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = k_slot_a11y[d],
                                });
                                rt->disc_btns[d] = db;
                                rt->disc_l0[d]   = ex_mc_add_abs_vec(ctx, db);
                                rt->disc_l1[d]   = ex_mc_add_abs_vec(ctx, db);
                                rt->disc_l2[d]   = ex_mc_add_abs_vec(ctx, db);
                                ig_a11y_set_states(ctx, db, IG_A11Y_STATE_FOCUSABLE, true);
                                ig_node_on(ctx, db, IG_EV_CLICK,    false, ex_swamp_on_wheel_slot_click, du);
                                ig_node_on(ctx, db, IG_EV_KEY_DOWN, false, ex_swamp_on_wheel_slot_key,   du);
                            }
                        }
                    }

                    /* Stage Option B: Swampbox Showcase GPU Visualizer Stage (click to cycle modes!) */
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER, .align_y = IG_CENTER,
                                    .w = ig_pct(100.0f), .max_w = ig_rem(34.0f),
                                    .h = ig_rem(12.5f), .clip_overflow = true },
                        .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                    .border_w = 0.0f, .radius_rem = 0.65f, .elev = IG_ELEV_2,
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
                            .on_click_ud = app,
                        });

                        /* Centered spinning circular GPU album art inside Radial Celestial Corona */
                        IG_BOX(&(ig_box_t){
                            .layout = { .w = ig_rem(5.4f), .h = ig_rem(5.4f),
                                        .clip_overflow = true },
                            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_BORDER_STRONG,
                                        .border_w = 1.5f, .radius_rem = 2.7f, .elev = IG_ELEV_3 },
                        }) {
                            rt->radial_disc = ig_builder_parent(ctx);
                            ig_node_set_pointer_events(ctx, rt->radial_disc, IG_PE_NONE);
                            rt->radial_img_node = IG_IMAGE(rt->album_imgs[rt->last_sim_track >= 0 && (uint32_t)rt->last_sim_track < EX_SWAMP_TRACK_COUNT ? rt->last_sim_track : 0], &(ig_image_spec_t){
                                .w          = ig_pct(100.0f),
                                .h          = ig_pct(100.0f),
                                .fit        = IG_FIT_COVER,
                                .radius_rem = 2.7f,
                                .alt        = "Radial spinning GPU album artwork",
                            });
                            if (!ig_node_is_null(rt->radial_img_node)) {
                                ig_node_set_pointer_events(ctx, rt->radial_img_node, IG_PE_NONE);
                            }
                        }
                    }

                    /* Centered Track Title + Artist / Album */
                    IG_COL(&(ig_col_t){ .gap = ig_rem(0.18f), .align_x = IG_CENTER, .w = ig_pct(100.0f) }) {
                        IG_TEXT_BIND(app->ex_swamp_title_txt, &(ig_text_t){
                            .role = IG_TYPE_H2, .fg_tok = IG_TOK_FG_PRIMARY, .wrap = true, .fixed_box = true,
                        });
                        IG_TEXT_BIND(app->ex_swamp_artist_txt, &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true, .fixed_box = true,
                        });
                    }

                    /* Sleek Full-Width Interactive Seek Scrubber + Time & Codec/Offline Pills */
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.24f),
                                    .w = ig_pct(100.0f), .max_w = ig_rem(34.0f) },
                    }) {
                        ex_swamp_mount_scrub_bar(ctx, app, false, "Playback seek scrubber",
                                                 &rt->seek_fill, &rt->seek_thumb);

                        IG_ROW(&(ig_row_t){ .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                              .gap = ig_rem(0.40f), .wrap = true, .w = ig_pct(100.0f) }) {
                            IG_TEXT_BIND(app->ex_swamp_cur_txt, &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                                .monospace = true, .fixed_box = true,
                            });
                            IG_ROW(&(ig_row_t){ .gap = ig_rem(0.32f), .align_y = IG_CENTER }) {
                                IG_BOX(&(ig_box_t){
                                    .layout = { .pad = ig_pad_xy_rem(0.46f, 0.14f), .align_y = IG_CENTER },
                                    .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                                                .border_w = 0.0f, .radius_rem = 0.50f,
                                                .elev = IG_ELEV_1, .inner_rim = 0.14f },
                                }) {
                                    rt->codec_pill = ig_builder_parent(ctx);
                                    rt->codec_txt  = IG_TEXT_BIND(app->ex_swamp_codec_txt, &(ig_text_t){
                                        .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY, .fixed_box = true,
                                    });
                                }
                                IG_BOX(&(ig_box_t){
                                    .layout = { .pad = ig_pad_xy_rem(0.46f, 0.14f), .align_y = IG_CENTER },
                                    .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_NONE,
                                                .border_w = 0.0f, .radius_rem = 0.50f,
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
                                .monospace = true, .fixed_box = true,
                            });
                        }
                    }

                    /* Centered Transport Controls with Legible Vector Glyphs + Desktop Hover Tooltips */
                    IG_ROW(&(ig_row_t){ .gap = ig_rem(0.65f), .align_x = IG_CENTER, .align_y = IG_CENTER, .wrap = true }) {
                        rt->shuffle_btn = ex_swamp_round_vec_btn(ctx, app, "Toggle shuffle playback", "Shuffle", ex_swamp_on_shuffle, &rt->shuffle_vec);
                        rt->prev_btn    = ex_swamp_round_vec_btn(ctx, app, "Previous track",          "Previous Track", ex_swamp_on_prev, &rt->prev_vec);

                        /* Bold Circular Accent Play / Pause Button */
                        ig_node_t pb = ig_build_box(ctx, &(ig_box_t){
                            .layout = { .w = ig_rem(3.0f), .h = ig_rem(3.0f),
                                        .align_x = IG_CENTER, .align_y = IG_CENTER,
                                        .no_shrink = true, .cursor = IG_CURSOR_POINTER },
                            .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 1.55f, .elev = IG_ELEV_2 },
                            .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = "Play or pause music playback",
                        });
                        IG_INTO(pb) {
                            ig_node_t pg = ig_node_create(ctx, IG_NODE_VECTOR);
                            ig_node_append(ctx, pb, pg);
                            ig_layout_in_t gli = ig_layout_in_default();
                            gli.width  = ig_rem(1.25f);
                            gli.height = ig_rem(1.25f);
                            ig_node_set_layout(ctx, pg, &gli);
                            ig_node_set_pointer_events(ctx, pg, IG_PE_NONE);
                            rt->play_glyph = pg;
                        }
                        ig_a11y_set_states(ctx, pb, IG_A11Y_STATE_FOCUSABLE, true);
                        ig_node_on(ctx, pb, IG_EV_CLICK, false, ex_swamp_on_play_toggle, app);
                        if (app->tooltips) ig_tooltip_attach(app->tooltips, pb, "Play / Pause (Space)");
                        rt->play_btn = pb;

                        rt->next_btn   = ex_swamp_round_vec_btn(ctx, app, "Next track",          "Next Track", ex_swamp_on_next, &rt->next_vec);
                        rt->repeat_btn = ex_swamp_round_vec_btn(ctx, app, "Toggle repeat track", "Repeat Track", ex_swamp_on_repeat, &rt->repeat_vec);
                    }

                    /* Clean Volume & Like / Dislike Row */
                    IG_BOX(&(ig_box_t){
                        .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .gap = ig_rem(0.55f),
                                    .w = ig_pct(100.0f), .max_w = ig_rem(34.0f) },
                    }) {
                        ig_node_t spk = ig_node_create(ctx, IG_NODE_VECTOR);
                        ig_node_append(ctx, ig_builder_parent(ctx), spk);
                        ig_layout_in_t sli = ig_layout_in_default();
                        sli.width       = ig_rem(1.05f);
                        sli.height      = ig_rem(1.05f);
                        sli.flex_shrink = 0.0f;
                        ig_node_set_layout(ctx, spk, &sli);
                        ig_node_set_pointer_events(ctx, spk, IG_PE_NONE);
                        rt->speaker_vec = spk;

                        ex_swamp_mount_scrub_bar(ctx, app, true, "Master volume slider",
                                                 &rt->vol_fill, &rt->vol_thumb);
                        IG_TEXT_BIND(app->ex_swamp_vol_txt, &(ig_text_t){
                            .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                            .monospace = true, .no_shrink = true, .fixed_box = true,
                        });
                        rt->dislike_btn = ex_swamp_round_vec_btn(ctx, app, "Dislike current track", "Dislike Track", ex_swamp_on_dislike, &rt->dislike_vec);
                        rt->like_btn    = ex_swamp_round_vec_btn(ctx, app, "Like current track",    "Like Track",    ex_swamp_on_like,    &rt->like_vec);
                    }
                }
            }

            /* ── Band 3: Pinned Bottom Utility Dock (.no_shrink = true, balanced grid — zero orphan on mobile!) ── */
            IG_BOX(&(ig_box_t){
                .layout = { .dir = IG_DIR_COL, .align_x = IG_CENTER,
                            .w = ig_pct(100.0f), .no_shrink = true,
                            .pad = ig_pad_xy_rem(0.65f, 0.45f) },
                .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                            .border_w = 0.0f, .elev = IG_ELEV_1, .inner_rim = 0.14f },
                .role   = IG_A11Y_ROLE_TOOLBAR, .a11y_label = "Music player utility drawers",
            }) {
                IG_BOX(&(ig_box_t){
                    .layout = { .w = ig_pct(100.0f), .max_w = ig_rem(35.0f) },
                }) {
                    IG_GRID(&(ig_grid_t){
                        .cols = "repeat(auto-fit, minmax(6.2rem, 1fr))",
                        .gap  = ig_rem(0.38f),
                    }) {
                        static const char *const k_dock_lbls[5] = { "EQ", "Sleep", "Output", "Queue", "Lyrics" };
                        static const char *const k_dock_a11y[5] = {
                            "Toggle EQ equalizer drawer", "Toggle Sleep timer drawer",
                            "Toggle Audio Output drawer", "Toggle Play Queue drawer",
                            "Toggle Synced Lyrics drawer"
                        };
                        static const ig_icon_t k_dock_icons[5] = {
                            IG_ICON_SLIDERS, IG_ICON_MOON, IG_ICON_SETTINGS, IG_ICON_MENU, IG_ICON_FILE
                        };
                        for (uint32_t k = 0u; k < 5u; k++) {
                            ex_swamp_idx_ud_t *ku = (ex_swamp_idx_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(ex_swamp_idx_ud_t));
                            if (!ku) continue;
                            ku->app      = app;
                            ku->idx      = (int32_t)(k + 1u);
                            ku->open_sig = rt->drawer_open_sig;

                            ig_node_t db = ig_build_box(ctx, &(ig_box_t){
                                .layout = { .dir = IG_DIR_ROW, .align_x = IG_CENTER, .align_y = IG_CENTER,
                                            .gap = ig_rem(0.32f), .pad = ig_pad_xy_rem(0.50f, 0.40f),
                                            .w = ig_pct(100.0f), .min_h = ig_rem(2.15f), .cursor = IG_CURSOR_POINTER },
                                .style  = { .bg_tok = IG_TOK_SURFACE_POPOVER, .border_tok = IG_TOK_NONE,
                                            .border_w = 0.0f, .radius_rem = 0.50f, .elev = IG_ELEV_1,
                                            .inner_rim = 0.14f, .backdrop_blur = 14.0f },
                                .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = k_dock_a11y[k],
                            });
                            IG_INTO(db) {
                                IG_BOX(&(ig_box_t){
                                    .layout = { .align_x = IG_CENTER, .align_y = IG_CENTER, .no_shrink = true,
                                                .show_from_bp = IG_FROM_BP(IG_BP_SM) },
                                }) {
                                    IG_ICON(k_dock_icons[k], &(ig_icon_spec_t){ .size_rem = 0.82f, .fg_tok = IG_TOK_FG_SECONDARY });
                                }
                                rt->dock_txts[k] = IG_TEXT(k_dock_lbls[k], &(ig_text_t){
                                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_PRIMARY,
                                    .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                                });
                            }
                            ig_a11y_set_states(ctx, db, IG_A11Y_STATE_FOCUSABLE, true);
                            ig_node_on(ctx, db, IG_EV_CLICK, false, ex_swamp_on_drawer_toggle, ku);
                            rt->dock_btns[k] = db;
                        }
                    }
                }
            }

            /* ── Bounded Frosted Kawase Glass Utility Drawer (never chops album art or transport!) ── */
            IG_DRAWER(&(ig_drawer_t){
                .title = "Audio Controls",
                .open  = rt->drawer_open_sig,
                .width = ig_rem(22.0f),
            }) {
                ig_node_t body_n = ig_builder_parent(ctx);
                rt->drawer_dlg = ig_node_parent(ctx, body_n);
                IG_REACTIVE_SLOT(app->ex_swamp_drawer, ex_swamp_mount_drawer_slot, app);
            }
        }
    }

    (void)ig_effect_create(ctx, ex_swamp_drawer_close_watch, rt);
    (void)ig_effect_create(ctx, ex_swamp_sync_effect, rt);
}

#endif /* IGNI_FLAGSHIP_SITE_EX_MUSIC_MOUNT_H */
