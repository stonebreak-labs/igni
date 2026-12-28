#ifndef OGRE_SWAMPBOX_SIGNALS_H
#define OGRE_SWAMPBOX_SIGNALS_H

/* ==================== Keyed Store Extractors & Reactive Signal Graph ==================== */

static uint64_t sb_queue_store_key(const void *elem, void *ud) {
    (void)ud;
    const sb_queue_item_t *it = (const sb_queue_item_t *)elem;
    return it->row_key ? it->row_key : ig_hash_str(it->video_id);
}

static uint64_t sb_history_store_key(const void *elem, void *ud) {
    (void)ud;
    const sb_queue_item_t *it = (const sb_queue_item_t *)elem;
    return ig_hash_str(it->video_id);
}

static uint64_t sb_channel_store_key(const void *elem, void *ud) {
    (void)ud;
    const sb_channel_acct_t *ch = (const sb_channel_acct_t *)elem;
    return ig_hash_str(ch->page_id[0] ? ch->page_id : ch->name);
}

static void sb_init_signals(sb_client_t *c, ig_ctx_t *ctx) {
    c->queue_store = ig_list_store_create(ctx, &(ig_list_store_desc_t){
        .elem_size = sizeof(sb_queue_item_t), .key_fn = sb_queue_store_key, .cap = SB_MAX_QUEUE,
    });
    c->history_store = ig_list_store_create(ctx, &(ig_list_store_desc_t){
        .elem_size = sizeof(sb_queue_item_t), .key_fn = sb_history_store_key, .cap = SB_MAX_HISTORY,
    });
    c->channels_store = ig_list_store_create(ctx, &(ig_list_store_desc_t){
        .elem_size = sizeof(sb_channel_acct_t), .key_fn = sb_channel_store_key, .cap = SB_MAX_CHANNELS,
    });

    c->sig_video_id = ig_tsig_str(ctx, "");             c->sig_title = ig_tsig_str(ctx, "Swampbox");
    c->sig_artist = ig_tsig_str(ctx, "");               c->sig_album = ig_tsig_str(ctx, "");
    c->sig_subtitle = ig_tsig_str(ctx, "Connecting..."); c->sig_pos = ig_tsig_str(ctx, "0:00");
    c->sig_dur = ig_tsig_str(ctx, "0:00");              c->sig_vol_str = ig_tsig_str(ctx, "50%");
    c->sig_codec = ig_tsig_str(ctx, "Opus 256k");       c->sig_viz_label = ig_tsig_str(ctx, "Spectrum");
    c->sig_conn_label = ig_tsig_str(ctx, "CONNECTING"); c->sig_queue_count_str = ig_tsig_str(ctx, "0 queued");
    c->sig_offline_count_str = ig_tsig_str(ctx, "0 cached"); c->sig_engine_str = ig_tsig_str(ctx, "Swampbox native");
    c->sig_acct_name = ig_tsig_str(ctx, "Local Session"); c->sig_acct_handle = ig_tsig_str(ctx, "");

    c->sig_progress = ig_tsig_f32(ctx, 0.0f);           c->sig_vol = ig_tsig_f32(ctx, 50.0f);
    c->sig_bar_art_op = ig_tsig_f32(ctx, 1.0f);         c->sig_sleep_ratio = ig_tsig_f32(ctx, 0.0f);
    c->sig_playing = ig_tsig_bool(ctx, false);          c->sig_connected = ig_tsig_bool(ctx, false);
    c->sig_disconnected = ig_tsig_bool(ctx, false);     c->sig_reconnecting = ig_tsig_bool(ctx, false);
    c->sig_muted = ig_tsig_bool(ctx, false);            c->sig_shuffle = ig_tsig_bool(ctx, false);
    c->sig_liked = ig_tsig_bool(ctx, false);            c->sig_disliked = ig_tsig_bool(ctx, false);
    c->sig_track_pinned = ig_tsig_bool(ctx, false);     c->sig_offline = c->sig_track_pinned;
    c->sig_has_album = ig_tsig_bool(ctx, false);        c->sig_no_art = ig_tsig_bool(ctx, true);
    c->sig_compact = ig_tsig_bool(ctx, false);          c->sig_repeat_on = ig_tsig_bool(ctx, false);
    c->sig_calm_motion = ig_tsig_bool(ctx, false);      c->sig_studio_open = ig_tsig_bool(ctx, false);
    c->sig_eq_enabled = ig_tsig_bool(ctx, false);       c->sig_eq_loudness = ig_tsig_bool(ctx, false);
    c->sig_sleep_active = ig_tsig_bool(ctx, false);     c->sig_sleep_can_add5 = ig_tsig_bool(ctx, false);
    c->sig_signed_in = ig_tsig_bool(ctx, false);        c->sig_signing_in = ig_tsig_bool(ctx, false);
    c->sig_engine_stopped = ig_tsig_bool(ctx, false);   c->sig_has_multi_channels = ig_tsig_bool(ctx, false);

    c->sig_showcase = ig_tsig_i32(ctx, 0);              c->sig_viz_mode = ig_tsig_i32(ctx, 0);
    c->sig_drawer = ig_tsig_i32(ctx, SB_DRAWER_NONE);   c->sig_lib_section = ig_tsig_i32(ctx, 0);
    c->sig_lib_remote_sec = ig_tsig_i32(ctx, 0);        c->sig_repeat_icon = ig_tsig_i32(ctx, (int32_t)IG_ICON_REPEAT);
    c->sig_vol_icon = ig_tsig_i32(ctx, (int32_t)IG_ICON_VOLUME);
    c->sig_accent = ig_tsig_rgba(ctx, (ig_rgba_t){ 0.84f, 0.42f, 0.90f, 1.0f });
    c->sig_status_bg = ig_tsig_rgba(ctx, ig_ctx_tokens(ctx)->warning_fg);
    c->sig_art_img = ig_tsig_i32(ctx, 0);               c->sig_acct_avatar = ig_tsig_i32(ctx, 0);
    for (int i = 0; i < SB_DISC_SLOTS; i++) c->sig_disc_img[i] = ig_tsig_i32(ctx, 0);

    c->sig_offline_downloading = ig_tsig_bool(ctx, false);
    c->sig_offline_error_str   = ig_tsig_str(ctx, "");

    /* Declarative 1-line SolidJS derived memos (zero manual sync!) */
    c->sig_mini_vis         = (ig_sig_bool_t){ ig_memo_not(ctx, c->sig_studio_open.sig) };
    c->sig_viz_on           = (ig_sig_bool_t){ ig_memo_not(ctx, ig_memo_eq_i32(ctx, c->sig_viz_mode.sig, 3)) };
    ig_sig_t not_cmp        = ig_memo_not(ctx, c->sig_compact.sig);
    ig_sig_t sh_is_viz      = ig_memo_eq_i32(ctx, c->sig_showcase.sig, 2);
    c->sig_style_active     = (ig_sig_bool_t){ ig_memo_and(ctx, not_cmp, ig_memo_not(ctx, ig_memo_eq_i32(ctx, c->sig_showcase.sig, 0))) };
    c->sig_ambient_active   = (ig_sig_bool_t){ ig_memo_and(ctx, c->sig_mini_vis.sig, ig_memo_and(ctx, c->sig_viz_on.sig, ig_memo_or(ctx, c->sig_compact.sig, ig_memo_not(ctx, sh_is_viz)))) };
    c->sig_stage_viz_active = (ig_sig_bool_t){ ig_memo_and(ctx, c->sig_mini_vis.sig, ig_memo_and(ctx, not_cmp, sh_is_viz)) };
    c->sig_viz_radial       = (ig_sig_bool_t){ ig_memo_and(ctx, c->sig_stage_viz_active.sig, ig_memo_eq_i32(ctx, c->sig_viz_mode.sig, 2)) };
    c->sig_play_icon        = (ig_sig_i32_t){  ig_memo_select_i32(ctx, c->sig_playing.sig, (int32_t)IG_ICON_PAUSE, (int32_t)IG_ICON_PLAY) };
    c->sig_like_icon        = (ig_sig_i32_t){  ig_memo_select_i32(ctx, c->sig_liked.sig, (int32_t)IG_ICON_HEART_FILL, (int32_t)IG_ICON_HEART) };
    c->sig_dislike_icon     = (ig_sig_i32_t){  ig_memo_select_i32(ctx, c->sig_disliked.sig, (int32_t)IG_ICON_THUMB_DOWN_FILL, (int32_t)IG_ICON_THUMB_DOWN) };
    c->sig_pin_icon         = (ig_sig_i32_t){  ig_memo_select_i32(ctx, c->sig_track_pinned.sig, (int32_t)IG_ICON_PIN_FILL, (int32_t)IG_ICON_PIN) };
    c->sig_size_icon        = (ig_sig_i32_t){  ig_memo_select_i32(ctx, c->sig_compact.sig, (int32_t)IG_ICON_CHEVRON_UP, (int32_t)IG_ICON_CHEVRON_DOWN) };
    c->sig_like_tone        = (ig_sig_i32_t){  ig_memo_select_i32(ctx, c->sig_liked.sig, (int32_t)IG_TONE_ACCENT, (int32_t)IG_TONE_DEFAULT) };
    c->sig_dislike_tone     = (ig_sig_i32_t){  ig_memo_select_i32(ctx, c->sig_disliked.sig, (int32_t)IG_TONE_DANGER, (int32_t)IG_TONE_DEFAULT) };
    c->sig_shuffle_tone     = (ig_sig_i32_t){  ig_memo_select_i32(ctx, c->sig_shuffle.sig, (int32_t)IG_TONE_ACCENT, (int32_t)IG_TONE_DEFAULT) };
    c->sig_repeat_tone      = (ig_sig_i32_t){  ig_memo_select_i32(ctx, c->sig_repeat_on.sig, (int32_t)IG_TONE_ACCENT, (int32_t)IG_TONE_DEFAULT) };
    c->sig_viz_tone         = (ig_sig_i32_t){  ig_memo_select_i32(ctx, c->sig_viz_on.sig, (int32_t)IG_TONE_ACCENT, (int32_t)IG_TONE_DEFAULT) };
    c->sig_style_tone       = (ig_sig_i32_t){  ig_memo_select_i32(ctx, c->sig_style_active.sig, (int32_t)IG_TONE_ACCENT, (int32_t)IG_TONE_DEFAULT) };
    c->sig_pin_tone         = (ig_sig_i32_t){  ig_memo_select_i32(ctx, c->sig_track_pinned.sig, (int32_t)IG_TONE_SUCCESS, (int32_t)IG_TONE_DEFAULT) };
    c->sig_drawer_open      = (ig_sig_bool_t){ ig_memo_not(ctx, ig_memo_eq_i32(ctx, c->sig_drawer.sig, SB_DRAWER_NONE)) };
    c->sig_dr_eq            = (ig_sig_bool_t){ ig_memo_eq_i32(ctx, c->sig_drawer.sig, SB_DRAWER_EQ) };
    c->sig_dr_sleep         = (ig_sig_bool_t){ ig_memo_eq_i32(ctx, c->sig_drawer.sig, SB_DRAWER_SLEEP) };
    c->sig_dr_output        = (ig_sig_bool_t){ ig_memo_eq_i32(ctx, c->sig_drawer.sig, SB_DRAWER_OUTPUT) };
    c->sig_dr_queue         = (ig_sig_bool_t){ ig_memo_eq_i32(ctx, c->sig_drawer.sig, SB_DRAWER_QUEUE) };
    c->sig_dr_lyrics        = (ig_sig_bool_t){ ig_memo_eq_i32(ctx, c->sig_drawer.sig, SB_DRAWER_LYRICS) };
    c->sig_pill_eq          = (ig_sig_bool_t){ ig_memo_or(ctx, c->sig_dr_eq.sig, c->sig_eq_enabled.sig) };
    c->sig_pill_sleep       = (ig_sig_bool_t){ ig_memo_or(ctx, c->sig_dr_sleep.sig, c->sig_sleep_active.sig) };
    c->sig_pill_output      = c->sig_dr_output;
    c->sig_pill_queue       = c->sig_dr_queue;
    c->sig_pill_lyrics      = c->sig_dr_lyrics;
    c->sig_pill_library     = c->sig_studio_open;
    c->sig_lib_is_offline   = (ig_sig_bool_t){ ig_memo_eq_i32(ctx, c->sig_lib_section.sig, SB_LIB_OFFLINE) };
    c->sig_lib_is_songs     = (ig_sig_bool_t){ ig_memo_and(ctx, ig_memo_eq_i32(ctx, c->sig_lib_section.sig, 1), c->sig_signed_in.sig) };
    c->sig_offline_has_error = (ig_sig_bool_t){ ig_memo_and(ctx, ig_memo_not(ctx, c->sig_offline_downloading.sig), ig_memo_not(ctx, ig_memo_eq_str(ctx, c->sig_offline_error_str.sig, ""))) };

    c->sig_eq_ver = ig_tsig_i32(ctx, 0);                c->sig_lyric_active = ig_tsig_i32(ctx, -1); c->prev_lyric_active = -1;
    c->sig_queue_ver = ig_tsig_i32(ctx, 0);             c->sig_queue_index = ig_tsig_i32(ctx, -1);
    c->sig_history_ver = ig_tsig_i32(ctx, 0);           c->sig_sink_count = ig_tsig_i32(ctx, 0);
    c->sig_channels_ver = ig_tsig_i32(ctx, 0);          c->sig_sink_count_str = ig_tsig_str(ctx, "0 devices");
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    for (int i = 0; i < SB_MAX_LYRIC_LN; i++) {
        c->sig_lyric_bg[i] = ig_tsig_rgba(ctx, (ig_rgba_t){ 0.0f, 0.0f, 0.0f, 0.0f });
        c->sig_lyric_fg[i] = ig_tsig_rgba(ctx, tok->fg_secondary);
    }
    c->sig_eq_preamp = ig_tsig_f32(ctx, 0.0f);          c->sig_eq_preamp_str = ig_tsig_str(ctx, "Preamp 0 dB");
    for (int i = 0; i < SB_EQ_PRESETS; i++) c->sig_eq_preset_on[i] = ig_tsig_bool(ctx, false);
    for (int b = 0; b < SB_EQ_BANDS; b++) { c->sig_eq_band[b] = ig_tsig_f32(ctx, 0.0f); c->sig_eq_band_str[b] = ig_tsig_str(ctx, "0"); }
    c->sig_sleep_status = ig_tsig_str(ctx, "Off");      c->sig_sleep_big = ig_tsig_str(ctx, "Off");
    c->sig_sleep_sub = ig_tsig_str(ctx, "Pick a duration or pause after track");
    for (int i = 0; i < SB_SLEEP_OPTS; i++) c->sig_sleep_opt_on[i] = ig_tsig_bool(ctx, i == 0);
    c->sig_has_upnext = ig_tsig_bool(ctx, false);
    for (int i = 0; i < SB_UPNEXT_MAX; i++) {
        c->sig_upnext_vis[i] = ig_tsig_bool(ctx, false); c->sig_upnext_pinned[i] = ig_tsig_bool(ctx, false);
        c->sig_upnext_pin_icon[i] = (ig_sig_i32_t){ ig_memo_select_i32(ctx, c->sig_upnext_pinned[i].sig, (int32_t)IG_ICON_PIN_FILL, (int32_t)IG_ICON_PIN) };
        c->sig_upnext_pin_tone[i] = (ig_sig_i32_t){ ig_memo_select_i32(ctx, c->sig_upnext_pinned[i].sig, (int32_t)IG_TONE_SUCCESS, (int32_t)IG_TONE_DEFAULT) };
        c->sig_upnext_title[i] = ig_tsig_str(ctx, "");  c->sig_upnext_sub[i] = ig_tsig_str(ctx, "");
        c->sig_upnext_img[i] = ig_tsig_i32(ctx, 0);     c->upnext_qidx[i] = -1;
    }

    c->sig_palette_seq = ig_tsig_i32(ctx, 0);           c->sig_browse_active = ig_tsig_bool(ctx, false);
    c->sig_search_has_text = ig_tsig_bool(ctx, false);  c->sig_liked_pinned = ig_tsig_bool(ctx, false);
    c->sig_offline_has_tracks = ig_tsig_bool(ctx, false); c->sig_offline_can_shuffle = ig_tsig_bool(ctx, false);
    c->sig_offline_has_cols = ig_tsig_bool(ctx, false); c->sig_offline_has_limit = ig_tsig_bool(ctx, true);
    c->sig_offline_filter_active = ig_tsig_bool(ctx, false); c->sig_cfg_normalize = ig_tsig_bool(ctx, true);
    c->sig_cfg_trim_silence = ig_tsig_bool(ctx, false); c->sig_cfg_start_paused = ig_tsig_bool(ctx, false);
    c->sig_offline_usage_ratio = ig_tsig_f32(ctx, 0.0f); c->sig_offline_dl_ratio = ig_tsig_f32(ctx, 0.0f);
    c->sig_studio_tab = ig_tsig_i32(ctx, SB_TAB_HOME);  c->sig_offline_ver = ig_tsig_i32(ctx, 0);
    c->sig_search_filter = ig_tsig_i32(ctx, 0);         c->sig_settings_sec = ig_tsig_i32(ctx, 0);
    c->sig_crossfade_idx = ig_tsig_i32(ctx, 0);         c->sig_offline_limit_idx = ig_tsig_i32(ctx, 2);
    c->sig_cached_pls_ver = ig_tsig_i32(ctx, 0);
    c->sig_offline_summary = ig_tsig_str(ctx, "0 tracks  ·  0 B");
    c->sig_offline_storage_str = ig_tsig_str(ctx, "0 B / 2.0 GB  ·  0 tracks");
    c->sig_offline_dl_str = ig_tsig_str(ctx, "");
    c->sig_offline_filter = ig_tsig_str(ctx, "");       c->sig_liked_pin_label = ig_tsig_str(ctx, "Save Liked Offline");
    c->sig_search_query = ig_tsig_str(ctx, "");         c->sig_browse_id = ig_tsig_str(ctx, "");
    c->sig_browse_title = ig_tsig_str(ctx, "");
}

static void sb_sync_eq_state(sb_client_t *c, bool bump_eq) {
    if (!c || !c->ctx) return;
    char pstr[32];
    snprintf(pstr, sizeof(pstr), "Preamp %s%d dB", c->eq_preamp > 0 ? "+" : "", c->eq_preamp);
    IG_BATCH(c->ctx) {
        ig_set(c->ctx, c->sig_eq_enabled,  c->eq_enabled);
        ig_set(c->ctx, c->sig_eq_loudness, c->eq_loudness);
        ig_set(c->ctx, c->sig_eq_preamp,   (float)c->eq_preamp);
        ig_set(c->ctx, c->sig_eq_preamp_str, pstr);
        if (bump_eq) ig_set(c->ctx, c->sig_eq_ver, ig_get(c->ctx, c->sig_eq_ver) + 1);
        for (int i = 0; i < SB_EQ_PRESETS; i++) ig_set(c->ctx, c->sig_eq_preset_on[i], c->eq_enabled && c->eq_preset == i);
        for (int b = 0; b < SB_EQ_BANDS; b++) {
            char bstr[12]; snprintf(bstr, sizeof(bstr), "%s%d", c->eq_bands[b] > 0 ? "+" : "", c->eq_bands[b]);
            ig_set(c->ctx, c->sig_eq_band[b], (float)c->eq_bands[b]);
            ig_set(c->ctx, c->sig_eq_band_str[b], bstr);
        }
    }
}

static void sb_sync_sleep_state(sb_client_t *c) {
    if (!c || !c->ctx) return;
    bool sleep_on = c->sleep_end_of_track || c->sleep_remaining_sec > 0.5;
    char sstr[32], sbig[32], ssub[64];
    float sratio = 0.0f;
    if (c->sleep_end_of_track) {
        snprintf(sstr, sizeof(sstr), "After track");
        snprintf(sbig, sizeof(sbig), "Track End");
        snprintf(ssub, sizeof(ssub), "Pauses cleanly when this song ends");
        sratio = (c->duration_sec > 0.5) ? (float)(1.0 - c->position_sec / c->duration_sec) : 1.0f;
    } else if (c->sleep_remaining_sec > 0.5) {
        sb_fmt_time(c->sleep_remaining_sec, sstr, sizeof(sstr));
        snprintf(sbig, sizeof(sbig), "%s", sstr);
        snprintf(ssub, sizeof(ssub), "%s", c->sleep_fading ? "Fading volume gently to pause..." : "Gentle 15s volume fade before pause");
        sratio = (c->sleep_total_sec > 0) ? (float)(c->sleep_remaining_sec / (double)c->sleep_total_sec) : 0.0f;
    } else {
        snprintf(sstr, sizeof(sstr), "Off");
        snprintf(sbig, sizeof(sbig), "Off");
        snprintf(ssub, sizeof(ssub), "Pick a duration or pause after track");
    }
    if (sratio < 0.0f) sratio = 0.0f; else if (sratio > 1.0f) sratio = 1.0f;
    IG_BATCH(c->ctx) {
        ig_set(c->ctx, c->sig_sleep_active, sleep_on);
        ig_set(c->ctx, c->sig_sleep_can_add5, !c->sleep_end_of_track && c->sleep_remaining_sec > 0.5);
        ig_set(c->ctx, c->sig_sleep_ratio, sratio);
        ig_set(c->ctx, c->sig_sleep_status, sstr);
        ig_set(c->ctx, c->sig_sleep_big, sbig);
        ig_set(c->ctx, c->sig_sleep_sub, ssub);
        for (int i = 0; i < SB_SLEEP_OPTS; i++) {
            int m = k_sb_sleep_mins[i];
            bool sel = (m == 0) ? (!c->sleep_end_of_track && c->sleep_minutes == 0)
                     : (m < 0 ? c->sleep_end_of_track : (!c->sleep_end_of_track && c->sleep_minutes == m));
            ig_set(c->ctx, c->sig_sleep_opt_on[i], sel);
        }
    }
}

#endif /* OGRE_SWAMPBOX_SIGNALS_H */
