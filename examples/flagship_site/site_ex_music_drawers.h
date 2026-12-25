#ifndef IGNI_FLAGSHIP_SITE_EX_MUSIC_DRAWERS_H
#define IGNI_FLAGSHIP_SITE_EX_MUSIC_DRAWERS_H

/* ---- Split Paint-Only Reactive Sync Helpers (<= 90 lines each, 0 FUNCTION_TOO_LARGE) ---- */

static void ex_swamp_sync_stage_and_art(ig_ctx_t *ctx, ex_swamp_rt_t *rt,
                                        const ig_theme_t *th, const ig_tokens_t *tok,
                                        int32_t ti, int32_t vmode, int32_t smode,
                                        bool cf, ig_rgba_t acc, ig_rgba_t sec) {
    ig_rgba_t eff_canvas_bg = ig_rgba_mix(tok->surface_base, acc, th->is_dark ? 0.14f : 0.08f);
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

    if (ig_node_is_alive(ctx, rt->cd_stage)) {
        ig_node_set_display(ctx, rt->cd_stage, (smode == 0) ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
    }
    if (ig_node_is_alive(ctx, rt->showcase_stage)) {
        ig_node_set_display(ctx, rt->showcase_stage, (smode == 1) ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
    }
    if (ig_node_is_alive(ctx, rt->radial_disc)) {
        bool show_rad = (smode == 1 && vmode == 2);
        ig_node_set_display(ctx, rt->radial_disc, show_rad ? IG_DISPLAY_FLEX : IG_DISPLAY_NONE);
        ig_style_t st = *ig_node_get_style(ctx, rt->radial_disc);
        st.border_tok   = IG_TOK_NONE;
        st.border_color = ig_rgba_a(tok->fg_primary, th->is_dark ? 0.32f : 0.24f);
        st.border_w     = 1.5f;
        ig_node_set_style(ctx, rt->radial_disc, &st);
    }
    ex_swamp_push_shader_uniforms(ctx, rt, ti, vmode, smode);

    ig_image_t cur_art = rt->album_imgs[ti];
    if (ig_node_is_alive(ctx, rt->backdrop_img) && !ig_image_is_null(cur_art)) {
        ig_node_set_image(ctx, rt->backdrop_img, cur_art, ig_rgba(0, 0, 0, 0), IG_FIT_COVER, true);
        ig_rgba_t bd_tint = th->is_dark
                          ? ig_rgba_mix(tok->fg_primary, acc, 0.35f)
                          : ig_rgba_mix(tok->surface_card, acc, 0.28f);
        bd_tint.a = th->is_dark ? 0.26f : 0.14f;
        ig_node_set_image_fx(ctx, rt->backdrop_img, 28.0f, 1.25f, bd_tint);
    }
    if (ig_node_is_alive(ctx, rt->radial_img_node) && !ig_image_is_null(cur_art)) {
        ig_node_set_image(ctx, rt->radial_img_node, cur_art, ig_rgba(0, 0, 0, 0), IG_FIT_COVER, false);
    }

    for (uint32_t slot = 0u; slot < EX_SWAMP_TRACK_COUNT; slot++) {
        int32_t d = (ti + ((int32_t)slot - 2) + (int32_t)EX_SWAMP_TRACK_COUNT) % (int32_t)EX_SWAMP_TRACK_COUNT;
        bool active = (slot == 2u);
        if (ig_node_is_alive(ctx, rt->disc_btns[slot])) {
            ig_rgba_t da = ex_swamp_track_accent(th, d);
            ig_style_t st = *ig_node_get_style(ctx, rt->disc_btns[slot]);
            st.bg_kind    = IG_BG_SOLID;
            st.border_tok = IG_TOK_NONE;
            st.inner_rim  = 0.14f;
            if (active) {
                st.bg_tok       = IG_TOK_NONE;
                st.bg_color     = ig_rgba_mix(tok->surface_card, da, 0.35f);
                st.border_color = ig_wcag_adapt_fg(acc, eff_canvas_bg, th, 4.0f);
                st.border_w     = 2.5f;
                st.elev         = IG_ELEV_2;
            } else {
                st.bg_tok   = IG_TOK_SURFACE_CARD;
                st.border_w = 0.0f;
                st.elev     = IG_ELEV_1;
            }
            st.radius = ig_radii_all(cf ? ig_rem_px(tok, 0.50f) : ig_rem_px(tok, 2.0f));
            ig_node_set_style(ctx, rt->disc_btns[slot], &st);
            ig_a11y_set_states(ctx, rt->disc_btns[slot], IG_A11Y_STATE_SELECTED, active);
        }
        ex_swamp_draw_art_layers(ctx, d, rt->disc_l0[slot], rt->disc_l1[slot], rt->disc_l2[slot], th);
    }
}

static void ex_swamp_sync_controls(ig_ctx_t *ctx, ex_swamp_rt_t *rt,
                                   const ig_theme_t *th, const ig_tokens_t *tok,
                                   int32_t ti, bool play, float pos, float vol,
                                   int32_t drw, ig_rgba_t acc) {
    float dur   = k_swamp_tracks[ti].dur_sec;
    float sfrac = ig_clampf(dur > 0.0f ? pos / dur : 0.0f, 0.0f, 1.0f);
    ig_icon_t vol_ic = (vol <= 0.01f) ? IG_ICON_VOLUME_MUTE
                     : (vol < 0.45f ? IG_ICON_VOLUME_LOW : IG_ICON_VOLUME);
    IG_UNTRACK(ctx) {
        if (!rt->seek_scrubbing) {
            ig_sig_set_f32(ctx, rt->seek_frac_sig, sfrac);
        }
        ig_sig_set_i32(ctx, rt->play_icon_sig, (int32_t)(play ? IG_ICON_PAUSE : IG_ICON_PLAY));
        ig_sig_set_i32(ctx, rt->vol_icon_sig, (int32_t)vol_ic);
    }

    ex_mc_style_tag(ctx, rt->codec_pill,   rt->codec_txt,   th, tok, acc, NULL, true);
    ex_mc_style_tag(ctx, rt->offline_pill, rt->offline_txt, th, tok, th->green, NULL, true);

    for (uint32_t k = 0u; k < 5u; k++) {
        bool open = (drw == (int32_t)(k + 1u));
        ex_mc_style_chrome_pill(ctx, rt->dock_btns[k], rt->dock_txts[k], th, tok, acc, open);
    }
    if (ig_node_is_alive(ctx, rt->drawer_dlg)) {
        ig_style_t dst = *ig_node_get_style(ctx, rt->drawer_dlg);
        dst.bg_kind          = IG_BG_SOLID;
        dst.bg_tok           = IG_TOK_NONE;
        dst.bg_color         = ig_rgba_a(tok->surface_card, th->is_dark ? 0.86f : 0.92f);
        dst.backdrop_blur_px = 20.0f;
        ig_node_set_style(ctx, rt->drawer_dlg, &dst);
    }
}

static void ex_swamp_sync_effect(ig_ctx_t *ctx, void *ud) {
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    if (!rt || !rt->app) return;
    site_app_t *app = rt->app;

    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    int32_t ti = ig_sig_get_i32(ctx, app->ex_swamp_track);
    if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
    bool    play  = ig_sig_get_bool(ctx, app->ex_swamp_playing);
    float   pos   = ig_sig_get_f32(ctx, app->ex_swamp_pos_sec);
    float   vol   = ig_sig_get_f32(ctx, app->ex_swamp_vol);
    int32_t vmode = ig_sig_get_i32(ctx, app->ex_swamp_viz_mode);
    int32_t smode = ig_sig_get_i32(ctx, app->ex_swamp_stage_mode);
    bool    cf    = ig_sig_get_bool(ctx, app->ex_swamp_coverflow);
    int32_t drw   = ig_sig_get_i32(ctx, app->ex_swamp_drawer);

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

    ig_rgba_t acc = ex_swamp_track_accent(th, ti);
    ig_rgba_t sec = ex_swamp_track_secondary(th, ti);
    ex_swamp_sync_stage_and_art(ctx, rt, th, tok, ti, vmode, smode, cf, acc, sec);
    ex_swamp_sync_controls(ctx, rt, th, tok, ti, play, pos, vol, drw, acc);
}

/* ---- Drawer 1: 3-Band Parametric EQ (IG_SLIDER_SLIM + Live Curve) ---- */

typedef struct {
    site_app_t *app;
    ig_node_t   eq_curve;
} ex_swamp_eq_rt_t;

static void ex_swamp_eq_curve_sync(ig_ctx_t *ctx, void *ud) {
    ex_swamp_eq_rt_t *ert = (ex_swamp_eq_rt_t *)ud;
    (void)ig_sig_get_i32(ctx, ig_theme_signal(ctx));
    float bass = ig_sig_get_f32(ctx, ert->app->ex_swamp_eq_bass);
    float mid  = ig_sig_get_f32(ctx, ert->app->ex_swamp_eq_mid);
    float treb = ig_sig_get_f32(ctx, ert->app->ex_swamp_eq_treble);
    int32_t ti = ig_sig_get_i32(ctx, ert->app->ex_swamp_track);
    if (!ig_node_is_alive(ctx, ert->eq_curve)) return;
    const ig_theme_t *th = ig_ctx_theme(ctx);
    ig_rgba_t acc = ex_swamp_track_accent(th, ti);

    ig_path_t p;
    ig_path_init(&p, ig_alloc_default());
    for (uint32_t i = 0u; i <= 36u; i++) {
        float u = (float)i / 36.0f;
        float x = u * 300.0f;
        float g = bass * expf(-((u - 0.14f) * (u - 0.14f)) / 0.032f)
                + mid  * expf(-((u - 0.50f) * (u - 0.50f)) / 0.048f)
                + treb * expf(-((u - 0.86f) * (u - 0.86f)) / 0.035f);
        float y = ig_clampf(36.0f - g * 2.1f, 6.0f, 66.0f);
        if (i == 0u) ig_path_move_to(&p, x, y);
        else         ig_path_line_to(&p, x, y);
    }
    ig_node_set_vector(ctx, ert->eq_curve, p.cmds, p.count,
                       ig_rgba(0.0f, 0.0f, 0.0f, 0.0f),
                       ig_wcag_adapt_fg(acc, ig_ctx_tokens(ctx)->surface_card, th, 3.2f), 2.3f);
    ig_node_set_vector_viewbox(ctx, ert->eq_curve, 300.0f, 72.0f);
    ig_path_free(&p);
}

static void ex_swamp_eq_preset(ig_ctx_t *ctx, site_app_t *app, float b, float m, float t) {
    IG_BATCH(ctx) {
        ig_sig_set_f32(ctx, app->ex_swamp_eq_bass, b);
        ig_sig_set_f32(ctx, app->ex_swamp_eq_mid, m);
        ig_sig_set_f32(ctx, app->ex_swamp_eq_treble, t);
    }
}

static void ex_swamp_eq_flat(ig_ev_t *ev, void *ud) { ex_swamp_eq_preset(ev->ctx, (site_app_t *)ud, 0.0f, 0.0f, 0.0f); }
static void ex_swamp_eq_warm(ig_ev_t *ev, void *ud) { ex_swamp_eq_preset(ev->ctx, (site_app_t *)ud, 4.5f, 1.5f, -2.0f); }
static void ex_swamp_eq_club(ig_ev_t *ev, void *ud) { ex_swamp_eq_preset(ev->ctx, (site_app_t *)ud, 7.0f, -2.0f, 4.0f); }

static void ex_swamp_mount_eq_drawer(ig_ctx_t *ctx, site_app_t *app) {
    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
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
            .style  = { .bg_tok = IG_TOK_SURFACE_CARD, .radius_rem = 0.65f, .elev = IG_ELEV_1, .inner_rim = 0.14f },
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
        IG_SLIDER(&(ig_slider_t){
            .label = "Bass (60 Hz)", .a11y_label = "EQ Bass 60 Hz gain",
            .variant = IG_SLIDER_SLIM, .show_value = true,
            .value = app->ex_swamp_eq_bass, .min_val = -12.0f, .max_val = 12.0f, .step = 0.5f,
        });
        IG_SLIDER(&(ig_slider_t){
            .label = "Mid (1 kHz)", .a11y_label = "EQ Mid 1 kHz gain",
            .variant = IG_SLIDER_SLIM, .show_value = true,
            .value = app->ex_swamp_eq_mid, .min_val = -12.0f, .max_val = 12.0f, .step = 0.5f,
        });
        IG_SLIDER(&(ig_slider_t){
            .label = "Treble (12 kHz)", .a11y_label = "EQ Treble 12 kHz gain",
            .variant = IG_SLIDER_SLIM, .show_value = true,
            .value = app->ex_swamp_eq_treble, .min_val = -12.0f, .max_val = 12.0f, .step = 0.5f,
        });
    }
}

/* ---- Drawer 4: Keyed IG_DND_LIST + IG_LIST_ITEM + IG_INLINE_EDIT Queue ---- */

static uint32_t ex_swamp_q_count(void *ud) { (void)ud; return EX_SWAMP_TRACK_COUNT; }

static uint64_t ex_swamp_q_key(uint32_t index, void *ud) {
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    int32_t ti = (rt && index < EX_SWAMP_TRACK_COUNT) ? rt->queue_order[index] : (int32_t)index;
    return 100ULL + (uint64_t)ti;
}

static const char *ex_swamp_q_label(uint32_t index, void *ud) {
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    int32_t ti = (rt && index < EX_SWAMP_TRACK_COUNT) ? rt->queue_order[index] : 0;
    if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
    return k_swamp_tracks[ti].title;
}

static void ex_swamp_q_move(ig_ctx_t *ctx, uint32_t from_idx, uint32_t to_idx, void *ud) {
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    if (!rt || from_idx >= EX_SWAMP_TRACK_COUNT || to_idx >= EX_SWAMP_TRACK_COUNT || from_idx == to_idx) return;
    int32_t moved = rt->queue_order[from_idx];
    if (from_idx < to_idx) {
        memmove(&rt->queue_order[from_idx], &rt->queue_order[from_idx + 1u],
                (size_t)(to_idx - from_idx) * sizeof(int32_t));
    } else {
        memmove(&rt->queue_order[to_idx + 1u], &rt->queue_order[to_idx],
                (size_t)(from_idx - to_idx) * sizeof(int32_t));
    }
    rt->queue_order[to_idx] = moved;
    ig_sig_set_i32(ctx, rt->queue_ver_sig, ig_sig_get_i32(ctx, rt->queue_ver_sig) + 1);
    ig_sig_fmt(ctx, rt->queue_meta_sig, "%u tracks \xC2\xB7 Custom Order", (unsigned)EX_SWAMP_TRACK_COUNT);
}

static void ex_swamp_q_play_ev(ig_ev_t *ev, void *ud) {
    ex_swamp_slot_ud_t *su = (ex_swamp_slot_ud_t *)ud;
    if (su && su->rt) ex_swamp_select_track(ev->ctx, su->rt, su->idx);
}

static void ex_swamp_q_fav_ev(ig_ev_t *ev, void *ud) {
    ex_swamp_slot_ud_t *su = (ex_swamp_slot_ud_t *)ud;
    if (su && su->rt) ex_swamp_toggle_fav_track(ev->ctx, su->rt, su->idx);
}

static void ex_swamp_q_radio_ev(ig_ev_t *ev, void *ud) {
    ex_swamp_slot_ud_t *su = (ex_swamp_slot_ud_t *)ud;
    if (su && su->rt) ex_swamp_start_radio(ev->ctx, su->rt, su->idx);
}

static void ex_swamp_menu_play_now(ig_ctx_t *ctx, void *ud) {
    ex_swamp_slot_ud_t *su = (ex_swamp_slot_ud_t *)ud;
    if (su && su->rt) ex_swamp_select_track(ctx, su->rt, su->idx);
}

static void ex_swamp_menu_radio(ig_ctx_t *ctx, void *ud) {
    ex_swamp_slot_ud_t *su = (ex_swamp_slot_ud_t *)ud;
    if (su && su->rt) ex_swamp_start_radio(ctx, su->rt, su->idx);
}

static void ex_swamp_menu_fav(ig_ctx_t *ctx, void *ud) {
    ex_swamp_slot_ud_t *su = (ex_swamp_slot_ud_t *)ud;
    if (su && su->rt) ex_swamp_toggle_fav_track(ctx, su->rt, su->idx);
}

static void ex_swamp_q_mount_leading(ig_ctx_t *ctx, void *ud) {
    ex_swamp_slot_ud_t *su = (ex_swamp_slot_ud_t *)ud;
    if (!su) return;
    if (!ig_node_is_null(su->drag_handle)) {
        ig_node_append(ctx, ig_builder_parent(ctx), su->drag_handle);
    }
}

static void ex_swamp_q_mount_trailing(ig_ctx_t *ctx, void *ud) {
    ex_swamp_slot_ud_t *su = (ex_swamp_slot_ud_t *)ud;
    if (!su || !su->rt) return;
    int32_t ti = su->idx;
    char lbl_p[72], lbl_f[72], lbl_r[72];
    snprintf(lbl_p, sizeof(lbl_p), "Play %s now", k_swamp_tracks[ti].title);
    snprintf(lbl_f, sizeof(lbl_f), "Favorite %s", k_swamp_tracks[ti].title);
    snprintf(lbl_r, sizeof(lbl_r), "Start radio from %s", k_swamp_tracks[ti].title);
    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_ICON_BUTTON(&(ig_icon_btn_t){
            .icon = IG_ICON_PLAY, .a11y_label = lbl_p, .tooltip = "Play Now",
            .variant = IG_BTN_GHOST, .shape = IG_BTN_CIRCLE, .size_rem = 1.65f, .icon_rem = 0.85f,
            .on_click = ex_swamp_q_play_ev, .ud = su,
        });
        IG_ICON_BUTTON(&(ig_icon_btn_t){
            .icon_sig = su->rt->track_fav_icon_sigs[ti],
            .active_sig = su->rt->track_fav_active_sigs[ti],
            .a11y_label = lbl_f, .tooltip = "Toggle Favorite",
            .variant = IG_BTN_GHOST, .shape = IG_BTN_CIRCLE, .size_rem = 1.65f, .icon_rem = 0.85f,
            .on_click = ex_swamp_q_fav_ev, .ud = su,
        });
        IG_ICON_BUTTON(&(ig_icon_btn_t){
            .icon = IG_ICON_RADIO, .a11y_label = lbl_r, .tooltip = "Start Track Radio",
            .variant = IG_BTN_GHOST, .shape = IG_BTN_CIRCLE, .size_rem = 1.65f, .icon_rem = 0.85f,
            .on_click = ex_swamp_q_radio_ev, .ud = su,
        });
    }
}

static void ex_swamp_q_mount_row(ig_ctx_t *ctx, uint64_t key, ig_sig_t index_sig,
                                 ig_node_t drag_handle, void *ud) {
    (void)index_sig;
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    int32_t ti = (key >= 100ULL) ? (int32_t)(key - 100ULL) : 0;
    if (!rt || ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) return;

    ex_swamp_slot_ud_t *su = (ex_swamp_slot_ud_t *)ig_scope_calloc(ctx, 1u, sizeof(ex_swamp_slot_ud_t));
    if (!su) return;
    su->rt          = rt;
    su->idx         = ti;
    su->drag_handle = drag_handle;

    char qdur[16];
    snprintf(qdur, sizeof(qdur), "%d:%02d",
             (int)k_swamp_tracks[ti].dur_sec / 60, (int)k_swamp_tracks[ti].dur_sec % 60);

    const ig_menu_item_t row_menu[3] = {
        { .label = "Play Now",          .icon = IG_ICON_PLAY,  .on_select = ex_swamp_menu_play_now, .ud = su },
        { .label = "Start Track Radio", .icon = IG_ICON_RADIO, .on_select = ex_swamp_menu_radio,    .ud = su },
        { .label = "Toggle Favorite",   .icon = IG_ICON_HEART, .on_select = ex_swamp_menu_fav,      .ud = su },
    };

    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_LIST_ITEM(&(ig_list_item_t){
            .mount_leading     = ex_swamp_q_mount_leading,
            .title             = k_swamp_tracks[ti].title,
            .subtitle          = k_swamp_tracks[ti].artist,
            .meta              = qdur,
            .mount_trailing    = ex_swamp_q_mount_trailing,
            .trailing_on_hover = true,
            .selected_sig      = rt->track_sel_sigs[ti],
            .on_click          = ex_swamp_q_play_ev,
            .menu_items        = row_menu,
            .menu_count        = 3u,
            .ud                = su,
            .compact           = true,
            .a11y_label        = k_swamp_tracks[ti].title,
        });
    }
}

static void ex_swamp_on_mix_rename(ig_ctx_t *ctx, const char *new_text, void *ud) {
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    if (!rt || !new_text || !new_text[0]) return;
    char msg[96];
    snprintf(msg, sizeof(msg), "Renamed mix to \"%s\"", new_text);
    ex_mc_push_toast(ctx, rt->app, msg, IG_TONE_SUCCESS);
}

static void ex_swamp_mount_queue_drawer(ig_ctx_t *ctx, ex_swamp_rt_t *rt) {
    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.28f), .w = ig_pct(100.0f) }) {
            IG_INLINE_EDIT(&(ig_inline_edit_t){
                .value_sig  = rt->mix_title_sig,
                .placeholder = "Mix title",
                .a11y_label = "Rename active queue mix title (double-click or F2)",
                .role       = IG_TYPE_BODY,
                .on_commit  = ex_swamp_on_mix_rename,
                .ud         = rt,
            });
            IG_TEXT_BIND(rt->queue_meta_sig, &(ig_text_t){
                .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_TERTIARY, .wrap = true,
            });
        }
        IG_DND_LIST(&(ig_dnd_list_t){
            .list_sig     = rt->queue_ver_sig,
            .count_fn     = ex_swamp_q_count,
            .key_fn       = ex_swamp_q_key,
            .label_fn     = ex_swamp_q_label,
            .mount_row    = ex_swamp_q_mount_row,
            .on_move_item = ex_swamp_q_move,
            .handle_only  = true,
            .gap          = ig_rem(0.28f),
            .a11y_label   = "Reorderable play queue (drag handle or Alt+Up/Down)",
            .ud           = rt,
        });
    }
}

/* ---- Drawer 5: Timed Lyrics ---- */

typedef struct {
    ex_swamp_rt_t *rt;
    float          seek_sec;
} ex_swamp_lyric_ud_t;

static void ex_swamp_on_lyric_click(ig_ev_t *ev, void *ud) {
    ex_swamp_lyric_ud_t *lu = (ex_swamp_lyric_ud_t *)ud;
    if (!lu || !lu->rt || !lu->rt->app) return;
    int32_t ti = ig_sig_get_i32(ev->ctx, lu->rt->app->ex_swamp_track);
    if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
    float dur  = k_swamp_tracks[ti].dur_sec;
    float norm = ig_clampf(dur > 0.0f ? lu->seek_sec / dur : 0.0f, 0.0f, 1.0f);
    IG_BATCH(ev->ctx) {
        ig_sig_set_f32(ev->ctx, lu->rt->app->ex_swamp_pos_sec, lu->seek_sec);
        ig_sig_set_f32(ev->ctx, lu->rt->seek_frac_sig, norm);
    }
}

static void ex_swamp_mount_lyrics_drawer(ig_ctx_t *ctx, ex_swamp_rt_t *rt) {
    int32_t ti = ig_sig_get_i32(ctx, rt->app->ex_swamp_track);
    if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
    IG_MOUNT(ctx, ig_builder_parent(ctx)) {
        IG_COL(&(ig_col_t){ .gap = ig_rem(0.30f), .w = ig_pct(100.0f) }) {
            for (uint32_t li = 0u; li < 5u; li++) {
                ex_swamp_lyric_ud_t *lu = (ex_swamp_lyric_ud_t *)ig_scope_alloc(ctx, sizeof(ex_swamp_lyric_ud_t));
                if (!lu) continue;
                lu->rt       = rt;
                lu->seek_sec = k_swamp_tracks[ti].lyric_sec[li];
                char la11y[96];
                snprintf(la11y, sizeof(la11y), "Seek to lyric line %u", li + 1u);
                IG_BOX(&(ig_box_t){
                    .layout = { .pad = ig_pad_xy_rem(0.65f, 0.42f), .w = ig_pct(100.0f),
                                .min_h = ig_rem(2.15f), .align_y = IG_CENTER },
                    .style  = { .bg_tok = (li == 2u) ? IG_TOK_SURFACE_TINTED : IG_TOK_SURFACE_CARD,
                                .border_tok = (li == 2u) ? IG_TOK_ACCENT : IG_TOK_NONE,
                                .border_w = (li == 2u) ? 1.5f : 0.0f, .radius_rem = 0.50f,
                                .elev = IG_ELEV_1, .inner_rim = 0.14f },
                    .role   = IG_A11Y_ROLE_BUTTON, .a11y_label = la11y,
                    .interactive = true, .on_click = ex_swamp_on_lyric_click, .ud = lu,
                }) {
                    IG_TEXT(k_swamp_tracks[ti].lyrics[li], &(ig_text_t){
                        .role = IG_TYPE_SMALL,
                        .fg_tok = (li == 2u) ? IG_TOK_FG_PRIMARY : IG_TOK_FG_SECONDARY,
                        .wrap = true, .non_selectable = true,
                    });
                }
            }
        }
    }
}

static void ex_swamp_mount_drawer_slot(ig_ctx_t *ctx, ig_node_t parent, void *ud) {
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    if (!rt || !rt->app) return;
    site_app_t *app = rt->app;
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
            .layout = { .dir = IG_DIR_COL, .gap = ig_rem(0.65f), .w = ig_pct(100.0f) },
            .role   = IG_A11Y_ROLE_REGION, .a11y_label = k_titles[drw - 1],
        }) {
            IG_TEXT(k_titles[drw - 1], &(ig_text_t){ .role = IG_TYPE_H3, .fg_tok = IG_TOK_ACCENT_FG, .wrap = true });
            if (drw == 1) {
                ex_swamp_mount_eq_drawer(ctx, app);
            } else if (drw == 2) {
                IG_SEGMENTED(&(ig_segmented_t){
                    .labels = k_sleep_opts, .count = 4u, .active = app->ex_swamp_sleep_idx,
                    .a11y_label = "Sleep timer preset",
                });
                IG_TEXT_BIND(app->ex_swamp_sleep_txt, &(ig_text_t){
                    .role = IG_TYPE_SMALL, .fg_tok = IG_TOK_FG_SECONDARY, .wrap = true,
                });
            } else if (drw == 3) {
                IG_RADIO_GROUP(&(ig_radio_group_t){
                    .options = k_out_opts, .count = 3u, .selected = app->ex_swamp_output_idx,
                    .a11y_label = "Audio output device",
                });
                IG_TOGGLE_SWITCH(&(ig_switch_t){ .label = "Gapless Crossfade (4s)", .checked = app->ex_swamp_crossfade });
                IG_TOGGLE_SWITCH(&(ig_switch_t){ .label = "ReplayGain Loudness Normalization", .checked = app->ex_swamp_loudness });
            } else if (drw == 4) {
                ex_swamp_mount_queue_drawer(ctx, rt);
            } else if (drw == 5) {
                ex_swamp_mount_lyrics_drawer(ctx, rt);
            }
        }
    }
}

#endif /* IGNI_FLAGSHIP_SITE_EX_MUSIC_DRAWERS_H */
