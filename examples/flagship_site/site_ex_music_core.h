#ifndef IGNI_FLAGSHIP_SITE_EX_MUSIC_CORE_H
#define IGNI_FLAGSHIP_SITE_EX_MUSIC_CORE_H
/* ============================================================================================
 * APP 1: SWAMPBOX — FULL-BLEED ATMOSPHERIC MINI-PLAYER (#/examples/swampbox)
 * ============================================================================================ */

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

static void ex_swamp_select_track(ig_ctx_t *ctx, site_app_t *app, int32_t next_idx) {
    if (next_idx < 0) next_idx = (int32_t)EX_SWAMP_TRACK_COUNT - 1;
    if ((uint32_t)next_idx >= EX_SWAMP_TRACK_COUNT) next_idx = 0;
    IG_BATCH(ctx) {
        ig_sig_set_i32(ctx, app->ex_swamp_track, next_idx);
        ig_sig_set_f32(ctx, app->ex_swamp_pos_sec, (next_idx == 0) ? 114.0f : 32.0f);
    }
}

static void ex_swamp_on_play_toggle(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    bool next = !ig_sig_get_bool(ev->ctx, app->ex_swamp_playing);
    ig_sig_set_bool(ev->ctx, app->ex_swamp_playing, next);
}

static void ex_swamp_on_prev(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ex_swamp_select_track(ev->ctx, app, ig_sig_get_i32(ev->ctx, app->ex_swamp_track) - 1);
}

static void ex_swamp_on_next(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t cur = ig_sig_get_i32(ev->ctx, app->ex_swamp_track);
    int32_t step = ig_sig_get_bool(ev->ctx, app->ex_swamp_shuffle) ? 2 : 1;
    ex_swamp_select_track(ev->ctx, app, (cur + step) % (int32_t)EX_SWAMP_TRACK_COUNT);
}

static void ex_swamp_on_shuffle(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ig_sig_set_bool(ev->ctx, app->ex_swamp_shuffle, !ig_sig_get_bool(ev->ctx, app->ex_swamp_shuffle));
}

static void ex_swamp_on_repeat(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ig_sig_set_bool(ev->ctx, app->ex_swamp_repeat, !ig_sig_get_bool(ev->ctx, app->ex_swamp_repeat));
}

static void ex_swamp_on_cycle_stage_viz(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t cur = ig_sig_get_i32(ev->ctx, app->ex_swamp_viz_mode);
    ig_sig_set_i32(ev->ctx, app->ex_swamp_viz_mode, (cur >= 3) ? 0 : ((cur + 1) % 3));
}

static void ex_swamp_on_toggle_coverflow(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ig_sig_set_bool(ev->ctx, app->ex_swamp_coverflow, !ig_sig_get_bool(ev->ctx, app->ex_swamp_coverflow));
}

static void ex_swamp_on_quick_actions(ig_ev_t *ev, void *ud) {
    (void)ev;
    site_app_t *app = (site_app_t *)ud;
    if (app && app->palette) ig_palette_open(app->palette);
}

static void ex_swamp_on_like(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t cur = ig_sig_get_i32(ev->ctx, app->ex_swamp_liked);
    ig_sig_set_i32(ev->ctx, app->ex_swamp_liked, cur == 1 ? 0 : 1);
}

static void ex_swamp_on_dislike(ig_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t cur = ig_sig_get_i32(ev->ctx, app->ex_swamp_liked);
    ig_sig_set_i32(ev->ctx, app->ex_swamp_liked, cur == -1 ? 0 : -1);
}

typedef struct {
    site_app_t *app;
    int32_t     idx;
    ig_sig_t   open_sig;
} ex_swamp_idx_ud_t;

static void ex_swamp_on_disc_click(ig_ev_t *ev, void *ud) {
    ex_swamp_idx_ud_t *du = (ex_swamp_idx_ud_t *)ud;
    if (!du || !du->app) return;
    ex_swamp_select_track(ev->ctx, du->app, du->idx);
}

static void ex_swamp_on_disc_key(ig_ev_t *ev, void *ud) {
    ex_swamp_idx_ud_t *du = (ex_swamp_idx_ud_t *)ud;
    if (!du || !du->app) return;
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        ex_swamp_select_track(ev->ctx, du->app, du->idx);
        ev->prevent_default = true;
    }
}

static void ex_swamp_on_drawer_toggle(ig_ev_t *ev, void *ud) {
    ex_swamp_idx_ud_t *du = (ex_swamp_idx_ud_t *)ud;
    if (!du || !du->app) return;
    int32_t cur  = ig_sig_get_i32(ev->ctx, du->app->ex_swamp_drawer);
    int32_t next = (cur == du->idx) ? 0 : du->idx;
    IG_BATCH(ev->ctx) {
        ig_sig_set_i32(ev->ctx, du->app->ex_swamp_drawer, next);
        if (!ig_sig_is_null(du->open_sig)) {
            ig_sig_set_bool(ev->ctx, du->open_sig, next != 0);
        }
    }
}

static void ex_swamp_on_wheel_slot_click(ig_ev_t *ev, void *ud) {
    ex_swamp_idx_ud_t *du = (ex_swamp_idx_ud_t *)ud;
    if (!du || !du->app) return;
    int32_t cur = ig_sig_get_i32(ev->ctx, du->app->ex_swamp_track);
    int32_t target = (cur + (du->idx - 2) + (int32_t)EX_SWAMP_TRACK_COUNT) % (int32_t)EX_SWAMP_TRACK_COUNT;
    ex_swamp_select_track(ev->ctx, du->app, target);
}

static void ex_swamp_on_wheel_slot_key(ig_ev_t *ev, void *ud) {
    ex_swamp_idx_ud_t *du = (ex_swamp_idx_ud_t *)ud;
    if (!du || !du->app) return;
    if (ev->key == IG_KEY_ENTER || ev->key == IG_KEY_SPACE) {
        int32_t cur = ig_sig_get_i32(ev->ctx, du->app->ex_swamp_track);
        int32_t target = (cur + (du->idx - 2) + (int32_t)EX_SWAMP_TRACK_COUNT) % (int32_t)EX_SWAMP_TRACK_COUNT;
        ex_swamp_select_track(ev->ctx, du->app, target);
        ev->prevent_default = true;
    }
}

/* Bespoke multi-layered 2D vector album art generator (5 distinct moods, zero duplicate triangles!) */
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
        /* Nocturnal Skyline & Reflective Horizon */
        ig_path_circle(&p0, 78.0f, 34.0f, 22.0f);
        ig_path_rounded_rect(&p0, 6.0f, 48.0f, 16.0f, 34.0f, 2.0f);
        ig_path_rounded_rect(&p0, 26.0f, 32.0f, 18.0f, 50.0f, 2.0f);
        ig_path_rounded_rect(&p0, 48.0f, 42.0f, 14.0f, 40.0f, 2.0f);
        ig_path_rounded_rect(&p0, 96.0f, 38.0f, 18.0f, 44.0f, 2.0f);
        /* Twilight water/asphalt horizon plane */
        ig_path_move_to(&p1, 0.0f, 80.0f);  ig_path_line_to(&p1, 120.0f, 80.0f);
        ig_path_line_to(&p1, 120.0f, 120.0f); ig_path_line_to(&p1, 0.0f, 120.0f);
        ig_path_close(&p1);
        /* Crisp shimmering water reflection streaks & skyline beacons */
        ig_path_rounded_rect(&p2, 22.0f, 88.0f, 56.0f, 3.0f, 1.5f);
        ig_path_rounded_rect(&p2, 46.0f, 96.0f, 48.0f, 2.8f, 1.4f);
        ig_path_rounded_rect(&p2, 16.0f, 105.0f, 34.0f, 2.5f, 1.2f);
        ig_path_rounded_rect(&p2, 64.0f, 109.0f, 38.0f, 2.5f, 1.2f);
        ig_path_circle(&p2, 78.0f, 34.0f, 11.0f);
    } else if (style == 1) {
        /* Amber Vinyl Rings */
        ig_path_circle(&p0, 60.0f, 60.0f, 48.0f);
        ig_path_circle(&p1, 60.0f, 60.0f, 36.0f);
        ig_path_circle(&p1, 60.0f, 60.0f, 24.0f);
        ig_path_circle(&p2, 60.0f, 60.0f, 12.0f);
        ig_path_circle(&p2, 60.0f, 60.0f, 3.5f);
    } else if (style == 2) {
        /* Deep Oceanic Rings */
        ig_path_circle(&p0, 60.0f, 68.0f, 44.0f);
        ig_path_circle(&p0, 60.0f, 68.0f, 28.0f);
        for (int w = 0; w < 3; w++) {
            float y = 28.0f + (float)w * 26.0f;
            ig_path_move_to(&p1, 8.0f, y);
            ig_path_cubic_to(&p1, 36.0f, y - 14.0f, 84.0f, y + 14.0f, 112.0f, y);
        }
        ig_path_circle(&p2, 60.0f, 68.0f, 9.0f);
        ig_path_circle(&p2, 34.0f, 38.0f, 5.0f);
    } else if (style == 3) {
        /* Crimson Prism */
        ig_path_move_to(&p0, 60.0f, 16.0f);
        ig_path_line_to(&p0, 104.0f, 96.0f);
        ig_path_line_to(&p0, 16.0f, 96.0f);
        ig_path_close(&p0);
        ig_path_move_to(&p1, 8.0f, 64.0f);   ig_path_line_to(&p1, 44.0f, 58.0f);
        ig_path_move_to(&p1, 76.0f, 54.0f);  ig_path_line_to(&p1, 114.0f, 38.0f);
        ig_path_move_to(&p1, 78.0f, 62.0f);  ig_path_line_to(&p1, 114.0f, 64.0f);
        ig_path_move_to(&p1, 80.0f, 70.0f);  ig_path_line_to(&p1, 114.0f, 88.0f);
        ig_path_circle(&p2, 60.0f, 62.0f, 10.0f);
    } else {
        /* Sunset Synthwave Horizon */
        ig_path_circle(&p0, 60.0f, 48.0f, 30.0f);
        for (int g = 0; g < 4; g++) {
            float y = 76.0f + (float)g * 11.0f;
            ig_path_move_to(&p1, 4.0f, y);
            ig_path_line_to(&p1, 116.0f, y);
        }
        for (int k = -2; k <= 2; k++) {
            ig_path_move_to(&p1, 60.0f + (float)k * 10.0f, 76.0f);
            ig_path_line_to(&p1, 60.0f + (float)k * 28.0f, 116.0f);
        }
        ig_path_rounded_rect(&p2, 28.0f, 50.0f, 64.0f, 4.0f, 2.0f);
        ig_path_rounded_rect(&p2, 34.0f, 60.0f, 52.0f, 4.0f, 2.0f);
    }

    if (ig_node_is_alive(ctx, l0)) {
        ig_node_set_vector(ctx, l0, p0.cmds, p0.count, ig_rgba_a(acc, 0.72f), ig_rgba_a(sec, 0.60f), 1.8f);
        ig_node_set_vector_viewbox(ctx, l0, 120.0f, 120.0f);
    }
    if (ig_node_is_alive(ctx, l1)) {
        bool stroke_only = (style == 1 || style == 2 || style == 3 || style == 4);
        ig_node_set_vector(ctx, l1, p1.cmds, p1.count,
                            stroke_only ? none : ig_rgba_a(dark, 0.85f),
                            ig_rgba_a(sec, 0.88f), 2.2f);
        ig_node_set_vector_viewbox(ctx, l1, 120.0f, 120.0f);
    }
    if (ig_node_is_alive(ctx, l2)) {
        ig_node_set_vector(ctx, l2, p2.cmds, p2.count, ig_rgba_a(hi, 0.90f), ig_rgba_a(acc, 0.92f), 1.5f);
        ig_node_set_vector_viewbox(ctx, l2, 120.0f, 120.0f);
    }

    ig_path_free(&p0);
    ig_path_free(&p1);
    ig_path_free(&p2);
}

/* Tactile Scrubber & Volume Drag Handlers (0 layout passes!) */
typedef struct {
    site_app_t *app;
    ig_node_t  track_node;
    bool        is_volume;
    bool        dragging;
} ex_swamp_scrub_rt_t;

static void ex_swamp_scrub_apply_x(ig_ctx_t *ctx, ex_swamp_scrub_rt_t *sr, float px) {
    ig_rect_t r = ig_node_rect(ctx, sr->track_node);
    if (r.w <= 1.0f) return;
    float frac = ig_clampf((px - r.x) / r.w, 0.0f, 1.0f);
    if (sr->is_volume) {
        ig_sig_set_f32(ctx, sr->app->ex_swamp_vol, frac);
    } else {
        int32_t ti = ig_sig_get_i32(ctx, sr->app->ex_swamp_track);
        if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
        ig_sig_set_f32(ctx, sr->app->ex_swamp_pos_sec, frac * k_swamp_tracks[ti].dur_sec);
    }
}

static void ex_swamp_scrub_down(ig_ev_t *ev, void *ud) {
    ex_swamp_scrub_rt_t *sr = (ex_swamp_scrub_rt_t *)ud;
    sr->dragging = true;
    ig_pointer_capture(ev->ctx, sr->track_node);
    ex_swamp_scrub_apply_x(ev->ctx, sr, ev->x);
}

static void ex_swamp_scrub_move(ig_ev_t *ev, void *ud) {
    ex_swamp_scrub_rt_t *sr = (ex_swamp_scrub_rt_t *)ud;
    if (!sr->dragging) return;
    ex_swamp_scrub_apply_x(ev->ctx, sr, ev->x);
}

static void ex_swamp_scrub_up(ig_ev_t *ev, void *ud) {
    ex_swamp_scrub_rt_t *sr = (ex_swamp_scrub_rt_t *)ud;
    if (!sr->dragging) return;
    sr->dragging = false;
    ig_pointer_release(ev->ctx);
}

static void ex_swamp_scrub_key(ig_ev_t *ev, void *ud) {
    ex_swamp_scrub_rt_t *sr = (ex_swamp_scrub_rt_t *)ud;
    if (sr->is_volume) {
        float v = ig_sig_get_f32(ev->ctx, sr->app->ex_swamp_vol);
        if (ev->key == IG_KEY_LEFT)       v = ig_clampf(v - 0.05f, 0.0f, 1.0f);
        else if (ev->key == IG_KEY_RIGHT) v = ig_clampf(v + 0.05f, 0.0f, 1.0f);
        else return;
        ig_sig_set_f32(ev->ctx, sr->app->ex_swamp_vol, v);
        ev->prevent_default = true;
    } else {
        int32_t ti = ig_sig_get_i32(ev->ctx, sr->app->ex_swamp_track);
        if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
        float dur = k_swamp_tracks[ti].dur_sec;
        float pos = ig_sig_get_f32(ev->ctx, sr->app->ex_swamp_pos_sec);
        if (ev->key == IG_KEY_LEFT)       pos = ig_clampf(pos - 10.0f, 0.0f, dur);
        else if (ev->key == IG_KEY_RIGHT) pos = ig_clampf(pos + 10.0f, 0.0f, dur);
        else if (ev->key == IG_KEY_HOME)  pos = 0.0f;
        else if (ev->key == IG_KEY_END)   pos = dur;
        else return;
        ig_sig_set_f32(ev->ctx, sr->app->ex_swamp_pos_sec, pos);
        ev->prevent_default = true;
    }
}

typedef struct {
    site_app_t     *app;
    ig_node_t      canvas;
    ig_shader_t    viz_shader;
    site_viz_sim_t  sim;
    int32_t         last_sim_track;
    float           play_pos_sec;
    int             last_disp_sec;
    ig_node_t      ambient_shader;
    ig_image_t     album_imgs[EX_SWAMP_TRACK_COUNT];
    ig_node_t      backdrop_img;
    ig_node_t      art_img_node;
    ig_node_t      radial_img_node;
    ig_node_t      cd_stage;
    ig_node_t      showcase_stage;
    ig_node_t      showcase_shader;
    ig_node_t      radial_disc;
    ig_node_t      art_box;
    ig_node_t      disc_btns[EX_SWAMP_TRACK_COUNT];
    ig_node_t      disc_l0[EX_SWAMP_TRACK_COUNT];
    ig_node_t      disc_l1[EX_SWAMP_TRACK_COUNT];
    ig_node_t      disc_l2[EX_SWAMP_TRACK_COUNT];
    ig_node_t      seek_fill, seek_thumb;
    ig_node_t      vol_fill, vol_thumb, speaker_vec;
    ig_node_t      play_btn, play_glyph;
    ig_node_t      shuffle_btn, prev_btn, next_btn, repeat_btn, like_btn, dislike_btn;
    ig_node_t      shuffle_vec, prev_vec, next_vec, repeat_vec, like_vec, dislike_vec;
    ig_node_t      cf_btn, quick_btn;
    ig_node_t      codec_pill, codec_txt, offline_pill, offline_txt;
    ig_node_t      dock_btns[5];
    ig_node_t      dock_txts[5];
    ig_sig_t       drawer_open_sig;
    ig_node_t      drawer_dlg;
    bool            syncing_drawer;
} ex_swamp_rt_t;

static void ex_swamp_push_shader_uniforms(ig_ctx_t *ctx, ex_swamp_rt_t *rt,
                                          int32_t ti, int32_t vmode, int32_t stage_mode) {
    const ig_theme_t *th = ig_ctx_theme(ctx);
    if (!th || !rt) return;
    ig_rgba_t acc = ex_swamp_track_accent(th, ti);
    bool viz_on = (vmode >= 0 && vmode < 3);
    int  mode_eff = viz_on ? vmode : 0;

    if (ig_node_is_alive(ctx, rt->ambient_shader)) {
        float amb_alpha = (stage_mode == 1)
                        ? (th->is_dark ? 0.14f : 0.14f)
                        : (th->is_dark ? 0.36f : 0.40f);
        float p[IG_SHADER_MAX_PARAMS];
        site_viz_pack_params(&rt->sim, mode_eff, false, 0.42f, 1.0f,
                             true, acc, amb_alpha, 0.20f, p);
        ig_shader_canvas_set_params(ctx, rt->ambient_shader, p, IG_SHADER_MAX_PARAMS);
        ig_node_set_opacity(ctx, rt->ambient_shader, viz_on ? 1.0f : 0.0f);
    }

    if (ig_node_is_alive(ctx, rt->showcase_shader)) {
        float p[IG_SHADER_MAX_PARAMS];
        site_viz_pack_params(&rt->sim, mode_eff, true, 0.50f, 1.0f,
                             true, acc, viz_on ? 0.96f : 0.16f, 0.24f, p);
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

static void ex_swamp_on_frame(ig_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    (void)now_ms;
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    if (!rt || !rt->app) return;
    site_app_t *app = rt->app;
    if (!ig_sig_get_bool(ctx, app->ex_swamp_playing)) return;

    int32_t ti = ig_sig_get_i32(ctx, app->ex_swamp_track);
    if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
    int32_t vmode      = ig_sig_get_i32(ctx, app->ex_swamp_viz_mode);
    int32_t stage_mode = ig_sig_get_i32(ctx, app->ex_swamp_stage_mode);

    /* Advance Swampbox dt-normalized GPU visualizer physics (0 layout passes!) */
    site_viz_step(&rt->sim, dt_sec, ti, 1.0f, 1.0f);
    ex_swamp_push_shader_uniforms(ctx, rt, ti, vmode, stage_mode);

    /* Smooth paint-only playback scrub progression (layout_passes_delta == 0!) */
    float dur = k_swamp_tracks[ti].dur_sec;
    rt->play_pos_sec += (float)dt_sec;
    if (rt->play_pos_sec >= dur) {
        if (ig_sig_get_bool(ctx, app->ex_swamp_repeat)) {
            rt->play_pos_sec = 0.0f;
            rt->last_disp_sec = -1;
            ig_sig_set_f32(ctx, app->ex_swamp_pos_sec, 0.0f);
        } else {
            int32_t nxt = ig_sig_get_bool(ctx, app->ex_swamp_shuffle)
                ? (ti + 2) % (int32_t)EX_SWAMP_TRACK_COUNT
                : (ti + 1) % (int32_t)EX_SWAMP_TRACK_COUNT;
            ex_swamp_select_track(ctx, app, nxt);
            rt->play_pos_sec  = (nxt == 0) ? 114.0f : 32.0f;
            rt->last_disp_sec = (int)rt->play_pos_sec;
        }
        return;
    }

    float sfrac = ig_clampf(dur > 0.0f ? rt->play_pos_sec / dur : 0.0f, 0.0f, 1.0f);
    const ig_theme_t  *th  = ig_ctx_theme(ctx);
    const ig_tokens_t *tok = ig_ctx_tokens(ctx);
    if (th && tok) {
        ig_rgba_t bar_col = ig_wcag_adapt_fg(ex_swamp_track_accent(th, ti), tok->surface_base, th, 3.2f);
        ex_mc_set_bar_paint(ctx, rt->seek_fill, sfrac, bar_col);
        if (ig_node_is_alive(ctx, rt->seek_thumb)) {
            ig_style_t st = *ig_node_get_style(ctx, rt->seek_thumb);
            st.use_paint_slide = true;
            st.paint_slide_x   = sfrac;
            ig_node_set_style(ctx, rt->seek_thumb, &st);
        }
    }
    int disp_sec = (int)rt->play_pos_sec;
    if (disp_sec != rt->last_disp_sec) {
        rt->last_disp_sec = disp_sec;
        ig_sig_set_f32(ctx, app->ex_swamp_pos_sec, rt->play_pos_sec);
    }
}

static void ex_swamp_draw_media_glyphs(ig_ctx_t *ctx, ex_swamp_rt_t *rt,
                                       const ig_theme_t *th, const ig_tokens_t *tok,
                                       ig_rgba_t acc, bool shuf, bool rep, int32_t liked) {
    ig_rgba_t none = ig_rgba(0.0f, 0.0f, 0.0f, 0.0f);
    ig_rgba_t c_norm = tok->fg_primary;
    ig_rgba_t c_shuf = shuf ? ex_col_pill_fg(th, acc, ex_col_pill_bg(tok, acc, true)) : c_norm;
    ig_rgba_t c_rep  = rep  ? ex_col_pill_fg(th, acc, ex_col_pill_bg(tok, acc, true)) : c_norm;
    ig_rgba_t c_like = (liked == 1)  ? ex_col_pill_fg(th, acc, ex_col_pill_bg(tok, acc, true)) : c_norm;
    ig_rgba_t c_dis  = (liked == -1) ? ex_col_pill_fg(th, th->crimson, ex_col_pill_bg(tok, th->crimson, true)) : c_norm;

    /* Shuffle: crossed arrows */
    if (ig_node_is_alive(ctx, rt->shuffle_vec)) {
        ig_path_t p; ig_path_init(&p, ig_alloc_default());
        ig_path_move_to(&p, 3.5f, 7.0f);  ig_path_line_to(&p, 8.0f, 7.0f);
        ig_path_line_to(&p, 14.5f, 17.0f); ig_path_line_to(&p, 20.0f, 17.0f);
        ig_path_move_to(&p, 17.5f, 14.5f); ig_path_line_to(&p, 20.5f, 17.0f); ig_path_line_to(&p, 17.5f, 19.5f);
        ig_path_move_to(&p, 3.5f, 17.0f); ig_path_line_to(&p, 8.0f, 17.0f);
        ig_path_line_to(&p, 14.5f, 7.0f);  ig_path_line_to(&p, 20.0f, 7.0f);
        ig_path_move_to(&p, 17.5f, 4.5f);  ig_path_line_to(&p, 20.5f, 7.0f);  ig_path_line_to(&p, 17.5f, 9.5f);
        ig_node_set_vector(ctx, rt->shuffle_vec, p.cmds, p.count, none, c_shuf, 1.9f);
        ig_node_set_vector_viewbox(ctx, rt->shuffle_vec, 24.0f, 24.0f);
        ig_path_free(&p);
    }
    /* Previous Track: vertical bar + left-pointing triangle */
    if (ig_node_is_alive(ctx, rt->prev_vec)) {
        ig_path_t p; ig_path_init(&p, ig_alloc_default());
        ig_path_rounded_rect(&p, 4.5f, 5.5f, 2.6f, 13.0f, 0.8f);
        ig_path_move_to(&p, 19.0f, 5.5f);
        ig_path_line_to(&p, 9.2f, 12.0f);
        ig_path_line_to(&p, 19.0f, 18.5f);
        ig_path_close(&p);
        ig_node_set_vector(ctx, rt->prev_vec, p.cmds, p.count, c_norm, none, 0.0f);
        ig_node_set_vector_viewbox(ctx, rt->prev_vec, 24.0f, 24.0f);
        ig_path_free(&p);
    }
    /* Next Track: right-pointing triangle + vertical bar */
    if (ig_node_is_alive(ctx, rt->next_vec)) {
        ig_path_t p; ig_path_init(&p, ig_alloc_default());
        ig_path_move_to(&p, 5.0f, 5.5f);
        ig_path_line_to(&p, 14.8f, 12.0f);
        ig_path_line_to(&p, 5.0f, 18.5f);
        ig_path_close(&p);
        ig_path_rounded_rect(&p, 16.9f, 5.5f, 2.6f, 13.0f, 0.8f);
        ig_node_set_vector(ctx, rt->next_vec, p.cmds, p.count, c_norm, none, 0.0f);
        ig_node_set_vector_viewbox(ctx, rt->next_vec, 24.0f, 24.0f);
        ig_path_free(&p);
    }
    /* Repeat: looping arrows */
    if (ig_node_is_alive(ctx, rt->repeat_vec)) {
        ig_path_t p; ig_path_init(&p, ig_alloc_default());
        ig_path_move_to(&p, 4.5f, 11.0f); ig_path_line_to(&p, 4.5f, 8.5f);
        ig_path_quad_to(&p, 4.5f, 6.5f, 7.0f, 6.5f);
        ig_path_line_to(&p, 19.0f, 6.5f);
        ig_path_move_to(&p, 16.2f, 4.0f); ig_path_line_to(&p, 19.5f, 6.5f); ig_path_line_to(&p, 16.2f, 9.0f);
        ig_path_move_to(&p, 19.5f, 13.0f); ig_path_line_to(&p, 19.5f, 15.5f);
        ig_path_quad_to(&p, 19.5f, 17.5f, 17.0f, 17.5f);
        ig_path_line_to(&p, 5.0f, 17.5f);
        ig_path_move_to(&p, 7.8f, 15.0f); ig_path_line_to(&p, 4.5f, 17.5f); ig_path_line_to(&p, 7.8f, 20.0f);
        ig_node_set_vector(ctx, rt->repeat_vec, p.cmds, p.count, none, c_rep, 1.9f);
        ig_node_set_vector_viewbox(ctx, rt->repeat_vec, 24.0f, 24.0f);
        ig_path_free(&p);
    }
    /* Like: Heart */
    if (ig_node_is_alive(ctx, rt->like_vec)) {
        ig_path_t p; ig_path_init(&p, ig_alloc_default());
        ig_path_move_to(&p, 12.0f, 19.5f);
        ig_path_cubic_to(&p, 5.0f, 14.5f, 3.8f, 9.5f, 6.8f, 6.6f);
        ig_path_cubic_to(&p, 8.8f, 4.8f, 11.2f, 5.8f, 12.0f, 7.8f);
        ig_path_cubic_to(&p, 12.8f, 5.8f, 15.2f, 4.8f, 17.2f, 6.6f);
        ig_path_cubic_to(&p, 20.2f, 9.5f, 19.0f, 14.5f, 12.0f, 19.5f);
        ig_path_close(&p);
        ig_node_set_vector(ctx, rt->like_vec, p.cmds, p.count,
                            (liked == 1) ? c_like : none, c_like, 1.9f);
        ig_node_set_vector_viewbox(ctx, rt->like_vec, 24.0f, 24.0f);
        ig_path_free(&p);
    }
    /* Dislike: Thumbs-down chevron + slash */
    if (ig_node_is_alive(ctx, rt->dislike_vec)) {
        ig_path_t p; ig_path_init(&p, ig_alloc_default());
        ig_path_move_to(&p, 6.0f, 6.5f);  ig_path_line_to(&p, 16.5f, 6.5f);
        ig_path_line_to(&p, 18.5f, 12.5f); ig_path_line_to(&p, 13.0f, 12.5f);
        ig_path_line_to(&p, 12.2f, 18.5f); ig_path_line_to(&p, 10.2f, 18.5f);
        ig_path_line_to(&p, 9.5f, 12.5f);  ig_path_line_to(&p, 6.0f, 12.5f);
        ig_path_close(&p);
        ig_node_set_vector(ctx, rt->dislike_vec, p.cmds, p.count,
                            (liked == -1) ? c_dis : none, c_dis, 1.8f);
        ig_node_set_vector_viewbox(ctx, rt->dislike_vec, 24.0f, 24.0f);
        ig_path_free(&p);
    }
}

static void ex_swamp_drawer_close_watch(ig_ctx_t *ctx, void *ud) {
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    if (!rt || !rt->app) return;
    /* Always read drawer_open_sig FIRST so syncing_drawer never drops the reactive subscription! */
    bool is_open = ig_sig_get_bool(ctx, rt->drawer_open_sig);
    if (rt->syncing_drawer) return;
    if (!is_open && ig_sig_get_i32(ctx, rt->app->ex_swamp_drawer) != 0) {
        IG_UNTRACK(ctx) {
            ig_sig_set_i32(ctx, rt->app->ex_swamp_drawer, 0);
        }
    }
}
#endif /* IGNI_FLAGSHIP_SITE_EX_MUSIC_CORE_H */
