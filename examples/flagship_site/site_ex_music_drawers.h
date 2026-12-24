#ifndef IGNI_FLAGSHIP_SITE_EX_MUSIC_DRAWERS_H
#define IGNI_FLAGSHIP_SITE_EX_MUSIC_DRAWERS_H

static void ex_swamp_sync_effect(ig_ctx_t *ctx, void *ud) {
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    if (!rt || !rt->app) return;
    site_app_t *app = rt->app;

    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    int32_t ti     = ig_sig_get_i32(ctx, app->ex_swamp_track);
    if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
    bool    play   = ig_sig_get_bool(ctx, app->ex_swamp_playing);
    float   pos    = ig_sig_get_f32(ctx, app->ex_swamp_pos_sec);
    float   vol    = ig_sig_get_f32(ctx, app->ex_swamp_vol);
    bool    shuf   = ig_sig_get_bool(ctx, app->ex_swamp_shuffle);
    bool    rep    = ig_sig_get_bool(ctx, app->ex_swamp_repeat);
    int32_t liked  = ig_sig_get_i32(ctx, app->ex_swamp_liked);
    int32_t vmode  = ig_sig_get_i32(ctx, app->ex_swamp_viz_mode);
    int32_t smode  = ig_sig_get_i32(ctx, app->ex_swamp_stage_mode);
    bool    cf     = ig_sig_get_bool(ctx, app->ex_swamp_coverflow);
    int32_t drw    = ig_sig_get_i32(ctx, app->ex_swamp_drawer);

    if (fabsf(pos - rt->play_pos_sec) > 0.75f || !play) {
        rt->play_pos_sec  = pos;
        rt->last_disp_sec = (int)pos;
    }
    if (!play && ti != rt->last_sim_track) {
        rt->last_sim_track = ti;
        site_viz_init_frozen_pose(&rt->sim, ti, 1.0f);
    }

    const ig_theme_t  *th  = ig_ctx_theme(ctx);
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    if (!th || !tok) return;

    ig_rgba_t acc  = ex_swamp_track_accent(th, ti);
    ig_rgba_t sec  = ex_swamp_track_secondary(th, ti);
    ig_rgba_t none = ig_rgba(0.0f, 0.0f, 0.0f, 0.0f);

    /* 1. Full-bleed atmospheric radial backdrop gradient */
    ig_rgba_t eff_canvas_bg = ig_rgba_mix(tok->surface_base, acc, th->is_dark ? 0.30f : 0.14f);
    if (ig_node_is_alive(ctx, rt->canvas)) {
        ig_style_t st = *ig_node_get_style(ctx, rt->canvas);
        st.bg_kind         = IG_BG_RADIAL_GRAD;
        st.grad_angle_deg  = 160.0f;
        st.grad_stop_count = 3u;
        st.grad_stops[0]   = (ig_grad_stop_t){ eff_canvas_bg, 0.0f };
        st.grad_stops[1]   = (ig_grad_stop_t){
            ig_rgba_mix(tok->surface_base, sec, th->is_dark ? 0.14f : 0.06f), 0.55f
        };
        st.grad_stops[2]   = (ig_grad_stop_t){ tok->surface_base, 1.0f };
        ig_node_set_style(ctx, rt->canvas, &st);
    }

    /* 2. Real Custom GPU Audio Visualizer (Ambient Backdrop + Showcase Stage + Radial Disc) */
    if (ig_node_is_alive(ctx, rt->cd_stage)) {
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->cd_stage);
        ig_display_t want = (smode == 0) ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE;
        if (li.display != want) { li.display = want; ig_node_set_layout(ctx, rt->cd_stage, &li); }
    }
    if (ig_node_is_alive(ctx, rt->showcase_stage)) {
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->showcase_stage);
        ig_display_t want = (smode == 1) ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE;
        if (li.display != want) { li.display = want; ig_node_set_layout(ctx, rt->showcase_stage, &li); }
    }
    if (ig_node_is_alive(ctx, rt->radial_disc)) {
        bool show_rad = (smode == 1 && vmode == 2);
        ig_layout_in_t li = *ig_node_get_layout(ctx, rt->radial_disc);
        ig_display_t want = show_rad ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE;
        if (li.display != want) { li.display = want; ig_node_set_layout(ctx, rt->radial_disc, &li); }
        ig_style_t st = *ig_node_get_style(ctx, rt->radial_disc);
        st.border_tok      = IG_TOK_NONE;
        st.border_color    = ig_rgba_a(tok->fg_primary, th->is_dark ? 0.32f : 0.24f);
        st.border_w        = 1.5f;
        ig_node_set_style(ctx, rt->radial_disc, &st);
    }
    ex_swamp_push_shader_uniforms(ctx, rt, ti, vmode, smode);

    /* 2b. Hardware Blurred & Tinted GPU Album-Art Backdrop + Crisp Cover Thumbnails (0 layout passes!) */
    ig_image_t cur_art = rt->album_imgs[ti];
    if (ig_node_is_alive(ctx, rt->backdrop_img) && !ig_image_is_null(cur_art)) {
        ig_node_set_image(ctx, rt->backdrop_img, cur_art, ig_rgba(0, 0, 0, 0), IG_FIT_COVER, true);
        ig_rgba_t bd_tint = th->is_dark
                          ? ig_rgba_mix(tok->fg_primary, acc, 0.35f)
                          : ig_rgba_mix(tok->surface_card, acc, 0.28f);
        bd_tint.a = th->is_dark ? 0.26f : 0.14f;
        ig_node_set_image_fx(ctx, rt->backdrop_img, 28.0f, 1.25f, bd_tint);
    }
    if (ig_node_is_alive(ctx, rt->art_img_node) && !ig_image_is_null(cur_art)) {
        ig_node_set_image(ctx, rt->art_img_node, cur_art, ig_rgba(0, 0, 0, 0), IG_FIT_COVER, false);
    }
    if (ig_node_is_alive(ctx, rt->radial_img_node) && !ig_image_is_null(cur_art)) {
        ig_node_set_image(ctx, rt->radial_img_node, cur_art, ig_rgba(0, 0, 0, 0), IG_FIT_COVER, false);
    }

    /* 3. Main Floating Album Cover Art & 5-Disc CD Wheel / Cover Flow */
    if (ig_node_is_alive(ctx, rt->art_box)) {
        ig_style_t st = *ig_node_get_style(ctx, rt->art_box);
        st.bg_kind         = IG_BG_SOLID;
        st.bg_tok          = IG_TOK_SURFACE_CARD;
        st.border_tok      = IG_TOK_NONE;
        st.border_w        = 0.0f;
        st.inner_rim       = 0.14f;
        ig_node_set_style(ctx, rt->art_box, &st);
    }

    /* 3b. Rotating 5-Disc CD Wheel / Cover Flow (active track ALWAYS centered at slot 2!) */
    for (uint32_t slot = 0u; slot < EX_SWAMP_TRACK_COUNT; slot++) {
        int32_t d = (ti + ((int32_t)slot - 2) + (int32_t)EX_SWAMP_TRACK_COUNT) % (int32_t)EX_SWAMP_TRACK_COUNT;
        bool active = (slot == 2u);
        if (ig_node_is_alive(ctx, rt->disc_btns[slot])) {
            ig_rgba_t da = ex_swamp_track_accent(th, d);
            ig_style_t st = *ig_node_get_style(ctx, rt->disc_btns[slot]);
            st.bg_kind      = IG_BG_SOLID;
            st.border_tok   = IG_TOK_NONE;
            st.inner_rim    = 0.14f;
            if (active) {
                st.bg_tok       = IG_TOK_NONE;
                st.bg_color     = ig_rgba_mix(tok->surface_card, da, 0.35f);
                st.border_color = ig_wcag_adapt_fg(acc, eff_canvas_bg, th, 4.0f);
                st.border_w     = 2.5f;
                st.elev         = IG_ELEV_2;
            } else {
                st.bg_tok       = IG_TOK_SURFACE_CARD;
                st.border_w     = 0.0f;
                st.elev         = IG_ELEV_1;
            }
            float rpx       = cf ? ig_rem_px(tok, 0.50f) : ig_rem_px(tok, 2.0f);
            st.radius       = ig_radii_all(rpx);
            st.opacity      = 1.0f;
            ig_node_set_style(ctx, rt->disc_btns[slot], &st);
            ig_a11y_set_states(ctx, rt->disc_btns[slot], IG_A11Y_STATE_SELECTED, active);
        }
        ex_swamp_draw_art_layers(ctx, d, rt->disc_l0[slot], rt->disc_l1[slot], rt->disc_l2[slot], th);
    }

    /* Speaker vector icon */
    if (ig_node_is_alive(ctx, rt->speaker_vec)) {
        ig_path_t sp;
        ig_path_init(&sp, ig_alloc_default());
        ig_path_move_to(&sp, 3.0f, 9.0f);
        ig_path_line_to(&sp, 7.5f, 9.0f);
        ig_path_line_to(&sp, 13.0f, 4.5f);
        ig_path_line_to(&sp, 13.0f, 19.5f);
        ig_path_line_to(&sp, 7.5f, 15.0f);
        ig_path_line_to(&sp, 3.0f, 15.0f);
        ig_path_close(&sp);
        ig_path_arc(&sp, 13.5f, 12.0f, 4.2f, -0.78f, 0.78f, true);
        ig_path_arc(&sp, 13.5f, 12.0f, 7.2f, -0.82f, 0.82f, true);
        ig_node_set_vector(ctx, rt->speaker_vec, sp.cmds, sp.count,
                            none, tok->fg_secondary, 1.8f);
        ig_node_set_vector_viewbox(ctx, rt->speaker_vec, 24.0f, 24.0f);
        ig_path_free(&sp);
    }

    /* 4. Seek Scrubber & Volume Rail (paint-only!) */
    float dur   = k_swamp_tracks[ti].dur_sec;
    float sfrac = ig_clampf(dur > 0.0f ? pos / dur : 0.0f, 0.0f, 1.0f);
    float vfrac = ig_clampf(vol, 0.0f, 1.0f);
    ig_rgba_t bar_col = ig_wcag_adapt_fg(acc, tok->surface_base, th, 3.2f);
    ex_mc_set_bar_paint(ctx, rt->seek_fill, sfrac, bar_col);
    ex_mc_set_bar_paint(ctx, rt->vol_fill,  vfrac, bar_col);
    if (ig_node_is_alive(ctx, rt->seek_thumb)) {
        ig_style_t st = *ig_node_get_style(ctx, rt->seek_thumb);
        st.use_paint_slide = true;
        st.paint_slide_x   = sfrac;
        st.bg_kind         = IG_BG_SOLID;
        st.bg_tok          = IG_TOK_NONE;
        st.bg_color        = tok->fg_primary;
        ig_node_set_style(ctx, rt->seek_thumb, &st);
    }
    if (ig_node_is_alive(ctx, rt->vol_thumb)) {
        ig_style_t st = *ig_node_get_style(ctx, rt->vol_thumb);
        st.use_paint_slide = true;
        st.paint_slide_x   = vfrac;
        st.bg_kind         = IG_BG_SOLID;
        st.bg_tok          = IG_TOK_NONE;
        st.bg_color        = tok->fg_primary;
        ig_node_set_style(ctx, rt->vol_thumb, &st);
    }

    /* 5. Codec & OFFLINE Badges */
    ex_mc_style_tag(ctx, rt->codec_pill,   rt->codec_txt,   th, tok, acc, NULL, true);
    ex_mc_style_tag(ctx, rt->offline_pill, rt->offline_txt, th, tok, th->green, NULL, true);

    /* 6. Bold Circular Accent Play/Pause Button & Transport Toggles */
    if (ig_node_is_alive(ctx, rt->play_btn)) {
        ig_rgba_t pbg = ig_wcag_adapt_fg(acc, tok->surface_base, th, 3.2f);
        ig_style_t st = *ig_node_get_style(ctx, rt->play_btn);
        st.bg_kind      = IG_BG_SOLID;
        st.bg_tok       = IG_TOK_NONE;
        st.bg_color     = pbg;
        st.border_tok   = IG_TOK_NONE;
        st.border_color = pbg;
        st.border_w     = 1.0f;
        ig_node_set_style(ctx, rt->play_btn, &st);
        if (ig_node_is_alive(ctx, rt->play_glyph)) {
            ig_rgba_t on_p = ig_wcag_on_color(pbg);
            ig_path_t gp;
            ig_path_init(&gp, ig_alloc_default());
            if (play) {
                ig_path_rounded_rect(&gp, 6.0f, 5.0f, 4.0f, 14.0f, 1.2f);
                ig_path_rounded_rect(&gp, 14.0f, 5.0f, 4.0f, 14.0f, 1.2f);
            } else {
                ig_path_move_to(&gp, 8.0f, 4.5f);
                ig_path_line_to(&gp, 19.5f, 12.0f);
                ig_path_line_to(&gp, 8.0f, 19.5f);
                ig_path_close(&gp);
            }
            ig_node_set_vector(ctx, rt->play_glyph, gp.cmds, gp.count, on_p, none, 0.0f);
            ig_node_set_vector_viewbox(ctx, rt->play_glyph, 24.0f, 24.0f);
            ig_path_free(&gp);
        }
        ig_a11y_set_states(ctx, rt->play_btn, IG_A11Y_STATE_PRESSED, play);
    }

    ex_mc_style_chrome_pill(ctx, rt->shuffle_btn, IG_NODE_NULL, th, tok, acc, shuf);
    ex_mc_style_chrome_pill(ctx, rt->prev_btn,    IG_NODE_NULL, th, tok, acc, false);
    ex_mc_style_chrome_pill(ctx, rt->next_btn,    IG_NODE_NULL, th, tok, acc, false);
    ex_mc_style_chrome_pill(ctx, rt->repeat_btn,  IG_NODE_NULL, th, tok, acc, rep);
    ex_mc_style_chrome_pill(ctx, rt->like_btn,    IG_NODE_NULL, th, tok, acc, liked == 1);
    ex_mc_style_chrome_pill(ctx, rt->dislike_btn, IG_NODE_NULL, th, tok, th->crimson, liked == -1);
    ex_mc_style_chrome_pill(ctx, rt->cf_btn,      IG_NODE_NULL, th, tok, acc, cf);
    ex_mc_style_chrome_pill(ctx, rt->quick_btn,   IG_NODE_NULL, th, tok, acc, false);
    ex_swamp_draw_media_glyphs(ctx, rt, th, tok, acc, shuf, rep, liked);

    /* 7. Bottom Frosted Utility Dock Buttons + Frosted Kawase Glass Drawer Style */
    for (uint32_t k = 0u; k < 5u; k++) {
        bool open = (drw == (int32_t)(k + 1u));
        ex_mc_style_chrome_pill(ctx, rt->dock_btns[k], rt->dock_txts[k], th, tok, acc, open);
    }
    if (ig_node_is_alive(ctx, rt->drawer_dlg)) {
        ig_style_t dst = *ig_node_get_style(ctx, rt->drawer_dlg);
        dst.bg_kind       = IG_BG_SOLID;
        dst.bg_tok        = IG_TOK_NONE;
        dst.bg_color      = ig_rgba_a(tok->surface_card, th->is_dark ? 0.86f : 0.92f);
        dst.backdrop_blur_px = 20.0f;
        ig_node_set_style(ctx, rt->drawer_dlg, &dst);
    }
}

/* ---- Swampbox Frosted Utility Drawer Contents (EQ / Sleep / Output / Queue / Lyrics) ---- */

typedef struct {
    site_app_t *app;
    ig_node_t  eq_curve;
} ex_swamp_eq_rt_t;

static void ex_swamp_eq_curve_sync(ig_ctx_t *ctx, void *ud) {
    ex_swamp_eq_rt_t *rt = (ex_swamp_eq_rt_t *)ud;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    float bass = ig_sig_get_f32(ctx, rt->app->ex_swamp_eq_bass);
    float mid  = ig_sig_get_f32(ctx, rt->app->ex_swamp_eq_mid);
    float treb = ig_sig_get_f32(ctx, rt->app->ex_swamp_eq_treble);
    int32_t ti = ig_sig_get_i32(ctx, rt->app->ex_swamp_track);
    if (!ig_node_is_alive(ctx, rt->eq_curve)) return;
    const ig_theme_t *th = ig_ctx_theme(ctx);
    ig_rgba_t acc = ex_swamp_track_accent(th, ti);

    ig_path_t p;
    ig_path_init(&p, ig_alloc_default());
    for (uint32_t i = 0u; i <= 36u; i++) {
        float u = (float)i / 36.0f;
        float x = u * 300.0f;
        float g_b = bass * expf(-((u - 0.14f) * (u - 0.14f)) / 0.032f);
        float g_m = mid  * expf(-((u - 0.50f) * (u - 0.50f)) / 0.048f);
        float g_t = treb * expf(-((u - 0.86f) * (u - 0.86f)) / 0.035f);
        float y   = ig_clampf(36.0f - (g_b + g_m + g_t) * 2.1f, 6.0f, 66.0f);
        if (i == 0u) ig_path_move_to(&p, x, y);
        else         ig_path_line_to(&p, x, y);
    }
    ig_node_set_vector(ctx, rt->eq_curve, p.cmds, p.count,
                        ig_rgba(0.0f, 0.0f, 0.0f, 0.0f),
                        ig_wcag_adapt_fg(acc, ig_ctx_tokens(ctx)->surface_card, th, 3.2f), 2.3f);
    ig_node_set_vector_viewbox(ctx, rt->eq_curve, 300.0f, 72.0f);
    ig_path_free(&p);
}

static void ex_swamp_eq_flat(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IG_BATCH(ev->ctx) {
        ig_sig_set_f32(ev->ctx, app->ex_swamp_eq_bass, 0.0f);
        ig_sig_set_f32(ev->ctx, app->ex_swamp_eq_mid, 0.0f);
        ig_sig_set_f32(ev->ctx, app->ex_swamp_eq_treble, 0.0f);
    }
}

static void ex_swamp_eq_warm(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IG_BATCH(ev->ctx) {
        ig_sig_set_f32(ev->ctx, app->ex_swamp_eq_bass, 4.5f);
        ig_sig_set_f32(ev->ctx, app->ex_swamp_eq_mid, 1.5f);
        ig_sig_set_f32(ev->ctx, app->ex_swamp_eq_treble, -2.0f);
    }
}

static void ex_swamp_eq_club(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IG_BATCH(ev->ctx) {
        ig_sig_set_f32(ev->ctx, app->ex_swamp_eq_bass, 7.0f);
        ig_sig_set_f32(ev->ctx, app->ex_swamp_eq_mid, -2.0f);
        ig_sig_set_f32(ev->ctx, app->ex_swamp_eq_treble, 4.0f);
    }
}

typedef struct {
    site_app_t *app;
    float       seek_sec;
} ex_swamp_lyric_ud_t;

static void ex_swamp_on_lyric_click(ig_ev_t *ev, void *ud) {
    ex_swamp_lyric_ud_t *lu = (ex_swamp_lyric_ud_t *)ud;
    if (!lu || !lu->app) return;
    ig_sig_set_f32(ev->ctx, lu->app->ex_swamp_pos_sec, lu->seek_sec);
}

static void ex_swamp_mount_drawer_slot(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t drw = ig_sig_get_i32(ctx, app->ex_swamp_drawer);
    if (drw <= 0 || drw > 5) return;

    static const char *const k_titles[5] = {
        "3-Band Parametric EQ", "Sleep Timer", "Audio Output", "Play Queue", "Synced Lyrics"
    };
    static const char *const k_sleep_opts[4] = { "Off", "15m", "30m", "60m" };
    static const char *const k_out_opts[3] = {
        "PipeWire  -  USB DAC 24-bit", "HDMI Audio", "Built-in Speakers"
    };

    IG_MOUNT(ctx, parent) {
        IG_BOX(&(ig_box_t){
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.65f),
                        .w = ig_pct(100.0f) },
            .role   = IG_A11Y_ROLE_REGION, .a11y_label = k_titles[drw - 1],
        }) {
            IG_TEXT(k_titles[drw - 1], &(ig_text_t){ .role = IG_TYPE_H3, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true });

            if (drw == 1) {
                /* EQ Drawer: Presets + Live Frequency Curve + 3-Band Sliders */
                IG_ROW(&(ig_row_t){ .gap = ig_rem(0.40f), .wrap = true }) {
                    IG_BUTTON(&(ig_btn_t){ .label = "Flat", .a11y_label = "Set EQ preset Flat",
                                             .variant = IG_BTN_SURFACE, .on_click = ex_swamp_eq_flat, .ud = app });
                    IG_BUTTON(&(ig_btn_t){ .label = "Warm", .a11y_label = "Set EQ preset Warm",
                                             .variant = IG_BTN_SURFACE, .on_click = ex_swamp_eq_warm, .ud = app });
                    IG_BUTTON(&(ig_btn_t){ .label = "Club", .a11y_label = "Set EQ preset Club",
                                             .variant = IG_BTN_SURFACE, .on_click = ex_swamp_eq_club, .ud = app });
                }
                IG_BOX(&(ig_box_t){
                    .layout = { .w = ig_pct(100.0f), .h = ig_rem(4.2f), .pad = ig_pad_xy_rem(0.35f, 0.25f) },
                    .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .border_tok = IG_TOK_NONE,
                                .border_w = 0.0f, .radius_rem = 0.65f,
                                .elev = IG_ELEV_1, .inner_rim = 0.14f },
                }) {
                    ex_swamp_eq_rt_t *ert = (ex_swamp_eq_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(ex_swamp_eq_rt_t));
                    if (ert) {
                        ert->app = app;
                        ert->eq_curve = ig_node_create(ctx, IG_NODE_VECTOR);
                        ig_node_append(ctx, ig_builder_parent(ctx), ert->eq_curve);
                        ig_layout_in_t li = ig_layout_in_default();
                        li.width = ig_pct(100.0f); li.height = ig_pct(100.0f);
                        ig_node_set_layout(ctx, ert->eq_curve, &li);
                        ig_node_set_pointer_events(ctx, ert->eq_curve, IG_PE_NONE);
                        ig_effect_create(ctx, ex_swamp_eq_curve_sync, ert);
                    }
                }
                IG_SLIDER(&(ig_slider_t){ .label = "Bass (60 Hz)",    .value = app->ex_swamp_eq_bass,   .min_val = -12.0f, .max_val = 12.0f, .step = 0.5f });
                IG_SLIDER(&(ig_slider_t){ .label = "Mid (1 kHz)",     .value = app->ex_swamp_eq_mid,    .min_val = -12.0f, .max_val = 12.0f, .step = 0.5f });
                IG_SLIDER(&(ig_slider_t){ .label = "Treble (12 kHz)", .value = app->ex_swamp_eq_treble, .min_val = -12.0f, .max_val = 12.0f, .step = 0.5f });
            } else if (drw == 2) {
                /* Sleep Timer Drawer */
                IG_SEGMENTED(&(ig_segmented_t){
                    .labels = k_sleep_opts, .count = 4u, .active = app->ex_swamp_sleep_idx,
                    .a11y_label = "Sleep timer preset",
                });
                IG_TEXT_BIND(app->ex_swamp_sleep_txt, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                });
            } else if (drw == 3) {
                /* Audio Output Drawer */
                IG_RADIO_GROUP(&(ig_radio_group_t){
                    .options = k_out_opts, .count = 3u, .selected = app->ex_swamp_output_idx,
                    .a11y_label = "Audio output device",
                });
                IG_TOGGLE_SWITCH(&(ig_switch_t){
                    .label = "Gapless Crossfade (4s)",
                    .checked = app->ex_swamp_crossfade,
                });
                IG_TOGGLE_SWITCH(&(ig_switch_t){
                    .label = "ReplayGain Loudness Normalization",
                    .checked = app->ex_swamp_loudness,
                });
            } else if (drw == 4) {
                /* Play Queue Drawer */
                int32_t active_ti = ig_sig_get_i32(ctx, app->ex_swamp_track);
                IG_COL(&(ig_col_t){ .gap = ig_rem(0.32f), .w = ig_pct(100.0f) }) {
                    for (uint32_t qi = 0u; qi < EX_SWAMP_TRACK_COUNT; qi++) {
                        ex_swamp_idx_ud_t *qu = (ex_swamp_idx_ud_t *)ig_scope_alloc(ctx, sizeof(ex_swamp_idx_ud_t));
                        if (!qu) continue;
                        qu->app = app;
                        qu->idx = (int32_t)qi;
                        bool cur = ((int32_t)qi == active_ti);
                        char qdur[16], qa11y[96];
                        int dm = (int)k_swamp_tracks[qi].dur_sec / 60;
                        int ds = (int)k_swamp_tracks[qi].dur_sec % 60;
                        snprintf(qdur, sizeof(qdur), "%d:%02d", dm, ds);
                        snprintf(qa11y, sizeof(qa11y), "Play queued track %s", k_swamp_tracks[qi].title);

                        ig_node_t row = ig_build_box(ctx, &(ig_box_t){
                            .layout = { .dir = IG_DIR_ROW, .align_x = IG_SPACE_BETWEEN, .align_y = IG_CENTER,
                                        .gap = ig_rem(0.50f), .pad = ig_pad_xy_rem(0.68f, 0.45f),
                                        .w = ig_pct(100.0f), .min_h = ig_rem(2.35f), .cursor = IG_CURSOR_POINTER },
                            .style  = { .bg_tok = cur ? IG_TOK_SURFACE_TINTED : IG_TOK_SURFACE_CARD,
                                        .border_tok = cur ? IG_TOK_ACCENT : IG_TOK_NONE,
                                        .border_w = cur ? 1.5f : 0.0f, .radius_rem = 0.50f,
                                        .elev = IG_ELEV_1, .inner_rim = 0.14f },
                            .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = qa11y,
                        });
                        IG_INTO(row) {
                            IG_COL(&(ig_col_t){ .gap = ig_rem(0.06f) }) {
                                IG_TEXT(k_swamp_tracks[qi].title, &(ig_text_t){
                                    .role = IG_TYPE_SMALL, .fg_tok = cur ? IG_TOK_ACCENT_FG : IG_TOK_FG_PRIMARY,
                                    .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                                });
                                IG_TEXT(k_swamp_tracks[qi].artist, &(ig_text_t){
                                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY,
                                    .overflow = IG_TEXT_ELLIPSIS, .non_selectable = true,
                                });
                            }
                            IG_TEXT(qdur, &(ig_text_t){
                                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY,
                                .monospace = true, .overflow = IG_TEXT_ELLIPSIS, .no_shrink = true, .non_selectable = true,
                            });
                        }
                        ig_a11y_set_states(ctx, row, IG_A11Y_STATE_FOCUSABLE, true);
                        ig_node_on(ctx, row, IG_EV_CLICK,    false, ex_swamp_on_disc_click, qu);
                        ig_node_on(ctx, row, IG_EV_KEY_DOWN, false, ex_swamp_on_disc_key,   qu);
                    }
                }
            } else if (drw == 5) {
                /* Timed Lyrics Drawer (click any line to seek playback!) */
                int32_t ti = ig_sig_get_i32(ctx, app->ex_swamp_track);
                if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
                IG_COL(&(ig_col_t){ .gap = ig_rem(0.30f), .w = ig_pct(100.0f) }) {
                    for (uint32_t li = 0u; li < 5u; li++) {
                        ex_swamp_lyric_ud_t *lu = (ex_swamp_lyric_ud_t *)ig_scope_alloc(ctx, sizeof(ex_swamp_lyric_ud_t));
                        if (!lu) continue;
                        lu->app      = app;
                        lu->seek_sec = k_swamp_tracks[ti].lyric_sec[li];
                        char la11y[96];
                        snprintf(la11y, sizeof(la11y), "Seek to lyric line %u", li + 1u);

                        ig_node_t lbtn = ig_build_box(ctx, &(ig_box_t){
                            .layout = { .pad = ig_pad_xy_rem(0.65f, 0.42f), .w = ig_pct(100.0f),
                                        .min_h = ig_rem(2.15f), .align_y = IG_CENTER,
                                        .cursor = IG_CURSOR_POINTER },
                            .style  = { .bg_tok = (li == 2u) ? IG_TOK_SURFACE_TINTED : IG_TOK_SURFACE_CARD,
                                        .border_tok = (li == 2u) ? IG_TOK_ACCENT : IG_TOK_NONE,
                                        .border_w = (li == 2u) ? 1.5f : 0.0f, .radius_rem = 0.50f,
                                        .elev = IG_ELEV_1, .inner_rim = 0.14f },
                            .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = la11y,
                        });
                        IG_INTO(lbtn) {
                            IG_TEXT(k_swamp_tracks[ti].lyrics[li], &(ig_text_t){
                                .role = IG_TYPE_SMALL,
                                .fg_tok = (li == 2u) ? IG_TOK_FG_PRIMARY : IG_TOK_FG_SECONDARY,
                                .wrap = true, .non_selectable = true,
                            });
                        }
                        ig_a11y_set_states(ctx, lbtn, IG_A11Y_STATE_FOCUSABLE, true);
                        ig_node_on(ctx, lbtn, IG_EV_CLICK, false, ex_swamp_on_lyric_click, lu);
                    }
                }
            }
        }
    }
}

static void ex_swamp_mount_scrub_bar(ig_ctx_t *ctx, site_app_t *app, bool is_volume,
                                     const char *a11y_label, ig_node_t *out_fill, ig_node_t *out_thumb) {
    ex_swamp_scrub_rt_t *sr = (ex_swamp_scrub_rt_t *)ig_scope_calloc(ctx, 1u, sizeof(ex_swamp_scrub_rt_t));
    if (!sr) return;
    sr->app       = app;
    sr->is_volume = is_volume;

    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        ig_node_t hit = ig_build_box(ctx, &(ig_box_t){
            .layout = { .dir = IG_DIR_ROW, .align_y = IG_CENTER, .w = is_volume ? ig_grow(1.0f) : ig_pct(100.0f),
                        .h = ig_rem(2.0f), .cursor = IG_CURSOR_POINTER },
            .role   = IG_A11Y_ROLE_SLIDER, .a11y_label = a11y_label,
        });
        sr->track_node = hit;
        IG_INTO(hit) {
            /* Visual rail */
            ig_node_t rail = ig_build_box(ctx, &(ig_box_t){
                .layout = { .w = ig_pct(100.0f), .h = ig_rem(0.28f), .clip_overflow = true },
                .style  = { .bg_tok = IG_TOK_BORDER_STRONG, .radius_rem = 0.16f },
            });
            ig_node_set_pointer_events(ctx, rail, IG_PE_NONE);
            IG_INTO(rail) {
                ig_node_t fl = ig_build_box(ctx, &(ig_box_t){
                    .layout = { .w = ig_pct(100.0f), .h = ig_pct(100.0f) },
                    .style  = { .bg_tok = IG_TOK_ACCENT, .radius_rem = 0.16f },
                });
                ig_node_set_pointer_events(ctx, fl, IG_PE_NONE);
                *out_fill = fl;
            }
            /* Paint-only sliding circular thumb */
            ig_node_t thm = ig_build_box(ctx, &(ig_box_t){
                .layout = { .w = ig_rem(0.82f), .h = ig_rem(0.82f) },
                .style  = { .bg_tok = IG_TOK_FG_PRIMARY, .border_tok = IG_TOK_BORDER_STRONG,
                            .border_w = 1.0f, .radius_rem = 0.45f, .elev = IG_ELEV_1 },
            });
            {
                ig_layout_in_t tli = *ig_node_get_layout(ctx, thm);
                tli.pos     = IG_POS_ABSOLUTE;
                tli.inset_x = ig_px(0.0f);
                tli.inset_y = ig_rem(0.59f);
                ig_node_set_layout(ctx, thm, &tli);
            }
            ig_node_set_pointer_events(ctx, thm, IG_PE_NONE);
            *out_thumb = thm;
        }
        ig_a11y_set_states(ctx, hit, IG_A11Y_STATE_FOCUSABLE, true);
        ig_node_on(ctx, hit, IG_EV_POINTER_DOWN, false, ex_swamp_scrub_down, sr);
        ig_node_on(ctx, hit, IG_EV_POINTER_MOVE, false, ex_swamp_scrub_move, sr);
        ig_node_on(ctx, hit, IG_EV_POINTER_UP,   false, ex_swamp_scrub_up,   sr);
        ig_node_on(ctx, hit, IG_EV_KEY_DOWN,     false, ex_swamp_scrub_key,  sr);
    }
}

static ig_node_t ex_swamp_round_icon_btn(ig_ctx_t *ctx, site_app_t *app, ig_icon_t icon,
                                          const char *a11y_label, const char *tooltip, ig_ev_fn on_click) {
    ig_node_t b = ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_rem(2.25f), .h = ig_rem(2.25f),
                    .align_x = IG_CENTER, .align_y = IG_CENTER,
                    .no_shrink = true, .cursor = IG_CURSOR_POINTER },
        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_BORDER_STRONG,
                    .border_w = 1.0f, .radius_rem = 1.15f },
        .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = a11y_label,
    });
    IG_MOUNT(ctx, b) {
        IG_ICON(icon, &(ig_icon_spec_t){ .size_rem = 0.90f, .fg_tok = IG_TOK_FG_PRIMARY });
    }
    ig_a11y_set_states(ctx, b, IG_A11Y_STATE_FOCUSABLE, true);
    ig_node_on(ctx, b, IG_EV_CLICK, false, on_click, app);
    if (tooltip && app && app->tooltips) ig_tooltip_attach(app->tooltips, b, tooltip);
    return b;
}

static ig_node_t ex_swamp_round_vec_btn(ig_ctx_t *ctx, site_app_t *app,
                                         const char *a11y_label, const char *tooltip,
                                         ig_ev_fn on_click, ig_node_t *out_vec) {
    ig_node_t b = ig_build_box(ctx, &(ig_box_t){
        .layout = { .w = ig_rem(2.25f), .h = ig_rem(2.25f),
                    .align_x = IG_CENTER, .align_y = IG_CENTER,
                    .no_shrink = true, .cursor = IG_CURSOR_POINTER },
        .style  = { .bg_tok = IG_TOK_SURFACE_ELEVATED, .border_tok = IG_TOK_BORDER_STRONG,
                    .border_w = 1.0f, .radius_rem = 1.15f },
        .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = a11y_label,
    });
    ig_node_t v = ig_node_create(ctx, IG_NODE_VECTOR);
    ig_node_append(ctx, b, v);
    ig_layout_in_t vli = ig_layout_in_default();
    vli.width  = ig_rem(1.05f);
    vli.height = ig_rem(1.05f);
    ig_node_set_layout(ctx, v, &vli);
    ig_node_set_pointer_events(ctx, v, IG_PE_NONE);
    if (out_vec) *out_vec = v;
    ig_a11y_set_states(ctx, b, IG_A11Y_STATE_FOCUSABLE, true);
    ig_node_on(ctx, b, IG_EV_CLICK, false, on_click, app);
    if (tooltip && app && app->tooltips) ig_tooltip_attach(app->tooltips, b, tooltip);
    return b;
}

#endif /* IGNI_FLAGSHIP_SITE_EX_MUSIC_DRAWERS_H */
