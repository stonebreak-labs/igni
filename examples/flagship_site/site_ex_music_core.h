#ifndef IGNI_FLAGSHIP_SITE_EX_MUSIC_CORE_H
#define IGNI_FLAGSHIP_SITE_EX_MUSIC_CORE_H
/* ============================================================================================
 * APP 1: MUSIC PLAYER — FULL-BLEED ATMOSPHERIC DESKTOP PLAYER (#/examples/music-player)
 * Upgraded onto Igni v0.5.0 M1+M2: declarative positioning, IG_SLIDER_SLIM + buffered_sig,
 * circular IG_ICON_BUTTON media icons, keyed IG_DND_LIST + IG_LIST_ITEM + IG_INLINE_EDIT,
 * scoped ig_keymap_t, right-click track menus, and dual-texture u_image/u_image_b crossfade.
 * ============================================================================================ */

enum {
    EX_SWAMP_CMD_PLAY   = 201u,
    EX_SWAMP_CMD_NEXT   = 202u,
    EX_SWAMP_CMD_QUEUE  = 203u,
    EX_SWAMP_CMD_LYRICS = 204u,
    EX_SWAMP_CMD_RADIO  = 205u
};

typedef struct {
    const char *title;
    const char *artist;
    const char *album;
    const char *codec;
    float       dur_sec;
    const char *lyrics[5];
    float       lyric_sec[5];
} ex_swamp_track_t;

static const ex_swamp_track_t k_swamp_tracks[EX_SWAMP_TRACK_COUNT] = {
    {
        "Midnight Crystal Reverie", "Nocturne Ensemble", "Igni Sessions Vol. II", "Opus 256k", 268.0f,
        {
            "0:24  Rain traces copper along the highway glass",
            "0:58  Headlights split the sodium mist in two",
            "1:54  Linear light holds steady at one-forty-four",
            "2:42  Sub-bass settles beneath the quiet city grid",
            "3:36  Everything slows until only the skyline hums"
        },
        { 24.0f, 58.0f, 114.0f, 162.0f, 216.0f }
    },
    {
        "Obsidian Drift", "Kestrel & Tape", "Analog Meridian", "FLAC 24/96", 312.0f,
        {
            "0:18  Warm tape hiss blooms through the dark console",
            "1:04  Concentric amber grooves catch the desk lamp",
            "1:52  Brass chords lean softly into the room",
            "2:55  A steady pendulum holds the nocturnal pulse",
            "4:10  Vinyl crackle fades into midnight silence"
        },
        { 18.0f, 64.0f, 112.0f, 175.0f, 250.0f }
    },
    {
        "Sub-Zero Glass", "Mireille Quartet", "Linear Light", "Opus 256k", 234.0f,
        {
            "0:15  Clear harmonic rings ripple across deep water",
            "0:52  Cello harmonics echo off frosted panels",
            "1:38  Teal caustics drift over slate and stone",
            "2:24  Every overtone breathes without a single clip",
            "3:18  Still surface mirrors the winter sky"
        },
        { 15.0f, 52.0f, 98.0f, 144.0f, 198.0f }
    },
    {
        "Crimson Frame", "Vektor Foundry", "144 Hz Suite", "FLAC 24/96", 256.0f,
        {
            "0:20  Sharp ruby beams refract through the prism",
            "1:02  Clockwork percussion locks to the vblank edge",
            "1:48  Low synth arpeggios climb in clean fifths",
            "2:38  Zero jitter between the kick and the shimmer",
            "3:44  Final chord resolves into obsidian calm"
        },
        { 20.0f, 62.0f, 108.0f, 158.0f, 224.0f }
    },
    {
        "Sunset Synthwave", "North Basin", "Horizon Echo", "Opus 256k", 287.0f,
        {
            "0:22  Striped coral sun rests on the vector grid",
            "1:08  Warm chorus pads stretch toward the coast",
            "1:56  Arpeggiated chrome glints across the horizon",
            "2:50  Distant thunder rolls behind the skyline",
            "4:02  Amber afterglow lingers past midnight"
        },
        { 22.0f, 68.0f, 116.0f, 170.0f, 242.0f }
    },
};

typedef struct {
    site_app_t     *app;
    ig_node_t       canvas;
    ig_shader_t     viz_shader;
    site_viz_sim_t  sim;
    int32_t         last_sim_track;
    int32_t         prev_art_track;
    float           art_xfade_t;
    ig_sig_t        art_xfade_anim;
    float           play_pos_sec;
    int             last_disp_sec;
    float           prev_vol_unmuted;
    bool            seek_scrubbing;

    /* Scope-owned v0.5.0 M1+M2 state (zero changes to site_state.h!) */
    ig_keymap_t    *keymap;
    ig_sig_t        seek_frac_sig;
    ig_sig_t        seek_buf_sig;
    ig_sig_t        play_icon_sig;
    ig_sig_t        vol_icon_sig;
    ig_sig_t        heart_icon_sig;
    ig_sig_t        heart_active_sig;
    ig_sig_t        radio_active_sig;
    ig_sig_t        radio_status_sig;
    ig_sig_t        mix_title_sig;
    ig_sig_t        queue_ver_sig;
    ig_sig_t        queue_meta_sig;
    int32_t         queue_order[EX_SWAMP_TRACK_COUNT];
    bool            track_fav[EX_SWAMP_TRACK_COUNT];
    ig_sig_t        track_sel_sigs[EX_SWAMP_TRACK_COUNT];
    ig_sig_t        track_fav_icon_sigs[EX_SWAMP_TRACK_COUNT];
    ig_sig_t        track_fav_active_sigs[EX_SWAMP_TRACK_COUNT];

    /* Retained GPU & visual nodes */
    ig_node_t       ambient_shader;
    ig_image_t      album_imgs[EX_SWAMP_TRACK_COUNT];
    ig_node_t       backdrop_img;
    ig_node_t       art_canvas;
    ig_node_t       radial_img_node;
    ig_node_t       cd_stage;
    ig_node_t       showcase_stage;
    ig_node_t       showcase_shader;
    ig_node_t       radial_disc;
    ig_node_t       art_box;
    ig_node_t       disc_btns[EX_SWAMP_TRACK_COUNT];
    ig_node_t       disc_l0[EX_SWAMP_TRACK_COUNT];
    ig_node_t       disc_l1[EX_SWAMP_TRACK_COUNT];
    ig_node_t       disc_l2[EX_SWAMP_TRACK_COUNT];
    ig_node_t       codec_pill, codec_txt, offline_pill, offline_txt;
    ig_node_t       dock_btns[5];
    ig_node_t       dock_txts[5];
    ig_sig_t        drawer_open_sig;
    ig_node_t       drawer_dlg;
    bool            syncing_drawer;
} ex_swamp_rt_t;

typedef struct {
    ex_swamp_rt_t *rt;
    int32_t        idx;
    ig_node_t      drag_handle;
} ex_swamp_slot_ud_t;

static ig_rgba_t ex_swamp_track_accent(const ig_theme_t *th, int32_t ti) {
    switch (ti) {
        case 0:  return ig_rgba_mix(th->crimson, th->accent, 0.45f);
        case 1:  return th->amber;
        case 2:  return ex_col_cyan(th);
        case 3:  return th->crimson;
        default: return ig_rgba_mix(th->accent, th->purple, 0.40f);
    }
}

static ig_rgba_t ex_swamp_track_secondary(const ig_theme_t *th, int32_t ti) {
    switch (ti) {
        case 0:  return th->amber;
        case 1:  return th->crimson;
        case 2:  return th->purple;
        case 3:  return th->purple;
        default: return th->amber;
    }
}

/* ---- Existing app->ex_swamp_* memo callbacks (required by site_view_examples.h) ---- */

static void ex_swamp_compute_title(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t ti = ig_sig_get_i32(ctx, app->ex_swamp_track);
    if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
    ig_str_buf_set_cstr(out, k_swamp_tracks[ti].title);
}

static void ex_swamp_compute_artist(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t ti = ig_sig_get_i32(ctx, app->ex_swamp_track);
    if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
    ig_str_fmt(out, "%s  -  %s", k_swamp_tracks[ti].artist, k_swamp_tracks[ti].album);
}

static void ex_swamp_compute_codec(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t ti = ig_sig_get_i32(ctx, app->ex_swamp_track);
    if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
    ig_str_buf_set_cstr(out, k_swamp_tracks[ti].codec);
}

static void ex_swamp_compute_cur_time(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t ti = ig_sig_get_i32(ctx, app->ex_swamp_track);
    if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
    float pos = ig_clampf(ig_sig_get_f32(ctx, app->ex_swamp_pos_sec), 0.0f, k_swamp_tracks[ti].dur_sec);
    ig_str_fmt(out, "%d:%02d", (int)pos / 60, (int)pos % 60);
}

static void ex_swamp_compute_dur_time(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t ti = ig_sig_get_i32(ctx, app->ex_swamp_track);
    if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
    float dur = k_swamp_tracks[ti].dur_sec;
    ig_str_fmt(out, "%d:%02d", (int)dur / 60, (int)dur % 60);
}

static void ex_swamp_compute_vol_txt(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int pct = (int)(ig_clampf(ig_sig_get_f32(ctx, app->ex_swamp_vol), 0.0f, 1.0f) * 100.0f + 0.5f);
    ig_str_fmt(out, "%d%%", pct);
}

static void ex_swamp_compute_viz_txt(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t m = ig_sig_get_i32(ctx, app->ex_swamp_viz_mode);
    static const char *const k_vnames[4] = { "Spectrum", "Waveform", "Radial", "Off" };
    ig_str_buf_set_cstr(out, (m >= 0 && m < 4) ? k_vnames[m] : "Spectrum");
}

static void ex_swamp_compute_sleep_txt(ig_ctx_t *ctx, ig_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t si = ig_sig_get_i32(ctx, app->ex_swamp_sleep_idx);
    static const char *const k_smsg[4] = {
        "Sleep timer inactive - playback continues indefinitely.",
        "Playback will fade out and pause in 15 minutes.",
        "Playback will fade out and pause in 30 minutes.",
        "Playback will fade out and pause in 60 minutes.",
    };
    ig_str_buf_set_cstr(out, (si >= 0 && si < 4) ? k_smsg[si] : k_smsg[0]);
}

/* ---- Actions, Queue Ordering, Track Radio & Scoped Keymap Dispatch ---- */

static void ex_swamp_sync_fav_sigs(ig_ctx_t *ctx, ex_swamp_rt_t *rt, int32_t active_ti) {
    if (!ctx || !rt) return;
    if (active_ti < 0 || (uint32_t)active_ti >= EX_SWAMP_TRACK_COUNT) active_ti = 0;
    IG_BATCH(ctx) {
        for (uint32_t i = 0u; i < EX_SWAMP_TRACK_COUNT; i++) {
            bool fav = rt->track_fav[i];
            ig_sig_set_bool(ctx, rt->track_sel_sigs[i], ((int32_t)i == active_ti));
            ig_sig_set_i32(ctx, rt->track_fav_icon_sigs[i],
                           (int32_t)(fav ? IG_ICON_HEART_FILL : IG_ICON_HEART));
            ig_sig_set_bool(ctx, rt->track_fav_active_sigs[i], fav);
        }
        bool cur_fav = rt->track_fav[active_ti];
        ig_sig_set_i32(ctx, rt->heart_icon_sig,
                       (int32_t)(cur_fav ? IG_ICON_HEART_FILL : IG_ICON_HEART));
        ig_sig_set_bool(ctx, rt->heart_active_sig, cur_fav);
        ig_sig_set_i32(ctx, rt->app->ex_swamp_liked, cur_fav ? 1 : 0);
    }
}

static void ex_swamp_select_track(ig_ctx_t *ctx, ex_swamp_rt_t *rt, int32_t next_idx) {
    if (!ctx || !rt || !rt->app) return;
    site_app_t *app = rt->app;
    if (next_idx < 0) next_idx = (int32_t)EX_SWAMP_TRACK_COUNT - 1;
    if ((uint32_t)next_idx >= EX_SWAMP_TRACK_COUNT) next_idx = 0;
    int32_t cur = ig_sig_get_i32(ctx, app->ex_swamp_track);
    if (cur < 0 || (uint32_t)cur >= EX_SWAMP_TRACK_COUNT) cur = 0;

    float new_pos = (next_idx == 0) ? 114.0f : 32.0f;
    float dur     = k_swamp_tracks[next_idx].dur_sec;
    float frac    = ig_clampf(dur > 0.0f ? new_pos / dur : 0.0f, 0.0f, 1.0f);

    if (cur != next_idx) {
        rt->prev_art_track = cur;
        if (ig_node_is_alive(ctx, rt->art_canvas)) {
            ig_shader_canvas_set_image(ctx, rt->art_canvas, rt->album_imgs[cur]);
            ig_shader_canvas_set_image_b(ctx, rt->art_canvas, rt->album_imgs[next_idx]);
        }
        bool calm = ig_theme_reduced_motion(ctx);
        rt->art_xfade_t = calm ? 1.0f : 0.0f;
        float ap[IG_SHADER_MAX_PARAMS];
        site_viz_pack_art_xfade(rt->art_xfade_t, ap);
        if (ig_node_is_alive(ctx, rt->art_canvas)) {
            ig_shader_canvas_set_params(ctx, rt->art_canvas, ap, IG_SHADER_MAX_PARAMS);
        }
        ig_sig_set_bool(ctx, rt->art_xfade_anim, !calm);
    }

    IG_BATCH(ctx) {
        ig_sig_set_i32(ctx, app->ex_swamp_track, next_idx);
        ig_sig_set_f32(ctx, app->ex_swamp_pos_sec, new_pos);
        ig_sig_set_f32(ctx, rt->seek_frac_sig, frac);
        ig_sig_set_f32(ctx, rt->seek_buf_sig, ig_clampf(frac + 0.28f, 0.34f, 1.0f));
    }
    ex_swamp_sync_fav_sigs(ctx, rt, next_idx);
}

static void ex_swamp_toggle_drawer(ig_ctx_t *ctx, ex_swamp_rt_t *rt, int32_t which) {
    if (!ctx || !rt || !rt->app) return;
    int32_t cur  = ig_sig_get_i32(ctx, rt->app->ex_swamp_drawer);
    int32_t next = (cur == which) ? 0 : which;
    IG_BATCH(ctx) {
        ig_sig_set_i32(ctx, rt->app->ex_swamp_drawer, next);
        ig_sig_set_bool(ctx, rt->drawer_open_sig, next != 0);
    }
}

static void ex_swamp_toggle_fav_track(ig_ctx_t *ctx, ex_swamp_rt_t *rt, int32_t ti) {
    if (!ctx || !rt || ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) return;
    rt->track_fav[ti] = !rt->track_fav[ti];
    int32_t active = ig_sig_get_i32(ctx, rt->app->ex_swamp_track);
    ex_swamp_sync_fav_sigs(ctx, rt, active);
    char msg[96];
    snprintf(msg, sizeof(msg), "%s %s",
             rt->track_fav[ti] ? "Favorited" : "Removed favorite",
             k_swamp_tracks[ti].title);
    ex_mc_push_toast(ctx, rt->app, msg, rt->track_fav[ti] ? IG_TONE_SUCCESS : IG_TONE_DEFAULT);
}

static void ex_swamp_start_radio(ig_ctx_t *ctx, ex_swamp_rt_t *rt, int32_t seed_ti) {
    if (!ctx || !rt || !rt->app) return;
    if (seed_ti < 0 || (uint32_t)seed_ti >= EX_SWAMP_TRACK_COUNT) seed_ti = 0;
    rt->queue_order[0] = seed_ti;
    uint32_t w = 1u;
    for (uint32_t k = 1u; k < EX_SWAMP_TRACK_COUNT; k++) {
        rt->queue_order[w++] = (seed_ti + (int32_t)((k * 2u) % EX_SWAMP_TRACK_COUNT)) % (int32_t)EX_SWAMP_TRACK_COUNT;
    }
    /* Ensure all 5 unique tracks remain in queue_order */
    bool seen[EX_SWAMP_TRACK_COUNT] = { false };
    seen[seed_ti] = true;
    w = 1u;
    for (uint32_t step = 1u; step < EX_SWAMP_TRACK_COUNT; step++) {
        int32_t cand = (seed_ti + (int32_t)((step * 2u) % EX_SWAMP_TRACK_COUNT)) % (int32_t)EX_SWAMP_TRACK_COUNT;
        if (!seen[cand]) { seen[cand] = true; rt->queue_order[w++] = cand; }
    }
    for (int32_t t = 0; t < (int32_t)EX_SWAMP_TRACK_COUNT && w < EX_SWAMP_TRACK_COUNT; t++) {
        if (!seen[t]) { seen[t] = true; rt->queue_order[w++] = t; }
    }
    IG_BATCH(ctx) {
        ig_sig_set_bool(ctx, rt->radio_active_sig, true);
        ig_sig_fmt(ctx, rt->mix_title_sig, "%s Radio", k_swamp_tracks[seed_ti].title);
        ig_sig_fmt(ctx, rt->radio_status_sig, "Radio seeded from %s", k_swamp_tracks[seed_ti].artist);
        ig_sig_fmt(ctx, rt->queue_meta_sig, "%u tracks \xC2\xB7 Radio Mix", (unsigned)EX_SWAMP_TRACK_COUNT);
        ig_sig_set_i32(ctx, rt->queue_ver_sig, ig_sig_get_i32(ctx, rt->queue_ver_sig) + 1);
    }
    ex_swamp_select_track(ctx, rt, seed_ti);
    char msg[112];
    snprintf(msg, sizeof(msg), "Started Track Radio from %s", k_swamp_tracks[seed_ti].title);
    ex_mc_push_toast(ctx, rt->app, msg, IG_TONE_ACCENT);
}

static void ex_swamp_step_queue(ig_ctx_t *ctx, ex_swamp_rt_t *rt, int32_t dir) {
    if (!ctx || !rt || !rt->app) return;
    int32_t cur = ig_sig_get_i32(ctx, rt->app->ex_swamp_track);
    int32_t pos = 0;
    for (uint32_t i = 0u; i < EX_SWAMP_TRACK_COUNT; i++) {
        if (rt->queue_order[i] == cur) { pos = (int32_t)i; break; }
    }
    int32_t step = (dir > 0 && ig_sig_get_bool(ctx, rt->app->ex_swamp_shuffle)) ? 2 : dir;
    int32_t npos = (pos + step + (int32_t)EX_SWAMP_TRACK_COUNT * 2) % (int32_t)EX_SWAMP_TRACK_COUNT;
    ex_swamp_select_track(ctx, rt, rt->queue_order[npos]);
}

static void ex_swamp_on_cmd(ig_ctx_t *ctx, uint32_t id, void *ud) {
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    if (!ctx || !rt || !rt->app) return;
    switch (id) {
        case EX_SWAMP_CMD_PLAY:
            ig_sig_set_bool(ctx, rt->app->ex_swamp_playing, !ig_sig_get_bool(ctx, rt->app->ex_swamp_playing));
            break;
        case EX_SWAMP_CMD_NEXT:
            ex_swamp_step_queue(ctx, rt, 1);
            break;
        case EX_SWAMP_CMD_QUEUE:
            ex_swamp_toggle_drawer(ctx, rt, 4);
            break;
        case EX_SWAMP_CMD_LYRICS:
            ex_swamp_toggle_drawer(ctx, rt, 5);
            break;
        case EX_SWAMP_CMD_RADIO:
            ex_swamp_start_radio(ctx, rt, ig_sig_get_i32(ctx, rt->app->ex_swamp_track));
            break;
        default:
            break;
    }
}

/* ---- Direct Button, Slider & Stage Callbacks ---- */

static void ex_swamp_on_play_toggle(ig_ev_t *ev, void *ud) { ex_swamp_on_cmd(ev->ctx, EX_SWAMP_CMD_PLAY, ud); }
static void ex_swamp_on_next(ig_ev_t *ev, void *ud)        { ex_swamp_on_cmd(ev->ctx, EX_SWAMP_CMD_NEXT, ud); }
static void ex_swamp_on_prev(ig_ev_t *ev, void *ud)        { ex_swamp_step_queue(ev->ctx, (ex_swamp_rt_t *)ud, -1); }
static void ex_swamp_on_radio_btn(ig_ev_t *ev, void *ud)   { ex_swamp_on_cmd(ev->ctx, EX_SWAMP_CMD_RADIO, ud); }

static void ex_swamp_on_shuffle(ig_ev_t *ev, void *ud) {
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    ig_sig_set_bool(ev->ctx, rt->app->ex_swamp_shuffle, !ig_sig_get_bool(ev->ctx, rt->app->ex_swamp_shuffle));
}

static void ex_swamp_on_repeat(ig_ev_t *ev, void *ud) {
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    ig_sig_set_bool(ev->ctx, rt->app->ex_swamp_repeat, !ig_sig_get_bool(ev->ctx, rt->app->ex_swamp_repeat));
}

static void ex_swamp_on_like_cur(ig_ev_t *ev, void *ud) {
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    ex_swamp_toggle_fav_track(ev->ctx, rt, ig_sig_get_i32(ev->ctx, rt->app->ex_swamp_track));
}

static void ex_swamp_on_mute_toggle(ig_ev_t *ev, void *ud) {
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    float v = ig_sig_get_f32(ev->ctx, rt->app->ex_swamp_vol);
    if (v > 0.01f) {
        rt->prev_vol_unmuted = v;
        ig_sig_set_f32(ev->ctx, rt->app->ex_swamp_vol, 0.0f);
    } else {
        float restore = (rt->prev_vol_unmuted > 0.05f) ? rt->prev_vol_unmuted : 0.72f;
        ig_sig_set_f32(ev->ctx, rt->app->ex_swamp_vol, restore);
    }
}

static void ex_swamp_on_seek_input(ig_ctx_t *ctx, float norm, void *ud) {
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    if (!rt || !rt->app) return;
    int32_t ti = ig_sig_get_i32(ctx, rt->app->ex_swamp_track);
    if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
    float pos = ig_clampf(norm, 0.0f, 1.0f) * k_swamp_tracks[ti].dur_sec;
    rt->seek_scrubbing = true;
    rt->play_pos_sec   = pos;
    rt->last_disp_sec  = (int)pos;
    ig_sig_set_f32(ctx, rt->app->ex_swamp_pos_sec, pos);
}

static void ex_swamp_on_seek_commit(ig_ctx_t *ctx, float norm, void *ud) {
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    if (!rt || !rt->app) return;
    ex_swamp_on_seek_input(ctx, norm, ud);
    rt->seek_scrubbing = false;
    ig_sig_set_f32(ctx, rt->seek_buf_sig, ig_clampf(norm + 0.24f, norm, 1.0f));
}

static void ex_swamp_on_vol_input(ig_ctx_t *ctx, float val, void *ud) {
    (void)ctx;
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    if (rt && val > 0.02f) rt->prev_vol_unmuted = val;
}

static void ex_swamp_on_cycle_stage_viz(ig_ev_t *ev, void *ud) {
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    int32_t cur = ig_sig_get_i32(ev->ctx, rt->app->ex_swamp_viz_mode);
    ig_sig_set_i32(ev->ctx, rt->app->ex_swamp_viz_mode, (cur >= 3) ? 0 : ((cur + 1) % 3));
}

static void ex_swamp_on_toggle_coverflow(ig_ev_t *ev, void *ud) {
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    ig_sig_set_bool(ev->ctx, rt->app->ex_swamp_coverflow, !ig_sig_get_bool(ev->ctx, rt->app->ex_swamp_coverflow));
}

static void ex_swamp_on_quick_actions(ig_ev_t *ev, void *ud) {
    (void)ev;
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    if (rt && rt->app && rt->app->palette) ig_palette_open(rt->app->palette);
}

static void ex_swamp_on_drawer_toggle(ig_ev_t *ev, void *ud) {
    ex_swamp_slot_ud_t *su = (ex_swamp_slot_ud_t *)ud;
    if (su && su->rt) ex_swamp_toggle_drawer(ev->ctx, su->rt, su->idx);
}

static void ex_swamp_on_wheel_slot_click(ig_ev_t *ev, void *ud) {
    ex_swamp_slot_ud_t *su = (ex_swamp_slot_ud_t *)ud;
    if (!su || !su->rt || !su->rt->app) return;
    int32_t cur = ig_sig_get_i32(ev->ctx, su->rt->app->ex_swamp_track);
    int32_t tgt = (cur + (su->idx - 2) + (int32_t)EX_SWAMP_TRACK_COUNT) % (int32_t)EX_SWAMP_TRACK_COUNT;
    ex_swamp_select_track(ev->ctx, su->rt, tgt);
}

/* ---- Bespoke 2D Vector Disc Art & GPU Frame Callbacks ---- */

static void ex_swamp_draw_art_layers(ig_ctx_t *ctx, int32_t style,
                                     ig_node_t l0, ig_node_t l1, ig_node_t l2,
                                     const ig_theme_t *th) {
    ig_rgba_t acc  = ex_swamp_track_accent(th, style);
    ig_rgba_t sec  = ex_swamp_track_secondary(th, style);
    ig_rgba_t dark = th->is_dark ? th->bg : ig_rgba_mix(th->bg_dark, th->fg, 0.72f);
    ig_rgba_t hi   = th->is_dark ? th->fg_bright : th->bg_card;
    ig_rgba_t none = ig_rgba(0.0f, 0.0f, 0.0f, 0.0f);

    ig_path_t p0, p1, p2;
    ig_path_init(&p0, ig_alloc_default());
    ig_path_init(&p1, ig_alloc_default());
    ig_path_init(&p2, ig_alloc_default());

    if (style == 0) {
        ig_path_circle(&p0, 78.0f, 34.0f, 22.0f);
        ig_path_rounded_rect(&p0, 6.0f, 48.0f, 16.0f, 34.0f, 2.0f);
        ig_path_rounded_rect(&p0, 26.0f, 32.0f, 18.0f, 50.0f, 2.0f);
        ig_path_rounded_rect(&p0, 48.0f, 42.0f, 14.0f, 40.0f, 2.0f);
        ig_path_rounded_rect(&p0, 96.0f, 38.0f, 18.0f, 44.0f, 2.0f);
        ig_path_move_to(&p1, 0.0f, 80.0f);  ig_path_line_to(&p1, 120.0f, 80.0f);
        ig_path_line_to(&p1, 120.0f, 120.0f); ig_path_line_to(&p1, 0.0f, 120.0f);
        ig_path_close(&p1);
        ig_path_rounded_rect(&p2, 22.0f, 88.0f, 56.0f, 3.0f, 1.5f);
        ig_path_rounded_rect(&p2, 46.0f, 96.0f, 48.0f, 2.8f, 1.4f);
        ig_path_circle(&p2, 78.0f, 34.0f, 11.0f);
    } else if (style == 1) {
        ig_path_circle(&p0, 60.0f, 60.0f, 48.0f);
        ig_path_circle(&p1, 60.0f, 60.0f, 36.0f);
        ig_path_circle(&p1, 60.0f, 60.0f, 24.0f);
        ig_path_circle(&p2, 60.0f, 60.0f, 12.0f);
    } else if (style == 2) {
        ig_path_circle(&p0, 60.0f, 68.0f, 44.0f);
        ig_path_circle(&p0, 60.0f, 68.0f, 28.0f);
        for (int w = 0; w < 3; w++) {
            float y = 28.0f + (float)w * 26.0f;
            ig_path_move_to(&p1, 8.0f, y);
            ig_path_cubic_to(&p1, 36.0f, y - 14.0f, 84.0f, y + 14.0f, 112.0f, y);
        }
        ig_path_circle(&p2, 60.0f, 68.0f, 9.0f);
    } else if (style == 3) {
        ig_path_move_to(&p0, 60.0f, 16.0f);
        ig_path_line_to(&p0, 104.0f, 96.0f);
        ig_path_line_to(&p0, 16.0f, 96.0f);
        ig_path_close(&p0);
        ig_path_move_to(&p1, 8.0f, 64.0f);  ig_path_line_to(&p1, 44.0f, 58.0f);
        ig_path_move_to(&p1, 76.0f, 54.0f); ig_path_line_to(&p1, 114.0f, 38.0f);
        ig_path_move_to(&p1, 80.0f, 70.0f); ig_path_line_to(&p1, 114.0f, 88.0f);
        ig_path_circle(&p2, 60.0f, 62.0f, 10.0f);
    } else {
        ig_path_circle(&p0, 60.0f, 48.0f, 30.0f);
        for (int g = 0; g < 4; g++) {
            float y = 76.0f + (float)g * 11.0f;
            ig_path_move_to(&p1, 4.0f, y); ig_path_line_to(&p1, 116.0f, y);
        }
        ig_path_rounded_rect(&p2, 28.0f, 50.0f, 64.0f, 4.0f, 2.0f);
    }

    if (ig_node_is_alive(ctx, l0)) {
        ig_node_set_vector(ctx, l0, p0.cmds, p0.count, ig_rgba_a(acc, 0.72f), ig_rgba_a(sec, 0.60f), 1.8f);
        ig_node_set_vector_viewbox(ctx, l0, 120.0f, 120.0f);
    }
    if (ig_node_is_alive(ctx, l1)) {
        bool stroke_only = (style >= 1);
        ig_node_set_vector(ctx, l1, p1.cmds, p1.count,
                           stroke_only ? none : ig_rgba_a(dark, 0.85f), ig_rgba_a(sec, 0.88f), 2.2f);
        ig_node_set_vector_viewbox(ctx, l1, 120.0f, 120.0f);
    }
    if (ig_node_is_alive(ctx, l2)) {
        ig_node_set_vector(ctx, l2, p2.cmds, p2.count, ig_rgba_a(hi, 0.90f), ig_rgba_a(acc, 0.92f), 1.5f);
        ig_node_set_vector_viewbox(ctx, l2, 120.0f, 120.0f);
    }
    ig_path_free(&p0); ig_path_free(&p1); ig_path_free(&p2);
}

static void ex_swamp_push_shader_uniforms(ig_ctx_t *ctx, ex_swamp_rt_t *rt,
                                          int32_t ti, int32_t vmode, int32_t stage_mode) {
    const ig_theme_t *th = ig_ctx_theme(ctx);
    if (!th || !rt) return;
    ig_rgba_t acc = ex_swamp_track_accent(th, ti);
    bool viz_on   = (vmode >= 0 && vmode < 3);
    int  mode_eff = viz_on ? vmode : 0;

    if (ig_node_is_alive(ctx, rt->ambient_shader)) {
        float amb_alpha = (stage_mode == 1) ? 0.14f : (th->is_dark ? 0.36f : 0.40f);
        float p[IG_SHADER_MAX_PARAMS];
        site_viz_pack_params(&rt->sim, mode_eff, false, 0.42f, 1.0f, true, acc, amb_alpha, 0.20f, p);
        ig_shader_canvas_set_params(ctx, rt->ambient_shader, p, IG_SHADER_MAX_PARAMS);
        ig_node_set_opacity(ctx, rt->ambient_shader, viz_on ? 1.0f : 0.0f);
    }
    if (ig_node_is_alive(ctx, rt->showcase_shader)) {
        float p[IG_SHADER_MAX_PARAMS];
        site_viz_pack_params(&rt->sim, mode_eff, true, 0.50f, 1.0f, true, acc, viz_on ? 0.96f : 0.16f, 0.24f, p);
        ig_shader_canvas_set_params(ctx, rt->showcase_shader, p, IG_SHADER_MAX_PARAMS);
    }
    if (stage_mode == 1 && vmode == 2 && ig_node_is_alive(ctx, rt->radial_disc)) {
        ig_style_t st = *ig_node_get_style(ctx, rt->radial_disc);
        st.has_transform     = true;
        st.transform         = ig_affine_identity();
        st.transform.rot_rad = rt->sim.radial_angle * 0.55f;
        ig_node_set_style(ctx, rt->radial_disc, &st);
    }
}

static void ex_swamp_on_art_xfade_frame(ig_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    (void)now_ms;
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    if (!rt || !ig_node_is_alive(ctx, rt->art_canvas)) return;
    rt->art_xfade_t = ig_clampf(rt->art_xfade_t + (float)dt_sec * 3.8f, 0.0f, 1.0f);
    float ap[IG_SHADER_MAX_PARAMS];
    site_viz_pack_art_xfade(rt->art_xfade_t, ap);
    ig_shader_canvas_set_params(ctx, rt->art_canvas, ap, IG_SHADER_MAX_PARAMS);
    if (rt->art_xfade_t >= 1.0f) {
        ig_sig_set_bool(ctx, rt->art_xfade_anim, false);
    }
}

static void ex_swamp_on_frame(ig_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    (void)now_ms;
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    if (!rt || !rt->app || !ig_sig_get_bool(ctx, rt->app->ex_swamp_playing)) return;
    site_app_t *app = rt->app;
    int32_t ti = ig_sig_get_i32(ctx, app->ex_swamp_track);
    if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;

    site_viz_step(&rt->sim, dt_sec, ti, 1.0f, 1.0f);
    ex_swamp_push_shader_uniforms(ctx, rt, ti,
                                  ig_sig_get_i32(ctx, app->ex_swamp_viz_mode),
                                  ig_sig_get_i32(ctx, app->ex_swamp_stage_mode));
    if (rt->seek_scrubbing) return;

    float dur = k_swamp_tracks[ti].dur_sec;
    rt->play_pos_sec += (float)dt_sec;
    if (rt->play_pos_sec >= dur) {
        if (ig_sig_get_bool(ctx, app->ex_swamp_repeat)) {
            rt->play_pos_sec = 0.0f;
            rt->last_disp_sec = -1;
            IG_BATCH(ctx) {
                ig_sig_set_f32(ctx, app->ex_swamp_pos_sec, 0.0f);
                ig_sig_set_f32(ctx, rt->seek_frac_sig, 0.0f);
            }
        } else {
            ex_swamp_step_queue(ctx, rt, 1);
            rt->play_pos_sec  = ig_sig_get_f32(ctx, app->ex_swamp_pos_sec);
            rt->last_disp_sec = (int)rt->play_pos_sec;
        }
        return;
    }

    float sfrac = ig_clampf(dur > 0.0f ? rt->play_pos_sec / dur : 0.0f, 0.0f, 1.0f);
    ig_sig_set_f32(ctx, rt->seek_frac_sig, sfrac);
    int disp_sec = (int)rt->play_pos_sec;
    if (disp_sec != rt->last_disp_sec) {
        rt->last_disp_sec = disp_sec;
        ig_sig_set_f32(ctx, app->ex_swamp_pos_sec, rt->play_pos_sec);
    }
}

static void ex_swamp_drawer_close_watch(ig_ctx_t *ctx, void *ud) {
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    if (!rt || !rt->app) return;
    bool is_open = ig_sig_get_bool(ctx, rt->drawer_open_sig);
    if (rt->syncing_drawer) return;
    if (!is_open && ig_sig_get_i32(ctx, rt->app->ex_swamp_drawer) != 0) {
        IG_UNTRACK(ctx) {
            ig_sig_set_i32(ctx, rt->app->ex_swamp_drawer, 0);
        }
    }
}

#endif /* IGNI_FLAGSHIP_SITE_EX_MUSIC_CORE_H */
