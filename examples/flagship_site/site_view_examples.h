#ifndef IGNITE_FLAGSHIP_SITE_VIEW_EXAMPLES_H
#define IGNITE_FLAGSHIP_SITE_VIEW_EXAMPLES_H

#include "site_state.h"

/* ==================== Section 3b: Real App Examples Showcase (#/examples/<slug>) ====================
 * 100% pure ISO C11 — ZERO OS/POSIX headers, ZERO #ifdef __wasm__ UI divergence.
 * Proves Ignite UI builds dense, interactive desktop applications identically on Native Linux & WASM:
 *   0. Swampbox     — Hi-Fi Music Player (waveform scrubber, vector album art, 3-band live EQ)
 *   1. Multicast    — Live Stream & Network Topology Chart (vector DAG, live node inspector)
 *   2. System Mon   — Multi-core CPU, Memory/Swap gauges, sparklines, sortable Process Table
 *   3. Notes        — Split-pane Markdown/Code workspace (full-body search, undo/redo, gap buffer)
 *   4. Steam Island — Game Library & Controller Launcher (vector cover grid, launch detail drawer)
 */

static const site_ex_page_t k_site_ex_pages[SITE_EX_COUNT] = {
    {
        "swampbox",
        "Swampbox",
        "Swampbox Audio",
        "Audio  -  PipeWire",
        "Lossless hi-fi music player with interactive waveform scrubbing, vector cover art, and a live 3-band EQ curve.",
        "FLAC 24/96",
        IUI_ICON_PLAY
    },
    {
        "multicast",
        "Multicast",
        "Multicast Router",
        "Stream  -  Topology",
        "Multi-destination broadcast router with an interactive vector pipeline graph and live node telemetry inspector.",
        "NVENC DAG",
        IUI_ICON_LAYERS
    },
    {
        "sysmon",
        "System Monitor",
        "System Monitor",
        "Telemetry  -  System",
        "Multi-core CPU gauges, memory and swap sparklines, and a filterable, sortable process table with inspector.",
        "8-Core Live",
        IUI_ICON_TERMINAL
    },
    {
        "notes",
        "Notes",
        "Notes Workspace",
        "Editor  -  Gap Buffer",
        "Split-pane markdown and code scratchpad with live full-body search, gap-buffer editing, and undo/redo.",
        "UTF-8 Doc",
        IUI_ICON_CODE
    },
    {
        "steam-island",
        "Steam Island",
        "Steam Island",
        "Launcher  -  Deck UI",
        "Controller-ready game library with bespoke 2D vector cover cards, category filters, and slide-in launch drawer.",
        "Vulkan / Deck",
        IUI_ICON_WINDOW
    },
};

static const site_ex_page_t *site_get_ex_page(uint32_t idx) {
    if (idx >= SITE_EX_COUNT) idx = 0u;
    return &k_site_ex_pages[idx];
}

/* ==================== Shared Timer Cleanup Helper ==================== */

static void ex_cancel_timer(iui_ctx_t *ctx, iui_timer_t *t) {
    if (!ctx || !t) return;
    if (!iui_timer_is_null(*t)) {
        iui_timer_cancel(ctx, *t);
        *t = IUI_TIMER_NULL;
    }
}

static void ex_cleanup_all_timers(void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!app || !app->ctx) return;
    ex_cancel_timer(app->ctx, &app->ex_swamp_timer);
    ex_cancel_timer(app->ctx, &app->ex_mc_timer);
    ex_cancel_timer(app->ctx, &app->ex_sys_timer);
    if (iui_sig_is_alive(app->ctx, app->ex_swamp_playing)) iui_sig_set_bool(app->ctx, app->ex_swamp_playing, false);
    if (iui_sig_is_alive(app->ctx, app->ex_mc_live))       iui_sig_set_bool(app->ctx, app->ex_mc_live, false);
    if (iui_sig_is_alive(app->ctx, app->ex_sys_live))      iui_sig_set_bool(app->ctx, app->ex_sys_live, false);
}

static void ex_cleanup_docs(site_app_t *app) {
    if (!app || !app->ctx) return;
    ex_cleanup_all_timers(app);
    if (iui_doc_is_alive(app->ctx, app->ex_swamp_search_doc)) iui_doc_destroy(app->ctx, app->ex_swamp_search_doc);
    if (iui_doc_is_alive(app->ctx, app->ex_sys_filter_doc))   iui_doc_destroy(app->ctx, app->ex_sys_filter_doc);
    if (iui_doc_is_alive(app->ctx, app->ex_notes_search_doc)) iui_doc_destroy(app->ctx, app->ex_notes_search_doc);
    if (iui_doc_is_alive(app->ctx, app->ex_steam_search_doc)) iui_doc_destroy(app->ctx, app->ex_steam_search_doc);
    for (uint32_t i = 0u; i < app->ex_notes_count && i < EX_NOTES_MAX; i++) {
        if (iui_doc_is_alive(app->ctx, app->ex_notes_items[i].title_doc)) {
            iui_doc_destroy(app->ctx, app->ex_notes_items[i].title_doc);
        }
        if (iui_doc_is_alive(app->ctx, app->ex_notes_items[i].body_doc)) {
            iui_doc_destroy(app->ctx, app->ex_notes_items[i].body_doc);
        }
    }
}

/* ============================================================================================
 * APP 0: SWAMPBOX — HI-FI MUSIC PLAYER (#/examples/swampbox)
 * ============================================================================================ */

typedef struct {
    const char *title;
    const char *artist;
    const char *album;
    const char *codec;
    const char *dur_str;
    float       dur_sec;
    uint32_t    art_style;
} ex_swamp_track_t;

static const ex_swamp_track_t k_swamp_tracks[EX_SWAMP_TRACK_COUNT] = {
    { "Midnight PipeWire",    "Stonebreak Ensemble", "Linear Light Sessions", "FLAC 24-bit / 96 kHz",  "04:32", 272.0f, 0u },
    { "Obsidian Nocturne",    "Kestrel & Tape",      "Analog Drift",          "FLAC 24-bit / 192 kHz", "05:18", 318.0f, 1u },
    { "Wayland Rain",         "Mireille Quartet",    "Glass Architecture",    "FLAC 24-bit / 96 kHz",  "03:54", 234.0f, 2u },
    { "Sub-Millisecond Pulse","Vektor Foundry",      "Cache Line 64",         "WAV 32-bit / 96 kHz",   "04:11", 251.0f, 3u },
    { "Alabaster Morning",    "Sora Takahashi",      "Warm Paper Acoustic",   "FLAC 24-bit / 88.2 kHz","06:04", 364.0f, 4u },
    { "Vulkan Horizon",       "North Basin Synth",   "Frame Pacing",          "FLAC 24-bit / 96 kHz",  "04:47", 287.0f, 5u },
};

/* Deterministic musical waveform amplitude in [0.18..0.96] per track & bar index */
static float ex_swamp_wave_bar(uint32_t track_idx, uint32_t bar_idx) {
    float t = (float)bar_idx * 0.27f + (float)track_idx * 1.43f;
    float env = sinf((float)bar_idx / 39.0f * 3.1415926f);
    float a = 0.50f + 0.34f * sinf(t * 1.7f) * cosf(t * 0.63f + (float)track_idx);
    float b = 0.16f * sinf((float)bar_idx * 1.35f + (float)track_idx * 2.1f);
    float v = 0.18f + (a + b) * (0.45f + 0.55f * env);
    return iui_clampf(v, 0.18f, 0.96f);
}

static void ex_swamp_compute_title(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t ti = iui_sig_get_i32(ctx, app->ex_swamp_track);
    if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
    iui_str_buf_set_cstr(out, k_swamp_tracks[ti].title);
}

static void ex_swamp_compute_artist(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t ti = iui_sig_get_i32(ctx, app->ex_swamp_track);
    if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
    iui_str_fmt(out, "%s  -  %s", k_swamp_tracks[ti].artist, k_swamp_tracks[ti].album);
}

static void ex_swamp_compute_codec(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t ti = iui_sig_get_i32(ctx, app->ex_swamp_track);
    if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
    iui_str_buf_set_cstr(out, k_swamp_tracks[ti].codec);
}

static void ex_swamp_compute_time(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t ti = iui_sig_get_i32(ctx, app->ex_swamp_track);
    if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
    float pos = iui_sig_get_f32(ctx, app->ex_swamp_pos_sec);
    float dur = k_swamp_tracks[ti].dur_sec;
    pos = iui_clampf(pos, 0.0f, dur);
    int pm = (int)pos / 60, ps = (int)pos % 60;
    int dm = (int)dur / 60, ds = (int)dur % 60;
    iui_str_fmt(out, "%02d:%02d / %02d:%02d", pm, ps, dm, ds);
}

static void ex_swamp_compute_play_lbl(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_str_buf_set_cstr(out, iui_sig_get_bool(ctx, app->ex_swamp_playing) ? "Pause" : "Play");
}

static void ex_swamp_compute_status(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t ti = iui_sig_get_i32(ctx, app->ex_swamp_track);
    if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
    bool playing = iui_sig_get_bool(ctx, app->ex_swamp_playing);
    int32_t ops  = iui_sig_get_i32(ctx, app->ex_swamp_paint_ops);
    uint64_t lp  = iui_layout_stats(ctx).layout_pass_count;
    uint64_t delta = (ops > 0 && lp >= app->ex_swamp_layout_base) ? (lp - app->ex_swamp_layout_base) : 0u;
    iui_str_fmt(out, "%s  -  PipeWire direct  -  %s  -  %d paint ops (%llu layout passes)",
                k_swamp_tracks[ti].codec,
                playing ? "Playing" : "Paused (0% idle CPU)",
                (int)ops, (unsigned long long)delta);
}

static void ex_swamp_record_paint_op(iui_ctx_t *ctx, site_app_t *app) {
    IUI_UNTRACK(ctx) {
        int32_t ops = iui_sig_get_i32(ctx, app->ex_swamp_paint_ops);
        if (ops == 0) app->ex_swamp_layout_base = iui_layout_stats(ctx).layout_pass_count;
        iui_sig_set_i32(ctx, app->ex_swamp_paint_ops, ops + 1);
    }
}

static void ex_swamp_select_track(iui_ctx_t *ctx, site_app_t *app, int32_t next_idx) {
    if (next_idx < 0) next_idx = (int32_t)EX_SWAMP_TRACK_COUNT - 1;
    if ((uint32_t)next_idx >= EX_SWAMP_TRACK_COUNT) next_idx = 0;
    IUI_BATCH(ctx) {
        iui_sig_set_i32(ctx, app->ex_swamp_track, next_idx);
        iui_sig_set_f32(ctx, app->ex_swamp_pos_sec, 0.0f);
    }
    ex_swamp_record_paint_op(ctx, app);
}

static void ex_swamp_on_timer(iui_ctx_t *ctx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!app || !iui_sig_get_bool(ctx, app->ex_swamp_playing)) {
        ex_cancel_timer(ctx, &app->ex_swamp_timer);
        return;
    }
    int32_t ti = iui_sig_get_i32(ctx, app->ex_swamp_track);
    if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
    float dur = k_swamp_tracks[ti].dur_sec;
    float pos = iui_sig_get_f32(ctx, app->ex_swamp_pos_sec) + 0.5f;
    if (pos >= dur) {
        if (iui_sig_get_bool(ctx, app->ex_swamp_repeat)) {
            pos = 0.0f;
            iui_sig_set_f32(ctx, app->ex_swamp_pos_sec, pos);
        } else {
            int32_t nxt = iui_sig_get_bool(ctx, app->ex_swamp_shuffle)
                ? (ti + 2) % (int32_t)EX_SWAMP_TRACK_COUNT
                : (ti + 1) % (int32_t)EX_SWAMP_TRACK_COUNT;
            ex_swamp_select_track(ctx, app, nxt);
        }
    } else {
        iui_sig_set_f32(ctx, app->ex_swamp_pos_sec, pos);
        ex_swamp_record_paint_op(ctx, app);
    }
}

static void ex_swamp_on_play_toggle(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    bool next = !iui_sig_get_bool(ev->ctx, app->ex_swamp_playing);
    iui_sig_set_bool(ev->ctx, app->ex_swamp_playing, next);
    if (next) {
        if (iui_timer_is_null(app->ex_swamp_timer)) {
            app->ex_swamp_timer = iui_timer_every(ev->ctx, 500u, ex_swamp_on_timer, app);
        }
    } else {
        ex_cancel_timer(ev->ctx, &app->ex_swamp_timer);
    }
    ex_swamp_record_paint_op(ev->ctx, app);
}

static void ex_swamp_on_prev(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t cur = iui_sig_get_i32(ev->ctx, app->ex_swamp_track);
    ex_swamp_select_track(ev->ctx, app, cur - 1);
}

static void ex_swamp_on_next(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t cur = iui_sig_get_i32(ev->ctx, app->ex_swamp_track);
    int32_t step = iui_sig_get_bool(ev->ctx, app->ex_swamp_shuffle) ? 2 : 1;
    ex_swamp_select_track(ev->ctx, app, (cur + step) % (int32_t)EX_SWAMP_TRACK_COUNT);
}

static void ex_swamp_on_shuffle(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_sig_set_bool(ev->ctx, app->ex_swamp_shuffle, !iui_sig_get_bool(ev->ctx, app->ex_swamp_shuffle));
}

static void ex_swamp_on_repeat(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_sig_set_bool(ev->ctx, app->ex_swamp_repeat, !iui_sig_get_bool(ev->ctx, app->ex_swamp_repeat));
}

static void ex_swamp_on_eq_flat(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IUI_BATCH(ev->ctx) {
        iui_sig_set_f32(ev->ctx, app->ex_swamp_eq_bass, 0.0f);
        iui_sig_set_f32(ev->ctx, app->ex_swamp_eq_mid, 0.0f);
        iui_sig_set_f32(ev->ctx, app->ex_swamp_eq_treble, 0.0f);
    }
    ex_swamp_record_paint_op(ev->ctx, app);
}

static void ex_swamp_on_eq_warm(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IUI_BATCH(ev->ctx) {
        iui_sig_set_f32(ev->ctx, app->ex_swamp_eq_bass, 5.5f);
        iui_sig_set_f32(ev->ctx, app->ex_swamp_eq_mid, 1.0f);
        iui_sig_set_f32(ev->ctx, app->ex_swamp_eq_treble, -1.5f);
    }
    ex_swamp_record_paint_op(ev->ctx, app);
}

static void ex_swamp_on_eq_studio(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IUI_BATCH(ev->ctx) {
        iui_sig_set_f32(ev->ctx, app->ex_swamp_eq_bass, 2.5f);
        iui_sig_set_f32(ev->ctx, app->ex_swamp_eq_mid, 0.0f);
        iui_sig_set_f32(ev->ctx, app->ex_swamp_eq_treble, 3.0f);
    }
    ex_swamp_record_paint_op(ev->ctx, app);
}

/* Draw crisp bespoke 2D vector album artwork (distinct motif per style 0..5) */
static void ex_swamp_paint_album_art(iui_ctx_t *ctx, iui_node_t stage,
                                     iui_node_t v_back, iui_node_t v_front, uint32_t style) {
    const iui_theme_t  *th  = iui_ctx_theme(ctx);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    if (!th || !tok) return;

    iui_rgba_t c_primary = th->accent;
    iui_rgba_t c_alt     = th->purple;
    if (style == 1u)      { c_primary = th->purple;  c_alt = th->accent; }
    else if (style == 2u) { c_primary = th->green;   c_alt = th->accent; }
    else if (style == 3u) { c_primary = th->amber;   c_alt = th->crimson; }
    else if (style == 4u) { c_primary = th->accent;  c_alt = th->green; }
    else if (style == 5u) { c_primary = th->crimson; c_alt = th->purple; }

    if (iui_node_is_alive(ctx, stage)) {
        iui_style_t st = *iui_node_get_style(ctx, stage);
        st.bg_kind         = (style % 2u == 0u) ? IUI_BG_RADIAL_GRAD : IUI_BG_LINEAR_GRAD;
        st.grad_angle_deg  = 135.0f;
        st.grad_stop_count = 3u;
        st.grad_stops[0]   = (iui_grad_stop_t){ iui_rgba_mix(th->bg_card, c_primary, th->is_dark ? 0.65f : 0.34f), 0.0f };
        st.grad_stops[1]   = (iui_grad_stop_t){ iui_rgba_mix(th->bg_card, c_alt,     th->is_dark ? 0.45f : 0.22f), 0.58f };
        st.grad_stops[2]   = (iui_grad_stop_t){ iui_rgba_mix(tok->surface_base, th->bg_card, 0.55f), 1.0f };
        iui_node_set_style(ctx, stage, &st);
    }

    if (iui_node_is_alive(ctx, v_back)) {
        iui_path_t p;
        iui_path_init(&p, iui_alloc_default());
        if (style == 0u || style == 3u) {
            /* Concentric vinyl / sonic rings */
            iui_path_circle(&p, 60.0f, 60.0f, 44.0f);
            iui_path_circle(&p, 60.0f, 60.0f, 30.0f);
            iui_path_circle(&p, 60.0f, 60.0f, 15.0f);
        } else if (style == 1u || style == 4u) {
            /* Layered diagonal wave ribbons */
            for (int r = 0; r < 4; r++) {
                float y = 26.0f + (float)r * 20.0f;
                iui_path_move_to(&p, 10.0f, y);
                iui_path_cubic_to(&p, 42.0f, y - 16.0f, 78.0f, y + 16.0f, 110.0f, y - 4.0f);
            }
        } else {
            /* Perspective geometric grid & horizon */
            iui_path_move_to(&p, 8.0f, 76.0f);  iui_path_line_to(&p, 112.0f, 76.0f);
            iui_path_move_to(&p, 8.0f, 92.0f);  iui_path_line_to(&p, 112.0f, 92.0f);
            iui_path_move_to(&p, 32.0f, 76.0f); iui_path_line_to(&p, 14.0f, 112.0f);
            iui_path_move_to(&p, 60.0f, 76.0f); iui_path_line_to(&p, 60.0f, 112.0f);
            iui_path_move_to(&p, 88.0f, 76.0f); iui_path_line_to(&p, 106.0f, 112.0f);
        }
        iui_node_set_vector(ctx, v_back, p.cmds, p.count,
                            iui_rgba(0.0f, 0.0f, 0.0f, 0.0f),
                            iui_rgba_a(tok->fg_primary, th->is_dark ? 0.34f : 0.28f), 2.0f);
        iui_node_set_vector_viewbox(ctx, v_back, 120.0f, 120.0f);
        iui_path_free(&p);
    }

    if (iui_node_is_alive(ctx, v_front)) {
        iui_path_t p;
        iui_path_init(&p, iui_alloc_default());
        if (style % 3u == 0u) {
            /* Diamond centerpiece + spindle */
            iui_path_move_to(&p, 60.0f, 22.0f);
            iui_path_line_to(&p, 94.0f, 60.0f);
            iui_path_line_to(&p, 60.0f, 98.0f);
            iui_path_line_to(&p, 26.0f, 60.0f);
            iui_path_close(&p);
            iui_path_circle(&p, 60.0f, 60.0f, 9.0f);
        } else if (style % 3u == 1u) {
            /* Twin studio tone discs */
            iui_path_circle(&p, 44.0f, 54.0f, 22.0f);
            iui_path_circle(&p, 78.0f, 68.0f, 16.0f);
        } else {
            /* Rising sun & mountain silhouette */
            iui_path_circle(&p, 60.0f, 46.0f, 20.0f);
            iui_path_move_to(&p, 16.0f, 96.0f);
            iui_path_line_to(&p, 48.0f, 56.0f);
            iui_path_line_to(&p, 74.0f, 82.0f);
            iui_path_line_to(&p, 92.0f, 64.0f);
            iui_path_line_to(&p, 108.0f, 96.0f);
            iui_path_close(&p);
        }
        iui_node_set_vector(ctx, v_front, p.cmds, p.count,
                            iui_rgba_a(c_primary, th->is_dark ? 0.80f : 0.65f),
                            iui_rgba_a(tok->fg_primary, th->is_dark ? 0.65f : 0.45f), 2.0f);
        iui_node_set_vector_viewbox(ctx, v_front, 120.0f, 120.0f);
        iui_path_free(&p);
    }
}

typedef struct {
    site_app_t *app;
    iui_node_t  art_stage;
    iui_node_t  art_back;
    iui_node_t  art_front;
    iui_node_t  wave_host;
    iui_node_t  wave_played;
    iui_node_t  wave_rest;
    iui_node_t  wave_head;
    iui_node_t  eq_grid;
    iui_node_t  eq_curve;
    iui_node_t  eq_dots;
    iui_node_t  shuf_btn;
    iui_node_t  rep_btn;
    bool        dragging_wave;
    bool        inited;
    float       last_b, last_m, last_t;
} ex_swamp_rt_t;

static void ex_swamp_seek_from_x(iui_ctx_t *ctx, ex_swamp_rt_t *rt, float px) {
    if (!rt || !iui_node_is_alive(ctx, rt->wave_host)) return;
    iui_rect_t r = iui_node_rect(ctx, rt->wave_host);
    if (r.w <= 1.0f) return;
    float frac = iui_clampf((px - r.x) / r.w, 0.0f, 1.0f);
    int32_t ti = iui_sig_get_i32(ctx, rt->app->ex_swamp_track);
    if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
    iui_sig_set_f32(ctx, rt->app->ex_swamp_pos_sec, frac * k_swamp_tracks[ti].dur_sec);
    ex_swamp_record_paint_op(ctx, rt->app);
}

static void ex_swamp_wave_down(iui_ev_t *ev, void *ud) {
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    if (!rt || ev->button != 0u) return;
    rt->dragging_wave = true;
    iui_pointer_capture(ev->ctx, rt->wave_host);
    ex_swamp_seek_from_x(ev->ctx, rt, ev->x);
}

static void ex_swamp_wave_move(iui_ev_t *ev, void *ud) {
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    if (!rt || !rt->dragging_wave) return;
    ex_swamp_seek_from_x(ev->ctx, rt, ev->x);
}

static void ex_swamp_wave_up(iui_ev_t *ev, void *ud) {
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    if (!rt || !rt->dragging_wave) return;
    rt->dragging_wave = false;
    iui_pointer_release(ev->ctx);
}

static void ex_swamp_wave_key(iui_ev_t *ev, void *ud) {
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    if (!rt) return;
    int32_t ti = iui_sig_get_i32(ev->ctx, rt->app->ex_swamp_track);
    if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
    float dur = k_swamp_tracks[ti].dur_sec;
    float pos = iui_sig_get_f32(ev->ctx, rt->app->ex_swamp_pos_sec);
    bool handled = true;
    if (ev->key == IUI_KEY_LEFT)       pos -= 10.0f;
    else if (ev->key == IUI_KEY_RIGHT) pos += 10.0f;
    else if (ev->key == IUI_KEY_HOME)  pos = 0.0f;
    else if (ev->key == IUI_KEY_END)   pos = dur;
    else handled = false;
    if (handled) {
        iui_sig_set_f32(ev->ctx, rt->app->ex_swamp_pos_sec, iui_clampf(pos, 0.0f, dur));
        ex_swamp_record_paint_op(ev->ctx, rt->app);
        ev->prevent_default = true;
    }
}

static void ex_swamp_visual_sync(iui_ctx_t *ctx, void *ud) {
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    if (!rt || !rt->app) return;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    int32_t ti = iui_sig_get_i32(ctx, rt->app->ex_swamp_track);
    if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
    float pos   = iui_sig_get_f32(ctx, rt->app->ex_swamp_pos_sec);
    float eq_b  = iui_sig_get_f32(ctx, rt->app->ex_swamp_eq_bass);
    float eq_m  = iui_sig_get_f32(ctx, rt->app->ex_swamp_eq_mid);
    float eq_t  = iui_sig_get_f32(ctx, rt->app->ex_swamp_eq_treble);
    bool  shuf  = iui_sig_get_bool(ctx, rt->app->ex_swamp_shuffle);
    bool  rep   = iui_sig_get_bool(ctx, rt->app->ex_swamp_repeat);

    if (!rt->inited) {
        rt->inited = true;
        rt->last_b = eq_b; rt->last_m = eq_m; rt->last_t = eq_t;
    } else if (fabsf(eq_b - rt->last_b) > 0.01f ||
               fabsf(eq_m - rt->last_m) > 0.01f ||
               fabsf(eq_t - rt->last_t) > 0.01f) {
        rt->last_b = eq_b; rt->last_m = eq_m; rt->last_t = eq_t;
        ex_swamp_record_paint_op(ctx, rt->app);
    }

    const iui_theme_t  *th  = iui_ctx_theme(ctx);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    if (!th || !tok) return;

    /* 1. Sync hero album artwork */
    ex_swamp_paint_album_art(ctx, rt->art_stage, rt->art_back, rt->art_front, k_swamp_tracks[ti].art_style);

    /* 2. Sync Shuffle / Repeat button highlight (paint-only) */
    if (iui_node_is_alive(ctx, rt->shuf_btn)) {
        iui_style_t st = *iui_node_get_style(ctx, rt->shuf_btn);
        st.bg_tok     = shuf ? IUI_TOK_SURFACE_TINTED : IUI_TOK_SURFACE_ELEVATED;
        st.border_tok = shuf ? IUI_TOK_ACCENT : IUI_TOK_BORDER_SUBTLE;
        iui_node_set_style(ctx, rt->shuf_btn, &st);
        iui_a11y_set_states(ctx, rt->shuf_btn, IUI_A11Y_STATE_PRESSED, shuf);
    }
    if (iui_node_is_alive(ctx, rt->rep_btn)) {
        iui_style_t st = *iui_node_get_style(ctx, rt->rep_btn);
        st.bg_tok     = rep ? IUI_TOK_SURFACE_TINTED : IUI_TOK_SURFACE_ELEVATED;
        st.border_tok = rep ? IUI_TOK_ACCENT : IUI_TOK_BORDER_SUBTLE;
        iui_node_set_style(ctx, rt->rep_btn, &st);
        iui_a11y_set_states(ctx, rt->rep_btn, IUI_A11Y_STATE_PRESSED, rep);
    }

    /* 3. Sync 40-bar Interactive Waveform Scrubber (0 layout passes!) */
    float dur = k_swamp_tracks[ti].dur_sec;
    float frac = (dur > 0.0f) ? iui_clampf(pos / dur, 0.0f, 1.0f) : 0.0f;
    float head_x = 10.0f + frac * 380.0f;

    if (iui_node_is_alive(ctx, rt->wave_played) && iui_node_is_alive(ctx, rt->wave_rest)) {
        iui_path_t p_play, p_rest;
        iui_path_init(&p_play, iui_alloc_default());
        iui_path_init(&p_rest, iui_alloc_default());
        for (uint32_t i = 0u; i < 40u; i++) {
            float bx = 10.0f + (float)i * 9.6f;
            float amp = ex_swamp_wave_bar((uint32_t)ti, i);
            float bh = amp * 68.0f;
            float by = 40.0f - bh * 0.5f;
            if (bx + 2.5f <= head_x) {
                iui_path_rounded_rect(&p_play, bx, by, 5.4f, bh, 2.5f);
            } else {
                iui_path_rounded_rect(&p_rest, bx, by, 5.4f, bh, 2.5f);
            }
        }
        iui_node_set_vector(ctx, rt->wave_played, p_play.cmds, p_play.count,
                            tok->accent, iui_rgba(0.0f, 0.0f, 0.0f, 0.0f), 0.0f);
        iui_node_set_vector_viewbox(ctx, rt->wave_played, 400.0f, 80.0f);

        iui_node_set_vector(ctx, rt->wave_rest, p_rest.cmds, p_rest.count,
                            iui_rgba_a(tok->fg_tertiary, th->is_dark ? 0.36f : 0.30f),
                            iui_rgba(0.0f, 0.0f, 0.0f, 0.0f), 0.0f);
        iui_node_set_vector_viewbox(ctx, rt->wave_rest, 400.0f, 80.0f);
        iui_path_free(&p_play);
        iui_path_free(&p_rest);
    }

    if (iui_node_is_alive(ctx, rt->wave_head)) {
        iui_path_t ph;
        iui_path_init(&ph, iui_alloc_default());
        iui_path_rounded_rect(&ph, head_x - 1.5f, 4.0f, 3.0f, 72.0f, 1.5f);
        iui_path_circle(&ph, head_x, 8.0f, 4.0f);
        iui_node_set_vector(ctx, rt->wave_head, ph.cmds, ph.count,
                            tok->fg_primary, iui_rgba(0.0f, 0.0f, 0.0f, 0.0f), 0.0f);
        iui_node_set_vector_viewbox(ctx, rt->wave_head, 400.0f, 80.0f);
        iui_path_free(&ph);
    }

    /* 4. Sync 3-Band Graphic EQ Frequency Response Curve (0 layout passes!) */
    if (iui_node_is_alive(ctx, rt->eq_grid)) {
        iui_path_t pg;
        iui_path_init(&pg, iui_alloc_default());
        /* +12dB, 0dB, -12dB horizontal reference lines + band verticals */
        iui_path_move_to(&pg, 12.0f, 18.0f); iui_path_line_to(&pg, 308.0f, 18.0f);
        iui_path_move_to(&pg, 12.0f, 60.0f); iui_path_line_to(&pg, 308.0f, 60.0f);
        iui_path_move_to(&pg, 12.0f, 102.0f); iui_path_line_to(&pg, 308.0f, 102.0f);
        iui_path_move_to(&pg, 66.0f, 14.0f); iui_path_line_to(&pg, 66.0f, 106.0f);
        iui_path_move_to(&pg, 160.0f, 14.0f); iui_path_line_to(&pg, 160.0f, 106.0f);
        iui_path_move_to(&pg, 254.0f, 14.0f); iui_path_line_to(&pg, 254.0f, 106.0f);
        iui_node_set_vector(ctx, rt->eq_grid, pg.cmds, pg.count,
                            iui_rgba(0.0f, 0.0f, 0.0f, 0.0f),
                            iui_rgba_a(tok->fg_tertiary, 0.28f), 1.2f);
        iui_node_set_vector_viewbox(ctx, rt->eq_grid, 320.0f, 120.0f);
        iui_path_free(&pg);
    }

    float y_b = 60.0f - (eq_b / 12.0f) * 38.0f;
    float y_m = 60.0f - (eq_m / 12.0f) * 38.0f;
    float y_t = 60.0f - (eq_t / 12.0f) * 38.0f;

    if (iui_node_is_alive(ctx, rt->eq_curve)) {
        iui_path_t pc;
        iui_path_init(&pc, iui_alloc_default());
        /* Smooth continuous frequency response curve (open stroke, transparent fill!) */
        iui_path_move_to(&pc, 14.0f, y_b + (60.0f - y_b) * 0.25f);
        iui_path_cubic_to(&pc, 34.0f, y_b, 48.0f, y_b, 66.0f, y_b);
        iui_path_cubic_to(&pc, 102.0f, y_b, 124.0f, y_m, 160.0f, y_m);
        iui_path_cubic_to(&pc, 196.0f, y_m, 218.0f, y_t, 254.0f, y_t);
        iui_path_cubic_to(&pc, 274.0f, y_t, 290.0f, y_t + (60.0f - y_t) * 0.25f, 306.0f, y_t + (60.0f - y_t) * 0.30f);
        iui_node_set_vector(ctx, rt->eq_curve, pc.cmds, pc.count,
                            iui_rgba(0.0f, 0.0f, 0.0f, 0.0f),
                            tok->accent, 3.0f);
        iui_node_set_vector_viewbox(ctx, rt->eq_curve, 320.0f, 120.0f);
        iui_path_free(&pc);
    }

    if (iui_node_is_alive(ctx, rt->eq_dots)) {
        iui_path_t pd;
        iui_path_init(&pd, iui_alloc_default());
        iui_path_circle(&pd, 66.0f, y_b, 5.5f);
        iui_path_circle(&pd, 160.0f, y_m, 5.5f);
        iui_path_circle(&pd, 254.0f, y_t, 5.5f);
        iui_node_set_vector(ctx, rt->eq_dots, pd.cmds, pd.count,
                            tok->accent, tok->fg_primary, 1.8f);
        iui_node_set_vector_viewbox(ctx, rt->eq_dots, 320.0f, 120.0f);
        iui_path_free(&pd);
    }
}

typedef struct {
    site_app_t *app;
    int32_t     idx;
} ex_swamp_row_ud_t;

static void ex_swamp_on_pick_track(iui_ev_t *ev, void *ud) {
    ex_swamp_row_ud_t *ru = (ex_swamp_row_ud_t *)ud;
    if (!ru || !ru->app) return;
    ex_swamp_select_track(ev->ctx, ru->app, ru->idx);
}

static void ex_swamp_on_track_key(iui_ev_t *ev, void *ud) {
    ex_swamp_row_ud_t *ru = (ex_swamp_row_ud_t *)ud;
    if (!ru || !ru->app) return;
    if (ev->key == IUI_KEY_ENTER || ev->key == IUI_KEY_SPACE) {
        ex_swamp_select_track(ev->ctx, ru->app, ru->idx);
        ev->prevent_default = true;
    }
}

typedef struct {
    iui_node_t stage;
    iui_node_t v_back;
    iui_node_t v_front;
    uint32_t   style;
    bool       is_steam;
} ex_art_theme_rt_t;

static void ex_steam_paint_cover(iui_ctx_t *ctx, iui_node_t stage,
                                 iui_node_t v_bg, iui_node_t v_fg, uint32_t style);

static void ex_art_theme_sync(iui_ctx_t *ctx, void *ud) {
    ex_art_theme_rt_t *rt = (ex_art_theme_rt_t *)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    if (!rt || !iui_node_is_alive(ctx, rt->stage)) return;
    if (rt->is_steam) {
        ex_steam_paint_cover(ctx, rt->stage, rt->v_back, rt->v_front, rt->style);
    } else {
        ex_swamp_paint_album_art(ctx, rt->stage, rt->v_back, rt->v_front, rt->style);
    }
}

static void ex_bind_art_theme(iui_ctx_t *ctx, iui_node_t stage, iui_node_t v_back,
                              iui_node_t v_front, uint32_t style, bool is_steam) {
    ex_art_theme_rt_t *rt = (ex_art_theme_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(ex_art_theme_rt_t));
    if (!rt) return;
    rt->stage    = stage;
    rt->v_back   = v_back;
    rt->v_front  = v_front;
    rt->style    = style;
    rt->is_steam = is_steam;
    (void)iui_effect_create(ctx, ex_art_theme_sync, rt);
}

static void ex_swamp_mount_queue(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    const char *q   = iui_sig_get_str(ctx, app->ex_swamp_search_sig);
    int32_t active  = iui_sig_get_i32(ctx, app->ex_swamp_track);

    IUI_MOUNT(ctx, parent) {
        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.35f), .w = iui_pct(100.0f) }) {
            uint32_t shown = 0u;
            for (uint32_t i = 0u; i < EX_SWAMP_TRACK_COUNT; i++) {
                const ex_swamp_track_t *tr = &k_swamp_tracks[i];
                if (q && q[0] &&
                    !site_str_icontains(tr->title, q) &&
                    !site_str_icontains(tr->artist, q) &&
                    !site_str_icontains(tr->album, q)) {
                    continue;
                }
                shown++;
                bool sel = ((int32_t)i == active);
                ex_swamp_row_ud_t *ru = (ex_swamp_row_ud_t *)iui_scope_alloc(ctx, sizeof(ex_swamp_row_ud_t));
                if (!ru) continue;
                ru->app = app;
                ru->idx = (int32_t)i;

                char lbl[96];
                snprintf(lbl, sizeof(lbl), "Play track %s by %s", tr->title, tr->artist);

                iui_node_t row = iui_build_box(ctx, &(iui_box_t){
                    .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                .gap = iui_rem(0.55f), .pad = iui_pad_xy_rem(0.60f, 0.45f),
                                .w = iui_pct(100.0f), .min_h = iui_rem(3.0f), .cursor = IUI_CURSOR_POINTER },
                    .style  = { .bg_tok = sel ? IUI_TOK_SURFACE_TINTED : IUI_TOK_SURFACE_ELEVATED,
                                .border_tok = sel ? IUI_TOK_ACCENT : IUI_TOK_BORDER_SUBTLE,
                                .border_w = sel ? 1.5f : 1.0f, .radius_rem = 0.50f },
                    .role   = IUI_A11Y_ROLE_LISTITEM, .a11y_label = lbl,
                });
                IUI_INTO(row) {
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.55f), .align_y = IUI_CENTER, .w = iui_grow(1.0f) }) {
                        /* Mini Album Emblem */
                        iui_node_t thumb = iui_build_box(ctx, &(iui_box_t){
                            .layout = { .w = iui_rem(2.15f), .h = iui_rem(2.15f), .no_shrink = true,
                                        .clip_overflow = true },
                            .style  = { .border_tok = IUI_TOK_BORDER_SUBTLE, .border_w = 1.0f, .radius_rem = 0.40f },
                        });
                        iui_layout_in_t vli = iui_layout_in_default();
                        vli.pos = IUI_POS_ABSOLUTE; vli.inset_x = iui_px(0.0f); vli.inset_y = iui_px(0.0f);
                        vli.width = iui_pct(100.0f); vli.height = iui_pct(100.0f);
                        iui_node_t tb = iui_node_create(ctx, IUI_NODE_VECTOR);
                        iui_node_append(ctx, thumb, tb); iui_node_set_layout(ctx, tb, &vli);
                        iui_node_set_pointer_events(ctx, tb, IUI_PE_NONE);
                        iui_node_t tf = iui_node_create(ctx, IUI_NODE_VECTOR);
                        iui_node_append(ctx, thumb, tf); iui_node_set_layout(ctx, tf, &vli);
                        iui_node_set_pointer_events(ctx, tf, IUI_PE_NONE);
                        ex_bind_art_theme(ctx, thumb, tb, tf, tr->art_style, false);

                        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.06f), .w = iui_grow(1.0f) }) {
                            IUI_TEXT(tr->title, &(iui_text_t){
                                .role = IUI_TYPE_SMALL,
                                .fg_tok = sel ? IUI_TOK_ACCENT_FG : IUI_TOK_FG_PRIMARY,
                                .overflow = IUI_TEXT_ELLIPSIS,
                            });
                            IUI_TEXT(tr->artist, &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY,
                                .overflow = IUI_TEXT_ELLIPSIS,
                            });
                        }
                    }
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.10f), .align_x = IUI_END }) {
                        if (sel) {
                            IUI_BADGE(&(iui_badge_t){ .text = "NOW", .tone = IUI_TONE_ACCENT });
                        }
                        IUI_TEXT(tr->dur_str, &(iui_text_t){
                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .monospace = true,
                        });
                    }
                }
                iui_a11y_set_states(ctx, row, IUI_A11Y_STATE_FOCUSABLE, true);
                iui_a11y_set_states(ctx, row, IUI_A11Y_STATE_SELECTED, sel);
                iui_node_on(ctx, row, IUI_EV_CLICK,    false, ex_swamp_on_pick_track, ru);
                iui_node_on(ctx, row, IUI_EV_KEY_DOWN, false, ex_swamp_on_track_key,  ru);
            }
            if (shown == 0u) {
                IUI_TEXT("No tracks match your search.", &(iui_text_t){
                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true,
                });
            }
        }
    }
}

typedef struct {
    site_app_t *app;
    iui_node_t  host;
    iui_scope_t parent_scope;
    iui_scope_t child_scope;
} ex_slot_rt_t;

static void ex_swamp_queue_effect(iui_ctx_t *ctx, void *ud) {
    ex_slot_rt_t *rt = (ex_slot_rt_t *)ud;
    if (!rt || !rt->app || !iui_node_is_alive(ctx, rt->host)) return;
    (void)iui_sig_get_i32(ctx, rt->app->ex_swamp_track);
    (void)iui_sig_get_str(ctx, rt->app->ex_swamp_search_sig);
    IUI_UNTRACK(ctx) {
        if (!iui_scope_is_null(rt->child_scope)) {
            iui_scope_dispose(ctx, rt->child_scope);
            rt->child_scope = IUI_SCOPE_NULL;
        }
        rt->child_scope = iui_scope_create(ctx, rt->parent_scope);
        iui_scope_push(ctx, rt->child_scope);
        ex_swamp_mount_queue(ctx, rt->host, rt->app);
        iui_scope_pop(ctx);
    }
}

static void ex_mount_swampbox(iui_ctx_t *ctx, iui_node_t parent, site_app_t *app, bool compact, bool narrow) {
    app->ex_swamp_layout_base = iui_layout_stats(ctx).layout_pass_count;
    iui_on_cleanup(ctx, ex_cleanup_all_timers, app);

    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(ex_swamp_rt_t));
    if (!rt) return;
    rt->app = app;

    IUI_MOUNT(ctx, parent) {
        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.95f), .w = iui_pct(100.0f) }) {
            /* App Header */
            IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                  .gap = iui_rem(0.60f), .wrap = true, .w = iui_pct(100.0f) }) {
                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.15f) }) {
                    iui_node_t h1 = IUI_TEXT("Swampbox  -  Hi-Fi Music Player", &(iui_text_t){
                        .role = compact ? IUI_TYPE_H2 : IUI_TYPE_H1,
                        .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                    });
                    iui_a11y_set_role(ctx, h1, IUI_A11Y_ROLE_HEADING);
                    iui_a11y_set_heading_level(ctx, h1, 1u);
                    IUI_TEXT("Stonebreak Labs bit-perfect audio workspace. Scrub the waveform or adjust EQ bands with zero layout passes.",
                             &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                }
                IUI_BADGE(&(iui_badge_t){ .text_sig = app->ex_swamp_codec_txt, .tone = IUI_TONE_ACCENT });
            }

            /* Main 2-Pane Audio Layout: Left Playlist Queue + Right Now Playing & EQ */
            IUI_GRID(&(iui_grid_t){
                .cols = narrow ? "1fr" : "16.0rem 1fr",
                .gap  = iui_rem(0.95f),
            }) {
                /* Left: Searchable Queue / Album Playlist */
                IUI_CARD(&(iui_card_t){
                    .title = "Studio Queue",
                    .badge = "6 FLAC",
                    .elev  = IUI_ELEV_1,
                    .gap   = iui_rem(0.60f),
                }) {
                    IUI_TEXTFIELD(&(iui_textfield_t){
                        .doc         = app->ex_swamp_search_doc,
                        .value_sig   = app->ex_swamp_search_sig,
                        .placeholder = "Filter tracks or artist...",
                        .a11y_label  = "Filter Swampbox playlist",
                        .w           = iui_pct(100.0f),
                    });
                    iui_node_t q_host = iui_build_col(ctx, &(iui_col_t){ .gap = iui_rem(0.30f), .w = iui_pct(100.0f) });
                    ex_slot_rt_t *qrt = (ex_slot_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(ex_slot_rt_t));
                    if (qrt) {
                        qrt->app          = app;
                        qrt->host         = q_host;
                        qrt->parent_scope = iui_scope_current(ctx);
                        (void)iui_effect_create(ctx, ex_swamp_queue_effect, qrt);
                    }
                }

                /* Right: Now Playing Hero + Interactive Waveform + 3-Band EQ */
                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.95f), .w = iui_pct(100.0f) }) {
                    /* Now Playing Hero Card */
                    IUI_CARD(&(iui_card_t){
                        .elev = IUI_ELEV_2,
                        .gap  = iui_rem(0.85f),
                    }) {
                        IUI_GRID(&(iui_grid_t){
                            .cols = compact ? "1fr" : "8.5rem 1fr",
                            .gap  = iui_rem(1.0f),
                        }) {
                            /* Bespoke 2D Vector Album Art */
                            IUI_BOX(&(iui_box_t){
                                .layout = { .w = compact ? iui_rem(7.5f) : iui_rem(8.5f),
                                            .h = compact ? iui_rem(7.5f) : iui_rem(8.5f),
                                            .clip_overflow = true, .no_shrink = true },
                                .style  = { .border_tok = IUI_TOK_BORDER_STRONG, .border_w = 1.0f,
                                            .radius_rem = 0.70f, .elev = IUI_ELEV_2 },
                            }) {
                                rt->art_stage = iui_builder_parent(ctx);
                                iui_layout_in_t vli = iui_layout_in_default();
                                vli.pos = IUI_POS_ABSOLUTE; vli.inset_x = iui_px(0.0f); vli.inset_y = iui_px(0.0f);
                                vli.width = iui_pct(100.0f); vli.height = iui_pct(100.0f);

                                rt->art_back = iui_node_create(ctx, IUI_NODE_VECTOR);
                                iui_node_append(ctx, rt->art_stage, rt->art_back);
                                iui_node_set_layout(ctx, rt->art_back, &vli);
                                iui_node_set_pointer_events(ctx, rt->art_back, IUI_PE_NONE);

                                rt->art_front = iui_node_create(ctx, IUI_NODE_VECTOR);
                                iui_node_append(ctx, rt->art_stage, rt->art_front);
                                iui_node_set_layout(ctx, rt->art_front, &vli);
                                iui_node_set_pointer_events(ctx, rt->art_front, IUI_PE_NONE);
                            }

                            /* Track Metadata & Transport Controls */
                            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.45f), .w = iui_pct(100.0f) }) {
                                IUI_TEXT("NOW PLAYING", &(iui_text_t){
                                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG,
                                });
                                IUI_TEXT_BIND(app->ex_swamp_title_txt, &(iui_text_t){
                                    .role = IUI_TYPE_H2, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true, .fixed_box = true,
                                });
                                IUI_TEXT_BIND(app->ex_swamp_artist_txt, &(iui_text_t){
                                    .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true, .fixed_box = true,
                                });
                                IUI_TEXT_BIND(app->ex_swamp_time_txt, &(iui_text_t){
                                    .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_FG_PRIMARY, .monospace = true, .fixed_box = true,
                                });

                                /* Transport Control Strip */
                                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.40f), .align_y = IUI_CENTER, .wrap = true }) {
                                    rt->shuf_btn = IUI_BUTTON(&(iui_btn_t){
                                        .label = "Shuffle", .a11y_label = "Toggle playlist shuffle",
                                        .variant = IUI_BTN_SURFACE, .on_click = ex_swamp_on_shuffle, .ud = app,
                                    });
                                    IUI_BUTTON(&(iui_btn_t){
                                        .label = "Prev", .a11y_label = "Previous track",
                                        .icon = IUI_ICON_CHEVRON_LEFT, .variant = IUI_BTN_SURFACE,
                                        .on_click = ex_swamp_on_prev, .ud = app,
                                    });
                                    IUI_BUTTON(&(iui_btn_t){
                                        .label_sig = app->ex_swamp_play_lbl, .a11y_label = "Play or pause Swampbox playback",
                                        .icon = IUI_ICON_PLAY, .variant = IUI_BTN_SOLID,
                                        .on_click = ex_swamp_on_play_toggle, .ud = app,
                                    });
                                    IUI_BUTTON(&(iui_btn_t){
                                        .label = "Next", .a11y_label = "Next track",
                                        .icon = IUI_ICON_CHEVRON_RIGHT, .variant = IUI_BTN_SURFACE,
                                        .on_click = ex_swamp_on_next, .ud = app,
                                    });
                                    rt->rep_btn = IUI_BUTTON(&(iui_btn_t){
                                        .label = "Repeat", .a11y_label = "Toggle track repeat",
                                        .variant = IUI_BTN_SURFACE, .on_click = ex_swamp_on_repeat, .ud = app,
                                    });
                                }
                            }
                        }

                        /* Interactive Audio Waveform Seek Scrubber */
                        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.30f), .w = iui_pct(100.0f) }) {
                            IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                                  .wrap = true, .gap = iui_rem(0.40f), .w = iui_pct(100.0f) }) {
                                IUI_TEXT("Waveform Scrubber (click or drag to seek)", &(iui_text_t){
                                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
                                });
                                IUI_TEXT("Left/Right arrows seek 10s", &(iui_text_t){
                                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true,
                                });
                            }
                            rt->wave_host = iui_build_box(ctx, &(iui_box_t){
                                .layout = { .w = iui_pct(100.0f), .h = iui_rem(4.8f), .min_h = iui_rem(4.0f),
                                            .clip_overflow = true, .cursor = IUI_CURSOR_POINTER },
                                .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_STRONG,
                                            .border_w = 1.0f, .radius_rem = 0.55f },
                                .role   = IUI_A11Y_ROLE_SLIDER, .a11y_label = "Track playback waveform scrubber",
                            });
                            iui_a11y_set_states(ctx, rt->wave_host, IUI_A11Y_STATE_FOCUSABLE, true);
                            iui_node_on(ctx, rt->wave_host, IUI_EV_POINTER_DOWN, false, ex_swamp_wave_down, rt);
                            iui_node_on(ctx, rt->wave_host, IUI_EV_POINTER_MOVE, false, ex_swamp_wave_move, rt);
                            iui_node_on(ctx, rt->wave_host, IUI_EV_POINTER_UP,   false, ex_swamp_wave_up,   rt);
                            iui_node_on(ctx, rt->wave_host, IUI_EV_KEY_DOWN,     false, ex_swamp_wave_key,  rt);

                            iui_layout_in_t wli = iui_layout_in_default();
                            wli.pos = IUI_POS_ABSOLUTE; wli.inset_x = iui_px(0.0f); wli.inset_y = iui_px(0.0f);
                            wli.width = iui_pct(100.0f); wli.height = iui_pct(100.0f);

                            rt->wave_rest = iui_node_create(ctx, IUI_NODE_VECTOR);
                            iui_node_append(ctx, rt->wave_host, rt->wave_rest);
                            iui_node_set_layout(ctx, rt->wave_rest, &wli);
                            iui_node_set_pointer_events(ctx, rt->wave_rest, IUI_PE_NONE);

                            rt->wave_played = iui_node_create(ctx, IUI_NODE_VECTOR);
                            iui_node_append(ctx, rt->wave_host, rt->wave_played);
                            iui_node_set_layout(ctx, rt->wave_played, &wli);
                            iui_node_set_pointer_events(ctx, rt->wave_played, IUI_PE_NONE);

                            rt->wave_head = iui_node_create(ctx, IUI_NODE_VECTOR);
                            iui_node_append(ctx, rt->wave_host, rt->wave_head);
                            iui_node_set_layout(ctx, rt->wave_head, &wli);
                            iui_node_set_pointer_events(ctx, rt->wave_head, IUI_PE_NONE);
                        }

                        /* Master Output Volume */
                        IUI_SLIDER(&(iui_slider_t){
                            .label = "Output Volume", .value = app->ex_swamp_vol,
                            .min_val = 0.0f, .max_val = 1.0f, .step = 0.05f,
                        });
                    }

                    /* 3-Band Live Graphic EQ Card */
                    IUI_CARD(&(iui_card_t){
                        .title    = "3-Band Parametric EQ",
                        .subtitle = "Adjust Bass, Mid, and Treble gain (-12 to +12 dB) — the response curve updates directly in GPU vectors.",
                        .elev     = IUI_ELEV_1,
                        .gap      = iui_rem(0.75f),
                    }) {
                        IUI_GRID(&(iui_grid_t){
                            .cols = compact ? "1fr" : "repeat(auto-fit, minmax(15rem, 1fr))",
                            .gap  = iui_rem(0.95f),
                        }) {
                            /* Sliders + Presets */
                            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.65f), .w = iui_pct(100.0f) }) {
                                IUI_SLIDER(&(iui_slider_t){
                                    .label = "Bass (60 Hz dB)", .value = app->ex_swamp_eq_bass,
                                    .min_val = -12.0f, .max_val = 12.0f, .step = 0.5f,
                                });
                                IUI_SLIDER(&(iui_slider_t){
                                    .label = "Mid (1.2 kHz dB)", .value = app->ex_swamp_eq_mid,
                                    .min_val = -12.0f, .max_val = 12.0f, .step = 0.5f,
                                });
                                IUI_SLIDER(&(iui_slider_t){
                                    .label = "Treble (12 kHz dB)", .value = app->ex_swamp_eq_treble,
                                    .min_val = -12.0f, .max_val = 12.0f, .step = 0.5f,
                                });
                                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.40f), .wrap = true }) {
                                    IUI_BUTTON(&(iui_btn_t){
                                        .label = "Flat", .a11y_label = "Set EQ preset Flat",
                                        .variant = IUI_BTN_SURFACE, .on_click = ex_swamp_on_eq_flat, .ud = app,
                                    });
                                    IUI_BUTTON(&(iui_btn_t){
                                        .label = "Warm", .a11y_label = "Set EQ preset Warm",
                                        .variant = IUI_BTN_SURFACE, .on_click = ex_swamp_on_eq_warm, .ud = app,
                                    });
                                    IUI_BUTTON(&(iui_btn_t){
                                        .label = "Studio", .a11y_label = "Set EQ preset Studio",
                                        .variant = IUI_BTN_TINTED, .on_click = ex_swamp_on_eq_studio, .ud = app,
                                    });
                                }
                            }

                            /* Live Vector EQ Response Curve */
                            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.35f), .w = iui_pct(100.0f) }) {
                                IUI_BOX(&(iui_box_t){
                                    .layout = { .w = iui_pct(100.0f), .h = iui_rem(9.0f), .clip_overflow = true },
                                    .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                                .border_w = 1.0f, .radius_rem = 0.55f },
                                }) {
                                    iui_node_t eq_box = iui_builder_parent(ctx);
                                    iui_layout_in_t eli = iui_layout_in_default();
                                    eli.pos = IUI_POS_ABSOLUTE; eli.inset_x = iui_px(0.0f); eli.inset_y = iui_px(0.0f);
                                    eli.width = iui_pct(100.0f); eli.height = iui_pct(100.0f);

                                    rt->eq_grid = iui_node_create(ctx, IUI_NODE_VECTOR);
                                    iui_node_append(ctx, eq_box, rt->eq_grid);
                                    iui_node_set_layout(ctx, rt->eq_grid, &eli);
                                    iui_node_set_pointer_events(ctx, rt->eq_grid, IUI_PE_NONE);

                                    rt->eq_curve = iui_node_create(ctx, IUI_NODE_VECTOR);
                                    iui_node_append(ctx, eq_box, rt->eq_curve);
                                    iui_node_set_layout(ctx, rt->eq_curve, &eli);
                                    iui_node_set_pointer_events(ctx, rt->eq_curve, IUI_PE_NONE);

                                    rt->eq_dots = iui_node_create(ctx, IUI_NODE_VECTOR);
                                    iui_node_append(ctx, eq_box, rt->eq_dots);
                                    iui_node_set_layout(ctx, rt->eq_dots, &eli);
                                    iui_node_set_pointer_events(ctx, rt->eq_dots, IUI_PE_NONE);
                                }
                                IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .w = iui_pct(100.0f) }) {
                                    IUI_TEXT("60 Hz",  &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .monospace = true });
                                    IUI_TEXT("1.2 kHz",&(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .monospace = true });
                                    IUI_TEXT("12 kHz", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .monospace = true });
                                }
                            }
                        }
                    }
                }
            }

            /* Swampbox Status Strip */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER,
                            .pad = iui_pad_xy_rem(0.85f, 0.50f), .w = iui_pct(100.0f) },
                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f, .radius_rem = 0.45f },
            }) {
                IUI_TEXT_BIND(app->ex_swamp_status_txt, &(iui_text_t){
                    .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true, .fixed_box = true,
                });
            }
        }
    }

    (void)iui_effect_create(ctx, ex_swamp_visual_sync, rt);
}

/* ============================================================================================
 * APP 1: MULTICAST — LIVE STREAM & NETWORK TOPOLOGY CHART (#/examples/multicast)
 * ============================================================================================ */

typedef struct {
    const char *name;
    const char *short_name;
    const char *stage;
    const char *endpoint;
    const char *codec;
    float       def_bitrate;
    int32_t     def_preset;
    bool        def_enabled;
    float       def_rtt;
} ex_mc_node_desc_t;

static const ex_mc_node_desc_t k_mc_nodes[EX_MC_NODE_COUNT] = {
    { "OBS / PipeWire Ingest",     "OBS / PipeWire",  "Ingest",     "pipewire://studio-capture", "1440p60 NV12",  18.0f, 2, true,  1.2f  },
    { "NVENC Hardware Transcoder", "NVENC GPU Core",  "Transcoder", "vk-video://gpu0-nvenc",     "AV1 + H.264",   16.4f, 1, true,  3.8f  },
    { "Twitch RTMP",               "Twitch RTMP",     "Output",     "rtmp://us-west.twitch.tv",  "H.264 1080p60",  8.0f, 1, true,  24.1f },
    { "YouTube HLS",               "YouTube HLS",     "Output",     "https://a.upload.youtube",  "AV1 1440p60",   12.0f, 2, true,  18.6f },
    { "Local MKV Archive",         "Local MKV",       "Output",     "file:///mnt/nvme/vod.mkv",  "HEVC CQP-18",   24.0f, 2, true,  0.4f  },
    { "Monitoring Relay",          "LAN Relay",       "Output",     "webrtc://10.0.4.12:8443",   "H.264 720p60",   4.2f, 0, false, 2.1f  },
};

static const char *const k_mc_preset_labels[3] = { "Fast", "Balanced", "Quality" };

static void ex_mc_compute_live_lbl(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_str_buf_set_cstr(out, iui_sig_get_bool(ctx, app->ex_mc_live) ? "Pause Stream" : "Go Live");
}

static void ex_mc_compute_live_badge(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_str_buf_set_cstr(out, iui_sig_get_bool(ctx, app->ex_mc_live) ? "ON AIR" : "STANDBY");
}

static int32_t ex_mc_compute_live_tone(iui_ctx_t *ctx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    return (int32_t)(iui_sig_get_bool(ctx, app->ex_mc_live) ? IUI_TONE_SUCCESS : IUI_TONE_MUTED);
}

static void ex_mc_refresh_inspector_strings(iui_ctx_t *ctx, site_app_t *app) {
    int32_t sel = iui_sig_get_i32(ctx, app->ex_mc_selected);
    if (sel < 0 || (uint32_t)sel >= EX_MC_NODE_COUNT) sel = 1;
    bool live = iui_sig_get_bool(ctx, app->ex_mc_live);
    bool en   = app->ex_mc_enabled[sel];

    uint32_t active_outs = 0u;
    float total_mbps = 0.0f;
    for (uint32_t i = 2u; i < EX_MC_NODE_COUNT; i++) {
        if (app->ex_mc_enabled[i]) {
            active_outs++;
            total_mbps += app->ex_mc_bitrate[i];
        }
    }

    char gbuf[140], sub[120], dbuf[48], rbuf[48], nrate[32];
    snprintf(gbuf, sizeof(gbuf), "%s  -  %u/4 outputs active  -  Aggregate egress %.1f Mbps",
             live ? "Streaming live telemetry" : "Standby (0% idle CPU)",
             active_outs, (double)total_mbps);
    snprintf(sub, sizeof(sub), "%s  -  %s", k_mc_nodes[sel].stage, k_mc_nodes[sel].codec);
    snprintf(dbuf, sizeof(dbuf), "%d (0.00%%)", (int)app->ex_mc_dropped[sel]);
    snprintf(rbuf, sizeof(rbuf), "%.1f ms", (double)app->ex_mc_rtt[sel]);

    memcpy(app->ex_mc_active_hist, app->ex_mc_hist[sel], sizeof(app->ex_mc_active_hist));

    IUI_BATCH(ctx) {
        iui_sig_set_str(ctx, app->ex_mc_global_txt, gbuf);
        iui_sig_set_str(ctx, app->ex_mc_insp_title, k_mc_nodes[sel].name);
        iui_sig_set_str(ctx, app->ex_mc_insp_sub,   sub);
        iui_sig_set_str(ctx, app->ex_mc_insp_badge, en ? (live ? "TX LIVE" : "ARMED") : "MUTED");
        iui_sig_set_i32(ctx, app->ex_mc_insp_tone,
                        (int32_t)(en ? (live ? IUI_TONE_SUCCESS : IUI_TONE_ACCENT) : IUI_TONE_WARNING));
        iui_sig_set_str(ctx, app->ex_mc_insp_drop,  dbuf);
        iui_sig_set_str(ctx, app->ex_mc_insp_rtt,   rbuf);
        iui_sig_set_str(ctx, app->ex_mc_insp_route, k_mc_nodes[sel].endpoint);
        for (uint32_t i = 0u; i < EX_MC_NODE_COUNT; i++) {
            snprintf(nrate, sizeof(nrate), "%s  %.1f Mbps",
                     app->ex_mc_enabled[i] ? "ON" : "MUTED", (double)app->ex_mc_bitrate[i]);
            iui_sig_set_str(ctx, app->ex_mc_node_rate[i], nrate);
        }
        iui_sig_set_i32(ctx, app->ex_mc_ver, iui_sig_get_i32(ctx, app->ex_mc_ver) + 1);
    }
}

static void ex_mc_select_node(iui_ctx_t *ctx, site_app_t *app, int32_t idx) {
    if (idx < 0 || (uint32_t)idx >= EX_MC_NODE_COUNT) return;
    app->ex_mc_syncing_sel = true;
    IUI_BATCH(ctx) {
        iui_sig_set_i32(ctx, app->ex_mc_selected, idx);
        iui_sig_set_f32(ctx, app->ex_mc_bitrate_sig, app->ex_mc_bitrate[idx]);
        iui_sig_set_i32(ctx, app->ex_mc_preset_sig,  app->ex_mc_preset[idx]);
        iui_sig_set_bool(ctx, app->ex_mc_enabled_sig, app->ex_mc_enabled[idx]);
    }
    app->ex_mc_syncing_sel = false;
    ex_mc_refresh_inspector_strings(ctx, app);
}

static void ex_mc_inspector_write_effect(iui_ctx_t *ctx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    float   br = iui_sig_get_f32(ctx, app->ex_mc_bitrate_sig);
    int32_t pr = iui_sig_get_i32(ctx, app->ex_mc_preset_sig);
    bool    en = iui_sig_get_bool(ctx, app->ex_mc_enabled_sig);
    if (app->ex_mc_syncing_sel) return;
    IUI_UNTRACK(ctx) {
        int32_t sel = iui_sig_get_i32(ctx, app->ex_mc_selected);
        if (sel < 0 || (uint32_t)sel >= EX_MC_NODE_COUNT) sel = 1;
        bool changed = (fabsf(app->ex_mc_bitrate[sel] - br) > 0.01f) ||
                       (app->ex_mc_preset[sel] != pr) ||
                       (app->ex_mc_enabled[sel] != en);
        if (changed) {
            app->ex_mc_bitrate[sel] = br;
            app->ex_mc_preset[sel]  = pr;
            app->ex_mc_enabled[sel] = en;
            for (uint32_t k = 0u; k + 1u < EX_MC_HIST_LEN; k++) {
                app->ex_mc_hist[sel][k] = app->ex_mc_hist[sel][k + 1u];
            }
            app->ex_mc_hist[sel][EX_MC_HIST_LEN - 1u] = en ? br : 0.0f;
            ex_mc_refresh_inspector_strings(ctx, app);
        }
    }
}

static void ex_mc_on_timer(iui_ctx_t *ctx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!app || !iui_sig_get_bool(ctx, app->ex_mc_live)) {
        ex_cancel_timer(ctx, &app->ex_mc_timer);
        return;
    }
    app->ex_mc_tick_seq++;
    for (uint32_t i = 0u; i < EX_MC_NODE_COUNT; i++) {
        float phase = (float)app->ex_mc_tick_seq * 0.72f + (float)i * 1.13f;
        float jitter = 0.45f * sinf(phase) + 0.22f * cosf(phase * 1.9f);
        float sample = app->ex_mc_enabled[i] ? iui_clampf(app->ex_mc_bitrate[i] + jitter, 0.5f, 32.0f) : 0.0f;
        for (uint32_t k = 0u; k + 1u < EX_MC_HIST_LEN; k++) {
            app->ex_mc_hist[i][k] = app->ex_mc_hist[i][k + 1u];
        }
        app->ex_mc_hist[i][EX_MC_HIST_LEN - 1u] = sample;
        app->ex_mc_rtt[i] = iui_clampf(k_mc_nodes[i].def_rtt + 0.8f * sinf(phase * 0.6f), 0.2f, 80.0f);
    }
    ex_mc_refresh_inspector_strings(ctx, app);
}

static void ex_mc_on_toggle_live(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    bool next = !iui_sig_get_bool(ev->ctx, app->ex_mc_live);
    iui_sig_set_bool(ev->ctx, app->ex_mc_live, next);
    if (next) {
        if (iui_timer_is_null(app->ex_mc_timer)) {
            app->ex_mc_timer = iui_timer_every(ev->ctx, 500u, ex_mc_on_timer, app);
        }
    } else {
        ex_cancel_timer(ev->ctx, &app->ex_mc_timer);
    }
    ex_mc_refresh_inspector_strings(ev->ctx, app);
}

typedef struct {
    site_app_t *app;
    int32_t     node_idx;
} ex_mc_pick_ud_t;

static void ex_mc_on_pick_node(iui_ev_t *ev, void *ud) {
    ex_mc_pick_ud_t *pu = (ex_mc_pick_ud_t *)ud;
    if (!pu || !pu->app) return;
    ex_mc_select_node(ev->ctx, pu->app, pu->node_idx);
}

static void ex_mc_on_node_key(iui_ev_t *ev, void *ud) {
    ex_mc_pick_ud_t *pu = (ex_mc_pick_ud_t *)ud;
    if (!pu || !pu->app) return;
    if (ev->key == IUI_KEY_ENTER || ev->key == IUI_KEY_SPACE) {
        ex_mc_select_node(ev->ctx, pu->app, pu->node_idx);
        ev->prevent_default = true;
    }
}

typedef struct {
    site_app_t *app;
    iui_node_t  vec_active;
    iui_node_t  vec_muted;
    iui_node_t  vec_arrows;
    iui_node_t  cards[EX_MC_NODE_COUNT];
    iui_node_t  dots[EX_MC_NODE_COUNT];
    bool        compact_stack;
} ex_mc_graph_rt_t;

static void ex_mc_add_arrow(iui_path_t *p, float tip_x, float tip_y) {
    iui_path_move_to(p, tip_x, tip_y);
    iui_path_line_to(p, tip_x - 8.0f, tip_y - 4.5f);
    iui_path_line_to(p, tip_x - 8.0f, tip_y + 4.5f);
    iui_path_close(p);
}

static void ex_mc_graph_sync(iui_ctx_t *ctx, void *ud) {
    ex_mc_graph_rt_t *rt = (ex_mc_graph_rt_t *)ud;
    if (!rt || !rt->app) return;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    int32_t sel = iui_sig_get_i32(ctx, rt->app->ex_mc_selected);
    bool live   = iui_sig_get_bool(ctx, rt->app->ex_mc_live);
    (void)iui_sig_get_i32(ctx, rt->app->ex_mc_ver);

    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    if (!tok) return;

    /* 1. Update node card borders, tints & status indicator dots (paint-only!) */
    for (uint32_t i = 0u; i < EX_MC_NODE_COUNT; i++) {
        bool is_sel = ((int32_t)i == sel);
        bool en     = rt->app->ex_mc_enabled[i];
        if (iui_node_is_alive(ctx, rt->cards[i])) {
            iui_style_t st = *iui_node_get_style(ctx, rt->cards[i]);
            st.bg_kind    = IUI_BG_SOLID;
            st.bg_tok     = is_sel ? IUI_TOK_SURFACE_TINTED : IUI_TOK_SURFACE_ELEVATED;
            st.border_tok = is_sel ? IUI_TOK_ACCENT : (en ? IUI_TOK_BORDER_STRONG : IUI_TOK_BORDER_SUBTLE);
            st.border_w   = is_sel ? 2.0f : 1.0f;
            iui_node_set_style(ctx, rt->cards[i], &st);
            iui_a11y_set_states(ctx, rt->cards[i], IUI_A11Y_STATE_SELECTED, is_sel);
        }
        if (iui_node_is_alive(ctx, rt->dots[i])) {
            iui_color_tok_t dtok = !en ? IUI_TOK_WARNING_FG : (live ? IUI_TOK_SUCCESS_FG : IUI_TOK_ACCENT);
            iui_node_set_bg_tok(ctx, rt->dots[i], dtok);
        }
    }

    /* 2. Update 2D Vector Topology Edges (desktop 3-tier DAG viewBox 600x320) */
    if (!rt->compact_stack && iui_node_is_alive(ctx, rt->vec_active)) {
        iui_path_t p_act, p_mut, p_arr;
        iui_path_init(&p_act, iui_alloc_default());
        iui_path_init(&p_mut, iui_alloc_default());
        iui_path_init(&p_arr, iui_alloc_default());

        /* Edge 0 -> 1 (Ingest -> NVENC Transcoder) */
        bool e01 = rt->app->ex_mc_enabled[0] && rt->app->ex_mc_enabled[1];
        iui_path_t *t01 = e01 ? &p_act : &p_mut;
        iui_path_move_to(t01, 174.0f, 160.0f);
        iui_path_line_to(t01, 200.0f, 160.0f);
        if (e01) ex_mc_add_arrow(&p_arr, 204.0f, 160.0f);

        /* Edges 1 -> 2..5 (NVENC Transcoder -> 4 Output Destinations) */
        static const float k_dst_y[4] = { 46.0f, 122.0f, 198.0f, 274.0f };
        for (uint32_t d = 0u; d < 4u; d++) {
            bool active_edge = e01 && rt->app->ex_mc_enabled[2u + d];
            iui_path_t *tgt = active_edge ? &p_act : &p_mut;
            float dy = k_dst_y[d];
            iui_path_move_to(tgt, 366.0f, 160.0f);
            iui_path_cubic_to(tgt, 384.0f, 160.0f, 384.0f, dy, 396.0f, dy);
            if (active_edge) ex_mc_add_arrow(&p_arr, 401.0f, dy);
        }

        iui_rgba_t act_col = live ? tok->success_fg : tok->accent;
        iui_node_set_vector(ctx, rt->vec_active, p_act.cmds, p_act.count,
                            iui_rgba(0.0f, 0.0f, 0.0f, 0.0f), act_col, 2.8f);
        iui_node_set_vector_viewbox(ctx, rt->vec_active, 600.0f, 320.0f);

        iui_node_set_vector(ctx, rt->vec_muted, p_mut.cmds, p_mut.count,
                            iui_rgba(0.0f, 0.0f, 0.0f, 0.0f),
                            iui_rgba_a(tok->fg_tertiary, 0.45f), 2.0f);
        iui_node_set_vector_viewbox(ctx, rt->vec_muted, 600.0f, 320.0f);

        iui_node_set_vector(ctx, rt->vec_arrows, p_arr.cmds, p_arr.count,
                            act_col, iui_rgba(0.0f, 0.0f, 0.0f, 0.0f), 0.0f);
        iui_node_set_vector_viewbox(ctx, rt->vec_arrows, 600.0f, 320.0f);

        iui_path_free(&p_act);
        iui_path_free(&p_mut);
        iui_path_free(&p_arr);
    }
}

static void ex_mc_build_node_card(iui_ctx_t *ctx, site_app_t *app, ex_mc_graph_rt_t *rt, uint32_t idx) {
    iui_ctx_t *_iui_ctx = ctx;
    const ex_mc_node_desc_t *nd = &k_mc_nodes[idx];
    ex_mc_pick_ud_t *pu = (ex_mc_pick_ud_t *)iui_scope_alloc(ctx, sizeof(ex_mc_pick_ud_t));
    if (!pu) return;
    pu->app      = app;
    pu->node_idx = (int32_t)idx;

    char a11y[96];
    snprintf(a11y, sizeof(a11y), "Inspect %s topology node", nd->name);

    iui_node_t card = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.20f),
                    .pad = iui_pad_xy_rem(0.70f, 0.55f),
                    .w = iui_pct(100.0f), .min_h = iui_rem(3.9f),
                    .cursor = IUI_CURSOR_POINTER },
        .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_STRONG,
                    .border_w = 1.0f, .radius_rem = 0.55f, .elev = IUI_ELEV_1 },
        .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = a11y,
    });
    IUI_INTO(card) {
        IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                              .gap = iui_rem(0.35f), .w = iui_pct(100.0f) }) {
            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.38f), .align_y = IUI_CENTER, .w = iui_grow(1.0f) }) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .w = iui_rem(0.55f), .h = iui_rem(0.55f), .no_shrink = true },
                    .style  = { .bg_tok = IUI_TOK_ACCENT, .radius_rem = 0.30f },
                }) {
                    rt->dots[idx] = iui_builder_parent(ctx);
                }
                IUI_TEXT(nd->short_name, &(iui_text_t){
                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .overflow = IUI_TEXT_ELLIPSIS,
                });
            }
        }
        IUI_TEXT_BIND(app->ex_mc_node_rate[idx], &(iui_text_t){
            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY,
            .monospace = true, .overflow = IUI_TEXT_ELLIPSIS, .fixed_box = true,
        });
    }
    iui_a11y_set_states(ctx, card, IUI_A11Y_STATE_FOCUSABLE, true);
    iui_node_on(ctx, card, IUI_EV_CLICK,    false, ex_mc_on_pick_node, pu);
    iui_node_on(ctx, card, IUI_EV_KEY_DOWN, false, ex_mc_on_node_key,  pu);
    rt->cards[idx] = card;
}

static void ex_mount_multicast(iui_ctx_t *ctx, iui_node_t parent, site_app_t *app, bool compact, bool narrow) {
    iui_on_cleanup(ctx, ex_cleanup_all_timers, app);
    ex_mc_refresh_inspector_strings(ctx, app);

    ex_mc_graph_rt_t *rt = (ex_mc_graph_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(ex_mc_graph_rt_t));
    if (!rt) return;
    rt->app = app;
    rt->compact_stack = compact;

    IUI_MOUNT(ctx, parent) {
        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.95f), .w = iui_pct(100.0f) }) {
            /* Broadcast Header Bar */
            IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                  .gap = iui_rem(0.65f), .wrap = true, .w = iui_pct(100.0f) }) {
                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.15f) }) {
                    iui_node_t h1 = IUI_TEXT("Multicast  -  Live Stream Router", &(iui_text_t){
                        .role = compact ? IUI_TYPE_H2 : IUI_TYPE_H1,
                        .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                    });
                    iui_a11y_set_role(ctx, h1, IUI_A11Y_ROLE_HEADING);
                    iui_a11y_set_heading_level(ctx, h1, 1u);
                    IUI_TEXT_BIND(app->ex_mc_global_txt, &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true, .fixed_box = true,
                    });
                }
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.50f), .align_y = IUI_CENTER, .wrap = true }) {
                    IUI_BADGE(&(iui_badge_t){
                        .text_sig = app->ex_mc_live_badge,
                        .tone_sig = app->ex_mc_live_tone,
                    });
                    IUI_BUTTON(&(iui_btn_t){
                        .label_sig = app->ex_mc_live_lbl, .a11y_label = "Toggle Multicast live stream telemetry",
                        .icon = IUI_ICON_ZAP, .variant = IUI_BTN_SOLID,
                        .on_click = ex_mc_on_toggle_live, .ud = app,
                    });
                }
            }

            /* Main Split: Interactive Topology Stage + Right Live Node Inspector */
            IUI_GRID(&(iui_grid_t){
                .cols = narrow ? "1fr" : "1fr 18.5rem",
                .gap  = iui_rem(0.95f),
            }) {
                /* Left: Interactive 2D Vector Topology Graph */
                IUI_CARD(&(iui_card_t){
                    .title    = "Signal Routing Topology",
                    .subtitle = "Click any node to inspect encoder preset, bitrate, latency, and toggle its routing edge live.",
                    .elev     = IUI_ELEV_1,
                    .gap      = iui_rem(0.75f),
                }) {
                    if (compact) {
                        /* Mobile (< 34rem): clean stacked 3-tier pipeline */
                        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.55f), .w = iui_pct(100.0f) }) {
                            IUI_TEXT("1. INGEST", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true });
                            ex_mc_build_node_card(ctx, app, rt, 0u);
                            IUI_TEXT("2. HARDWARE TRANSCODER", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true });
                            ex_mc_build_node_card(ctx, app, rt, 1u);
                            IUI_TEXT("3. MULTI-DESTINATION OUTPUTS", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true });
                            for (uint32_t d = 2u; d < EX_MC_NODE_COUNT; d++) {
                                ex_mc_build_node_card(ctx, app, rt, d);
                            }
                        }
                    } else {
                        /* Desktop: Structured 3-column topology canvas with live 2D Vector Bezier edges */
                        IUI_BOX(&(iui_box_t){
                            .layout = { .dir = IUI_DIR_COL, .w = iui_pct(100.0f),
                                        .min_h = iui_rem(22.5f), .pad = iui_pad_xy_rem(0.80f, 0.90f),
                                        .align_y = IUI_CENTER, .clip_overflow = true },
                            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                        .border_w = 1.0f, .radius_rem = 0.60f },
                        }) {
                            iui_node_t stage = iui_builder_parent(ctx);
                            iui_layout_in_t vli = iui_layout_in_default();
                            vli.pos = IUI_POS_ABSOLUTE; vli.inset_x = iui_px(0.0f); vli.inset_y = iui_px(0.0f);
                            vli.width = iui_pct(100.0f); vli.height = iui_pct(100.0f);

                            rt->vec_muted = iui_node_create(ctx, IUI_NODE_VECTOR);
                            iui_node_append(ctx, stage, rt->vec_muted);
                            iui_node_set_layout(ctx, rt->vec_muted, &vli);
                            iui_node_set_pointer_events(ctx, rt->vec_muted, IUI_PE_NONE);

                            rt->vec_active = iui_node_create(ctx, IUI_NODE_VECTOR);
                            iui_node_append(ctx, stage, rt->vec_active);
                            iui_node_set_layout(ctx, rt->vec_active, &vli);
                            iui_node_set_pointer_events(ctx, rt->vec_active, IUI_PE_NONE);

                            rt->vec_arrows = iui_node_create(ctx, IUI_NODE_VECTOR);
                            iui_node_append(ctx, stage, rt->vec_arrows);
                            iui_node_set_layout(ctx, rt->vec_arrows, &vli);
                            iui_node_set_pointer_events(ctx, rt->vec_arrows, IUI_PE_NONE);

                            IUI_GRID(&(iui_grid_t){
                                .cols = "1fr 1fr 1.12fr",
                                .gap  = iui_rem(2.35f),
                            }) {
                                /* Tier 0: Ingest */
                                IUI_COL(&(iui_col_t){ .align_y = IUI_CENTER, .w = iui_pct(100.0f), .h = iui_pct(100.0f) }) {
                                    ex_mc_build_node_card(ctx, app, rt, 0u);
                                }
                                /* Tier 1: NVENC Transcoder */
                                IUI_COL(&(iui_col_t){ .align_y = IUI_CENTER, .w = iui_pct(100.0f), .h = iui_pct(100.0f) }) {
                                    ex_mc_build_node_card(ctx, app, rt, 1u);
                                }
                                /* Tier 2: 4 Output Targets */
                                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.70f), .w = iui_pct(100.0f) }) {
                                    ex_mc_build_node_card(ctx, app, rt, 2u);
                                    ex_mc_build_node_card(ctx, app, rt, 3u);
                                    ex_mc_build_node_card(ctx, app, rt, 4u);
                                    ex_mc_build_node_card(ctx, app, rt, 5u);
                                }
                            }
                        }
                    }

                    /* Compact Topology Legend */
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(1.0f), .wrap = true, .align_y = IUI_CENTER }) {
                        IUI_TEXT("Solid edge = active route", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true });
                        IUI_TEXT("Muted edge = standby / disabled", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true });
                    }
                }

                /* Right: Live Node Inspector */
                IUI_CARD(&(iui_card_t){
                    .title = "Node Inspector",
                    .elev  = IUI_ELEV_2,
                    .gap   = iui_rem(0.75f),
                }) {
                    IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                          .gap = iui_rem(0.45f), .wrap = true, .w = iui_pct(100.0f) }) {
                        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.10f) }) {
                            IUI_TEXT_BIND(app->ex_mc_insp_title, &(iui_text_t){
                                .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true, .fixed_box = true,
                            });
                            IUI_TEXT_BIND(app->ex_mc_insp_sub, &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true, .fixed_box = true,
                            });
                        }
                        IUI_BADGE(&(iui_badge_t){
                            .text_sig = app->ex_mc_insp_badge,
                            .tone_sig = app->ex_mc_insp_tone,
                        });
                    }

                    IUI_TOGGLE_SWITCH(&(iui_switch_t){
                        .label    = "Route Active",
                        .sublabel = "Toggle live forwarding and update topology edge",
                        .checked  = app->ex_mc_enabled_sig,
                    });

                    IUI_SLIDER(&(iui_slider_t){
                        .label = "Target Bitrate (Mbps)", .value = app->ex_mc_bitrate_sig,
                        .min_val = 1.0f, .max_val = 30.0f, .step = 0.5f,
                    });

                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.30f), .w = iui_pct(100.0f) }) {
                        IUI_TEXT("Encoder Preset", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY });
                        IUI_SEGMENTED(&(iui_segmented_t){
                            .labels = k_mc_preset_labels, .count = 3u,
                            .active = app->ex_mc_preset_sig,
                            .a11y_label = "Selected node encoder preset",
                        });
                    }

                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.25f), .w = iui_pct(100.0f) }) {
                        IUI_KV_ROW(&(iui_kv_row_t){ .key = "Dropped Frames", .value_sig = app->ex_mc_insp_drop, .tone = IUI_TONE_SUCCESS });
                        IUI_KV_ROW(&(iui_kv_row_t){ .key = "RTT Latency",    .value_sig = app->ex_mc_insp_rtt,  .tone = IUI_TONE_ACCENT });
                        IUI_KV_ROW(&(iui_kv_row_t){ .key = "Endpoint",       .value_sig = app->ex_mc_insp_route });
                    }

                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.30f), .w = iui_pct(100.0f) }) {
                        IUI_TEXT("Live Bitrate (0 - 32 Mbps)", &(iui_text_t){
                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY,
                        });
                        IUI_SPARKLINE(&(iui_sparkline_t){
                            .samples = app->ex_mc_active_hist, .count = EX_MC_HIST_LEN,
                            .version_sig = app->ex_mc_ver, .tone = IUI_TONE_ACCENT,
                            .area_fill = true, .fixed_range = true,
                            .range_min = 0.0f, .range_max = 32.0f,
                            .w = iui_pct(100.0f), .h = iui_rem(4.6f),
                            .a11y_label = "Selected Multicast node bitrate sparkline",
                        });
                    }
                }
            }
        }
    }

    (void)iui_effect_create(ctx, ex_mc_inspector_write_effect, app);
    (void)iui_effect_create(ctx, ex_mc_graph_sync, rt);
}

/* ============================================================================================
 * APP 2: SYSTEM MONITOR (#/examples/sysmon) — 100% PURE ISO C11 (NATIVE & WASM IDENTICAL)
 * ============================================================================================ */

static const ex_sys_proc_t k_sys_seed_procs[EX_SYS_PROC_COUNT] = {
    { 1042, "ignite-ui-site",   "./bin/ignite-ui-site --size 1440x900",          'S',  4,  1.2f,   42.6f },
    { 1188, "ogre-compositor",  "/usr/bin/ogre-compositor --drm-atomic 144hz",   'R',  8,  6.4f,  184.2f },
    { 1304, "swampbox-audio",   "/usr/bin/swampbox --pipewire-direct 96khz",     'S',  6,  2.1f,   68.5f },
    { 1419, "multicast-nvenc",  "/usr/bin/multicast --av1-gpu0 --rtmp",          'R', 12, 14.8f,  412.0f },
    { 1592, "clangd",           "/usr/bin/clangd --background-index -j=8",       'S', 10,  4.3f,  864.5f },
    { 1705, "pipewire",         "/usr/bin/pipewire -c pipewire.conf",            'S',  3,  0.9f,   31.4f },
    { 1844, "firefox-wayland",  "/usr/lib/firefox/firefox --wayland",            'S', 42,  8.6f, 1248.0f },
    { 1910, "vulkan-loader",    "vk-device-daemon --mesa-radv --idle-zero",      'S',  2,  0.4f,   28.1f },
    { 2051, "wireplumber",      "/usr/bin/wireplumber",                          'S',  4,  0.3f,   24.8f },
    { 2190, "systemd-journald", "/usr/lib/systemd/systemd-journald",             'S',  1,  0.2f,   56.0f },
};

static const char *ex_sys_state_name(char st) {
    switch (st) {
        case 'R': return "Running";
        case 'S': return "Sleeping";
        case 'D': return "Disk wait";
        default:  return "Active";
    }
}

static void ex_sys_compute_live_lbl(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_str_buf_set_cstr(out, iui_sig_get_bool(ctx, app->ex_sys_live) ? "Stop 1Hz" : "Live 1Hz");
}

static void ex_sys_update_inspector(iui_ctx_t *ctx, site_app_t *app) {
    if (app->ex_sys_selected_pid <= 0) {
        iui_sig_set_str(ctx, app->ex_sys_proc_detail,
                        "Click any process row to inspect PID, state, CPU %, RAM, threads, and command.");
        return;
    }
    const ex_sys_proc_t *p = NULL;
    for (uint32_t i = 0u; i < EX_SYS_PROC_COUNT; i++) {
        if (app->ex_sys_procs[i].pid == app->ex_sys_selected_pid) { p = &app->ex_sys_procs[i]; break; }
    }
    if (!p) return;
    char detail[256];
    snprintf(detail, sizeof(detail),
             "PID %d  |  %s  |  State %c (%s)  |  CPU %.1f%%  |  RAM %.1f MiB  |  %d %s  |  %s",
             (int)p->pid, p->name, p->state, ex_sys_state_name(p->state),
             (double)p->cpu_pct, (double)p->rss_mib,
             (int)p->threads, p->threads == 1 ? "thread" : "threads", p->cmdline);
    iui_sig_set_str(ctx, app->ex_sys_proc_detail, detail);
}

static bool ex_sys_proc_before(const ex_sys_proc_t *a, const ex_sys_proc_t *b, int32_t sort_mode) {
    if (sort_mode == 0) {
        if (a->rss_mib != b->rss_mib) return a->rss_mib > b->rss_mib;
    } else if (sort_mode == 1) {
        if (a->cpu_pct != b->cpu_pct) return a->cpu_pct > b->cpu_pct;
    } else if (sort_mode == 2) {
        return a->pid < b->pid;
    } else {
        int c = strcmp(a->name, b->name);
        if (c != 0) return c < 0;
    }
    return a->pid < b->pid;
}

static void ex_sys_rebuild_table(iui_ctx_t *ctx, site_app_t *app) {
    const char *q = iui_sig_get_str(ctx, app->ex_sys_filter_str);
    int32_t sm    = iui_sig_get_i32(ctx, app->ex_sys_sort_mode);

    ex_sys_proc_t sorted[EX_SYS_PROC_COUNT];
    memcpy(sorted, app->ex_sys_procs, sizeof(sorted));
    for (uint32_t i = 1u; i < EX_SYS_PROC_COUNT; i++) {
        ex_sys_proc_t key = sorted[i];
        uint32_t j = i;
        while (j > 0u && ex_sys_proc_before(&key, &sorted[j - 1u], sm)) {
            sorted[j] = sorted[j - 1u];
            j--;
        }
        sorted[j] = key;
    }

    uint32_t out = 0u;
    int32_t sel_idx = -1;
    for (uint32_t i = 0u; i < EX_SYS_PROC_COUNT; i++) {
        const ex_sys_proc_t *p = &sorted[i];
        char pid_s[16];
        snprintf(pid_s, sizeof(pid_s), "%d", (int)p->pid);
        if (q && q[0] && !site_str_icontains(p->name, q) && !site_str_icontains(pid_s, q)) continue;

        app->ex_sys_shown[out] = *p;
        if (app->ex_sys_selected_pid == p->pid) sel_idx = (int32_t)out;

        uint32_t base = out * 5u;
        snprintf(app->ex_sys_cells[base + 0u], 32u, "%d", (int)p->pid);
        snprintf(app->ex_sys_cells[base + 1u], 32u, "%s", p->name);
        snprintf(app->ex_sys_cells[base + 2u], 32u, "%.1f%%", (double)p->cpu_pct);
        snprintf(app->ex_sys_cells[base + 3u], 32u, "%.1f MiB", (double)p->rss_mib);
        snprintf(app->ex_sys_cells[base + 4u], 32u, "%s", ex_sys_state_name(p->state));
        for (uint32_t c = 0u; c < 5u; c++) app->ex_sys_cell_ptrs[base + c] = app->ex_sys_cells[base + c];
        out++;
    }
    app->ex_sys_shown_rows = out;
    iui_sig_set_i32(ctx, app->ex_sys_sel_row, sel_idx);
    ex_sys_update_inspector(ctx, app);
    iui_sig_set_i32(ctx, app->ex_sys_table_ver, iui_sig_get_i32(ctx, app->ex_sys_table_ver) + 1);
}

static void ex_sys_sample_snapshot(iui_ctx_t *ctx, site_app_t *app) {
    app->ex_sys_tick_seq++;
    float t = (float)app->ex_sys_tick_seq * 0.55f;

    float core_sum = 0.0f;
    float cores[EX_SYS_CORE_COUNT];
    for (uint32_t c = 0u; c < EX_SYS_CORE_COUNT; c++) {
        float base = 22.0f + (float)((c * 13u) % 38u);
        float wave = 16.0f * sinf(t + (float)c * 0.85f) + 7.0f * cosf(t * 1.6f - (float)c * 0.4f);
        cores[c] = iui_clampf(base + wave, 4.0f, 96.0f);
        core_sum += cores[c];
    }
    float cpu_pct = core_sum / (float)EX_SYS_CORE_COUNT;
    float mem_used = iui_clampf(14.2f + 0.65f * sinf(t * 0.42f), 8.0f, 29.0f);
    float mem_pct  = 100.0f * (mem_used / 32.0f);
    float swap_used = iui_clampf(0.8f + 0.12f * cosf(t * 0.30f), 0.1f, 4.0f);

    for (uint32_t k = 0u; k + 1u < EX_SYS_HIST_LEN; k++) {
        app->ex_sys_cpu_hist[k] = app->ex_sys_cpu_hist[k + 1u];
        app->ex_sys_mem_hist[k] = app->ex_sys_mem_hist[k + 1u];
    }
    app->ex_sys_cpu_hist[EX_SYS_HIST_LEN - 1u] = cpu_pct;
    app->ex_sys_mem_hist[EX_SYS_HIST_LEN - 1u] = mem_pct;

    for (uint32_t i = 0u; i < EX_SYS_PROC_COUNT; i++) {
        float ph = t + (float)i * 0.91f;
        app->ex_sys_procs[i].cpu_pct = iui_clampf(k_sys_seed_procs[i].cpu_pct + 1.8f * sinf(ph), 0.1f, 48.0f);
        app->ex_sys_procs[i].rss_mib = iui_clampf(k_sys_seed_procs[i].rss_mib + 4.5f * cosf(ph * 0.5f), 12.0f, 2048.0f);
    }

    char c_lbl[64], m_lbl[80], s_lbl[64], l_lbl[96];
    snprintf(c_lbl, sizeof(c_lbl), "Aggregate CPU  %.1f%% (8 logical cores)", (double)cpu_pct);
    snprintf(m_lbl, sizeof(m_lbl), "RAM  %.1f / 32.0 GiB (%.0f%%)", (double)mem_used, (double)mem_pct);
    snprintf(s_lbl, sizeof(s_lbl), "Swap  %.1f / 8.0 GiB (%.0f%%)", (double)swap_used, (double)(swap_used / 8.0f * 100.0f));
    snprintf(l_lbl, sizeof(l_lbl), "Load %.2f  %.2f  %.2f  -  Tasks 312 (2 running)  -  Sample #%u",
             (double)(1.20f + 0.35f * sinf(t)), (double)(1.18f + 0.15f * cosf(t * 0.5f)), 1.09,
             app->ex_sys_tick_seq);

    IUI_BATCH(ctx) {
        iui_sig_set_f32(ctx, app->ex_sys_cpu_frac,  cpu_pct / 100.0f);
        iui_sig_set_f32(ctx, app->ex_sys_mem_frac,  mem_pct / 100.0f);
        iui_sig_set_f32(ctx, app->ex_sys_swap_frac, swap_used / 8.0f);
        for (uint32_t c = 0u; c < EX_SYS_CORE_COUNT; c++) {
            iui_sig_set_f32(ctx, app->ex_sys_core_frac[c], cores[c] / 100.0f);
        }
        iui_sig_set_str(ctx, app->ex_sys_cpu_lbl,  c_lbl);
        iui_sig_set_str(ctx, app->ex_sys_mem_lbl,  m_lbl);
        iui_sig_set_str(ctx, app->ex_sys_swap_lbl, s_lbl);
        iui_sig_set_str(ctx, app->ex_sys_load_lbl, l_lbl);
        iui_sig_set_i32(ctx, app->ex_sys_spark_ver, iui_sig_get_i32(ctx, app->ex_sys_spark_ver) + 1);
        ex_sys_rebuild_table(ctx, app);
    }
}

static void ex_sys_on_timer(iui_ctx_t *ctx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!app || !iui_sig_get_bool(ctx, app->ex_sys_live)) {
        ex_cancel_timer(ctx, &app->ex_sys_timer);
        return;
    }
    ex_sys_sample_snapshot(ctx, app);
}

static void ex_sys_on_sample_now(iui_ev_t *ev, void *ud) {
    ex_sys_sample_snapshot(ev->ctx, (site_app_t *)ud);
}

static void ex_sys_on_toggle_live(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    bool next = !iui_sig_get_bool(ev->ctx, app->ex_sys_live);
    iui_sig_set_bool(ev->ctx, app->ex_sys_live, next);
    if (next) {
        ex_sys_sample_snapshot(ev->ctx, app);
        if (iui_timer_is_null(app->ex_sys_timer)) {
            app->ex_sys_timer = iui_timer_every(ev->ctx, 1000u, ex_sys_on_timer, app);
        }
    } else {
        ex_cancel_timer(ev->ctx, &app->ex_sys_timer);
    }
}

static void ex_sys_on_select_row(iui_ctx_t *ctx, int32_t orig_row, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (orig_row < 0 || (uint32_t)orig_row >= app->ex_sys_shown_rows) return;
    app->ex_sys_selected_pid = app->ex_sys_shown[orig_row].pid;
    ex_sys_update_inspector(ctx, app);
}

static void ex_sys_filter_sort_effect(iui_ctx_t *ctx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    (void)iui_sig_get_str(ctx, app->ex_sys_filter_str);
    (void)iui_sig_get_i32(ctx, app->ex_sys_sort_mode);
    IUI_UNTRACK(ctx) { ex_sys_rebuild_table(ctx, app); }
}

static void ex_sys_mount_table(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    static const iui_table_col_t k_cols[5] = {
        { "PID",     0.65f, false },
        { "Process", 1.65f, false },
        { "CPU %",   0.75f, false },
        { "RAM",     0.95f, false },
        { "State",   0.85f, false },
    };
    IUI_MOUNT(ctx, parent) {
        if (app->ex_sys_shown_rows == 0u) {
            IUI_TEXT("No processes match the current filter.", &(iui_text_t){
                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
            });
        } else {
            IUI_BOX(&(iui_box_t){
                .layout = { .w = iui_pct(100.0f), .scroll_x = true, .clip_overflow = true,
                            .pad = iui_pad_trbl_rem(0.0f, 0.0f, 0.55f, 0.0f) },
            }) {
                IUI_BOX(&(iui_box_t){ .layout = { .w = iui_pct(100.0f), .min_w = iui_rem(30.0f) } }) {
                    IUI_TABLE(&(iui_table_t){
                        .cols         = k_cols,
                        .col_count    = 5u,
                        .cells        = app->ex_sys_cell_ptrs,
                        .row_count    = app->ex_sys_shown_rows,
                        .selected_row = app->ex_sys_sel_row,
                        .on_select    = ex_sys_on_select_row,
                        .ud           = app,
                        .a11y_label   = "System monitor process table",
                    });
                }
            }
        }
    }
}

static void ex_mount_sysmon(iui_ctx_t *ctx, iui_node_t parent, site_app_t *app, bool compact, bool narrow) {
    (void)narrow;
    iui_on_cleanup(ctx, ex_cleanup_all_timers, app);
    static const char *const k_sort_lbls[4] = { "RAM", "CPU %", "PID", "Process" };
    static const char *const k_core_lbls[EX_SYS_CORE_COUNT] = {
        "Core 0", "Core 1", "Core 2", "Core 3", "Core 4", "Core 5", "Core 6", "Core 7"
    };

    IUI_MOUNT(ctx, parent) {
        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.95f), .w = iui_pct(100.0f) }) {
            /* Header Toolbar */
            IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                  .gap = iui_rem(0.60f), .wrap = true, .w = iui_pct(100.0f) }) {
                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.15f) }) {
                    iui_node_t h1 = IUI_TEXT("System Monitor", &(iui_text_t){
                        .role = compact ? IUI_TYPE_H2 : IUI_TYPE_H1,
                        .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                    });
                    iui_a11y_set_role(ctx, h1, IUI_A11Y_ROLE_HEADING);
                    iui_a11y_set_heading_level(ctx, h1, 1u);
                    IUI_TEXT_BIND(app->ex_sys_load_lbl, &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .monospace = true, .wrap = true,
                    });
                }
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_y = IUI_CENTER, .wrap = true }) {
                    IUI_BUTTON(&(iui_btn_t){
                        .label = "Sample Now", .a11y_label = "Sample system metrics now",
                        .icon = IUI_ICON_ZAP, .variant = IUI_BTN_TINTED,
                        .on_click = ex_sys_on_sample_now, .ud = app,
                    });
                    IUI_BUTTON(&(iui_btn_t){
                        .label_sig = app->ex_sys_live_lbl, .a11y_label = "Toggle 1Hz live telemetry polling",
                        .icon = IUI_ICON_PLAY, .variant = IUI_BTN_SURFACE,
                        .on_click = ex_sys_on_toggle_live, .ud = app,
                    });
                }
            }

            /* CPU Multi-Core + Memory/Swap Cards */
            IUI_GRID(&(iui_grid_t){
                .cols = compact ? "1fr" : "repeat(auto-fit, minmax(18rem, 1fr))",
                .gap  = iui_rem(0.90f),
            }) {
                IUI_CARD(&(iui_card_t){ .title = "Processor (8 Cores)", .elev = IUI_ELEV_1, .gap = iui_rem(0.60f) }) {
                    IUI_TEXT_BIND(app->ex_sys_cpu_lbl, &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG, .monospace = true, .wrap = true, .fixed_box = true,
                    });
                    IUI_SPARKLINE(&(iui_sparkline_t){
                        .samples = app->ex_sys_cpu_hist, .count = EX_SYS_HIST_LEN,
                        .version_sig = app->ex_sys_spark_ver, .tone = IUI_TONE_ACCENT,
                        .area_fill = true, .fixed_range = true, .range_min = 0.0f, .range_max = 100.0f,
                        .w = iui_pct(100.0f), .h = iui_rem(4.2f),
                        .a11y_label = "System CPU usage sparkline",
                    });
                    IUI_GRID(&(iui_grid_t){
                        .cols = compact ? "1fr 1fr" : "repeat(auto-fit, minmax(7.0rem, 1fr))",
                        .gap  = iui_rem(0.45f),
                    }) {
                        for (uint32_t c = 0u; c < EX_SYS_CORE_COUNT; c++) {
                            IUI_PROGRESS_BAR(&(iui_progress_t){
                                .label = k_core_lbls[c],
                                .value = app->ex_sys_core_frac[c],
                                .tone  = (c % 2u == 0u) ? IUI_TONE_ACCENT : IUI_TONE_SUCCESS,
                                .w     = iui_pct(100.0f),
                            });
                        }
                    }
                }

                IUI_CARD(&(iui_card_t){ .title = "Memory & Swap", .elev = IUI_ELEV_1, .gap = iui_rem(0.60f) }) {
                    IUI_TEXT_BIND(app->ex_sys_mem_lbl, &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_SUCCESS_FG, .monospace = true, .wrap = true, .fixed_box = true,
                    });
                    IUI_PROGRESS_BAR(&(iui_progress_t){
                        .value = app->ex_sys_mem_frac, .tone = IUI_TONE_SUCCESS, .w = iui_pct(100.0f),
                    });
                    IUI_TEXT_BIND(app->ex_sys_swap_lbl, &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .monospace = true, .wrap = true, .fixed_box = true,
                    });
                    IUI_PROGRESS_BAR(&(iui_progress_t){
                        .value = app->ex_sys_swap_frac, .tone = IUI_TONE_WARNING, .w = iui_pct(100.0f),
                    });
                    IUI_SPARKLINE(&(iui_sparkline_t){
                        .samples = app->ex_sys_mem_hist, .count = EX_SYS_HIST_LEN,
                        .version_sig = app->ex_sys_spark_ver, .tone = IUI_TONE_SUCCESS,
                        .area_fill = true, .fixed_range = true, .range_min = 0.0f, .range_max = 100.0f,
                        .w = iui_pct(100.0f), .h = iui_rem(4.8f),
                        .a11y_label = "System memory usage sparkline",
                    });
                }
            }

            /* Sortable Process Table & Inspector */
            IUI_CARD(&(iui_card_t){
                .title    = "Active Processes",
                .subtitle = "Filter by name or PID, change sort order, and click any row to inspect command details.",
                .elev     = IUI_ELEV_1,
                .gap      = iui_rem(0.65f),
            }) {
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.55f), .align_x = IUI_SPACE_BETWEEN,
                                      .align_y = IUI_CENTER, .wrap = true, .w = iui_pct(100.0f) }) {
                    IUI_TEXTFIELD(&(iui_textfield_t){
                        .doc         = app->ex_sys_filter_doc,
                        .value_sig   = app->ex_sys_filter_str,
                        .placeholder = "Filter process or PID...",
                        .a11y_label  = "Filter system monitor processes",
                        .w           = compact ? iui_pct(100.0f) : iui_rem(17.0f),
                    });
                    IUI_SEGMENTED(&(iui_segmented_t){
                        .labels = k_sort_lbls, .count = 4u,
                        .active = app->ex_sys_sort_mode,
                        .a11y_label = "Sort process table by column",
                    });
                }

                /* Selected Process Inspector Panel */
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER,
                                .pad = iui_pad_xy_rem(0.75f, 0.50f), .w = iui_pct(100.0f) },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_STRONG,
                                .border_w = 1.0f, .radius_rem = 0.45f },
                    .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Selected process details",
                }) {
                    IUI_TEXT_BIND(app->ex_sys_proc_detail, &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY,
                        .monospace = true, .wrap = true, .fixed_box = true,
                    });
                }

                IUI_REACTIVE_SLOT(app->ex_sys_table_ver, ex_sys_mount_table, app);
            }
        }
    }

    (void)iui_effect_create(ctx, ex_sys_filter_sort_effect, app);
}

/* ============================================================================================
 * APP 3: NOTES — SPLIT-PANE MARKDOWN / CODE WORKSPACE (#/examples/notes)
 * ============================================================================================ */

static uint32_t ex_notes_count_words(const char *s, size_t len) {
    uint32_t words = 0u;
    bool in_w = false;
    for (size_t i = 0u; i < len; i++) {
        char c = s[i];
        bool sp = (c == ' ' || c == '\t' || c == '\n' || c == '\r');
        if (!sp && !in_w) { words++; in_w = true; }
        else if (sp) { in_w = false; }
    }
    return words;
}

static void ex_notes_add(iui_ctx_t *ctx, site_app_t *app, const char *title, const char *body) {
    if (app->ex_notes_count >= EX_NOTES_MAX) return;
    ex_note_item_t *it = &app->ex_notes_items[app->ex_notes_count++];
    it->id        = ++app->ex_notes_next_id;
    snprintf(it->title, sizeof(it->title), "%s", (title && title[0]) ? title : "Untitled Note");
    it->title_doc = iui_doc_create(ctx, it->title);
    it->body_doc  = iui_doc_create(ctx, body ? body : "");
    char m[32];
    uint32_t lc = iui_doc_line_count(ctx, it->body_doc);
    snprintf(m, sizeof(m), "%u %s", lc, lc == 1u ? "line" : "lines");
    it->line_meta = iui_sig_str(ctx, m);
}

static void ex_notes_compute_stats(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t idx = iui_sig_get_i32(ctx, app->ex_notes_active);
    if (app->ex_notes_count == 0u || idx < 0 || (uint32_t)idx >= app->ex_notes_count) {
        iui_str_buf_set_cstr(out, "0 words  -  0 lines  -  0 chars");
        return;
    }
    iui_doc_t doc = app->ex_notes_items[idx].body_doc;
    if (!iui_doc_is_alive(ctx, doc)) {
        iui_str_buf_set_cstr(out, "0 words  -  0 lines  -  0 chars");
        return;
    }
    (void)iui_sig_get_i32(ctx, iui_doc_version_sig(ctx, doc));
    iui_str_buf_t tmp;
    iui_str_buf_init(&tmp, iui_alloc_default());
    uint32_t words = 0u;
    if (iui_doc_get_text(ctx, doc, &tmp)) {
        words = ex_notes_count_words(iui_str_buf_cstr(&tmp), tmp.len);
    }
    iui_str_buf_free(&tmp);
    uint32_t lc = iui_doc_line_count(ctx, doc);
    uint32_t ch = iui_doc_len(ctx, doc);
    iui_str_fmt(out, "%u %s  -  %u %s  -  %u chars  -  Undo depth %u  -  %u notes",
                words, words == 1u ? "word" : "words",
                lc,    lc    == 1u ? "line" : "lines",
                ch, iui_doc_undo_depth(ctx, doc), app->ex_notes_count);
}

static bool ex_notes_matches_query(iui_ctx_t *ctx, const ex_note_item_t *it, const char *q) {
    if (!q || !q[0]) return true;
    if (site_str_icontains(it->title, q)) return true;
    if (!iui_doc_is_alive(ctx, it->body_doc)) return false;
    iui_str_buf_t tmp;
    iui_str_buf_init(&tmp, iui_alloc_default());
    bool hit = false;
    if (iui_doc_get_text(ctx, it->body_doc, &tmp)) {
        hit = site_str_icontains(iui_str_buf_cstr(&tmp), q);
    }
    iui_str_buf_free(&tmp);
    return hit;
}

static void ex_notes_on_title_change(iui_ctx_t *ctx, iui_doc_t doc, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t idx = iui_sig_get_i32(ctx, app->ex_notes_active);
    if (idx < 0 || (uint32_t)idx >= app->ex_notes_count) return;
    iui_str_buf_t tmp;
    iui_str_buf_init(&tmp, iui_alloc_default());
    if (iui_doc_get_text(ctx, doc, &tmp)) {
        const char *t = iui_str_buf_cstr(&tmp);
        snprintf(app->ex_notes_items[idx].title, sizeof(app->ex_notes_items[idx].title),
                 "%s", (t && t[0]) ? t : "Untitled Note");
    }
    iui_str_buf_free(&tmp);
    iui_sig_set_i32(ctx, app->ex_notes_list_ver, iui_sig_get_i32(ctx, app->ex_notes_list_ver) + 1);
}

static void ex_notes_on_body_change(iui_ctx_t *ctx, iui_doc_t doc, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t idx = iui_sig_get_i32(ctx, app->ex_notes_active);
    if (idx < 0 || (uint32_t)idx >= app->ex_notes_count) return;
    char m[32];
    uint32_t lc = iui_doc_line_count(ctx, doc);
    snprintf(m, sizeof(m), "%u %s", lc, lc == 1u ? "line" : "lines");
    iui_sig_set_str(ctx, app->ex_notes_items[idx].line_meta, m);
    const char *q = iui_sig_get_str(ctx, app->ex_notes_search_str);
    if (q && q[0]) {
        iui_sig_set_i32(ctx, app->ex_notes_list_ver, iui_sig_get_i32(ctx, app->ex_notes_list_ver) + 1);
    }
}

static void ex_notes_on_new(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (app->ex_notes_count >= EX_NOTES_MAX) {
        if (app->toasts) iui_toast_push(app->toasts, "Maximum demo notes reached (10)", IUI_TONE_WARNING, 1500u);
        return;
    }
    char title[48];
    snprintf(title, sizeof(title), "Scratch Note #%llu", (unsigned long long)(app->ex_notes_next_id + 1u));
    ex_notes_add(ev->ctx, app, title, "# New Note\n\nStart typing here - undo/redo and live body search are active.\n");
    IUI_BATCH(ev->ctx) {
        iui_sig_set_i32(ev->ctx, app->ex_notes_active, (int32_t)(app->ex_notes_count - 1u));
        iui_sig_set_i32(ev->ctx, app->ex_notes_list_ver, iui_sig_get_i32(ev->ctx, app->ex_notes_list_ver) + 1);
    }
    if (app->toasts) iui_toast_push(app->toasts, "Created new note", IUI_TONE_SUCCESS, 1300u);
}

static void ex_notes_on_del(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (app->ex_notes_count <= 1u) {
        if (app->toasts) iui_toast_push(app->toasts, "Keep at least one note", IUI_TONE_DEFAULT, 1300u);
        return;
    }
    int32_t idx = iui_sig_get_i32(ev->ctx, app->ex_notes_active);
    if (idx < 0 || (uint32_t)idx >= app->ex_notes_count) return;
    iui_doc_destroy(ev->ctx, app->ex_notes_items[idx].title_doc);
    iui_doc_destroy(ev->ctx, app->ex_notes_items[idx].body_doc);
    for (uint32_t i = (uint32_t)idx; i + 1u < app->ex_notes_count; i++) {
        app->ex_notes_items[i] = app->ex_notes_items[i + 1u];
    }
    app->ex_notes_count--;
    int32_t nxt = idx >= (int32_t)app->ex_notes_count ? (int32_t)app->ex_notes_count - 1 : idx;
    IUI_BATCH(ev->ctx) {
        iui_sig_set_i32(ev->ctx, app->ex_notes_active, nxt);
        iui_sig_set_i32(ev->ctx, app->ex_notes_list_ver, iui_sig_get_i32(ev->ctx, app->ex_notes_list_ver) + 1);
    }
}

static void ex_notes_on_undo(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t idx = iui_sig_get_i32(ev->ctx, app->ex_notes_active);
    if (idx >= 0 && (uint32_t)idx < app->ex_notes_count) {
        (void)iui_doc_undo(ev->ctx, app->ex_notes_items[idx].body_doc);
    }
}

static void ex_notes_on_redo(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t idx = iui_sig_get_i32(ev->ctx, app->ex_notes_active);
    if (idx >= 0 && (uint32_t)idx < app->ex_notes_count) {
        (void)iui_doc_redo(ev->ctx, app->ex_notes_items[idx].body_doc);
    }
}

static void ex_notes_on_copy(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t idx = iui_sig_get_i32(ev->ctx, app->ex_notes_active);
    if (idx < 0 || (uint32_t)idx >= app->ex_notes_count) return;
    iui_str_buf_t tmp;
    iui_str_buf_init(&tmp, iui_alloc_default());
    if (iui_doc_get_text(ev->ctx, app->ex_notes_items[idx].body_doc, &tmp)) {
        iui_clipboard_set(ev->ctx, iui_str_buf_cstr(&tmp), tmp.len);
        if (app->toasts) iui_toast_push(app->toasts, "Copied active note to clipboard", IUI_TONE_SUCCESS, 1400u);
    }
    iui_str_buf_free(&tmp);
}

typedef struct {
    site_app_t *app;
    int32_t     idx;
} ex_note_pick_ud_t;

static void ex_notes_on_pick(iui_ev_t *ev, void *ud) {
    ex_note_pick_ud_t *pu = (ex_note_pick_ud_t *)ud;
    if (!pu || !pu->app) return;
    IUI_BATCH(ev->ctx) {
        iui_sig_set_i32(ev->ctx, pu->app->ex_notes_active, pu->idx);
        iui_sig_set_i32(ev->ctx, pu->app->ex_notes_list_ver, iui_sig_get_i32(ev->ctx, pu->app->ex_notes_list_ver) + 1);
    }
}

static void ex_notes_on_pick_key(iui_ev_t *ev, void *ud) {
    ex_note_pick_ud_t *pu = (ex_note_pick_ud_t *)ud;
    if (!pu || !pu->app) return;
    if (ev->key == IUI_KEY_ENTER || ev->key == IUI_KEY_SPACE) {
        IUI_BATCH(ev->ctx) {
            iui_sig_set_i32(ev->ctx, pu->app->ex_notes_active, pu->idx);
            iui_sig_set_i32(ev->ctx, pu->app->ex_notes_list_ver, iui_sig_get_i32(ev->ctx, pu->app->ex_notes_list_ver) + 1);
        }
        ev->prevent_default = true;
    }
}

static void ex_notes_search_effect(iui_ctx_t *ctx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    (void)iui_sig_get_str(ctx, app->ex_notes_search_str);
    IUI_UNTRACK(ctx) {
        iui_sig_set_i32(ctx, app->ex_notes_list_ver, iui_sig_get_i32(ctx, app->ex_notes_list_ver) + 1);
    }
}

static void ex_notes_mount_list(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    const char *q   = iui_sig_get_str(ctx, app->ex_notes_search_str);
    int32_t active  = iui_sig_get_i32(ctx, app->ex_notes_active);

    IUI_MOUNT(ctx, parent) {
        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.32f), .w = iui_pct(100.0f) }) {
            uint32_t shown = 0u;
            for (uint32_t i = 0u; i < app->ex_notes_count; i++) {
                if (q && q[0] && !ex_notes_matches_query(ctx, &app->ex_notes_items[i], q)) continue;
                shown++;
                ex_note_pick_ud_t *pu = (ex_note_pick_ud_t *)iui_scope_alloc(ctx, sizeof(ex_note_pick_ud_t));
                if (!pu) continue;
                pu->app = app;
                pu->idx = (int32_t)i;
                bool sel = ((int32_t)i == active);

                char a11y[96];
                snprintf(a11y, sizeof(a11y), "Open note %s", app->ex_notes_items[i].title);

                iui_node_t row = iui_build_box(ctx, &(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.10f),
                                .pad = iui_pad_xy_rem(0.65f, 0.45f), .w = iui_pct(100.0f),
                                .min_h = iui_rem(2.7f), .cursor = IUI_CURSOR_POINTER },
                    .style  = { .bg_tok = sel ? IUI_TOK_SURFACE_TINTED : IUI_TOK_SURFACE_ELEVATED,
                                .border_tok = sel ? IUI_TOK_ACCENT : IUI_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.45f },
                    .role   = IUI_A11Y_ROLE_LISTITEM, .a11y_label = a11y,
                });
                IUI_INTO(row) {
                    IUI_TEXT(app->ex_notes_items[i].title, &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .overflow = IUI_TEXT_ELLIPSIS,
                    });
                    IUI_TEXT_BIND(app->ex_notes_items[i].line_meta, &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .fixed_box = true,
                    });
                }
                iui_a11y_set_states(ctx, row, IUI_A11Y_STATE_FOCUSABLE, true);
                iui_a11y_set_states(ctx, row, IUI_A11Y_STATE_SELECTED, sel);
                iui_node_on(ctx, row, IUI_EV_CLICK,    false, ex_notes_on_pick,     pu);
                iui_node_on(ctx, row, IUI_EV_KEY_DOWN, false, ex_notes_on_pick_key, pu);
            }
            if (shown == 0u) {
                IUI_TEXT("No notes match that search.", &(iui_text_t){
                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true,
                });
            }
        }
    }
}

static void ex_notes_mount_editor(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t idx = iui_sig_get_i32(ctx, app->ex_notes_active);
    if (app->ex_notes_count == 0u || idx < 0 || (uint32_t)idx >= app->ex_notes_count) return;
    ex_note_item_t *it = &app->ex_notes_items[idx];

    IUI_MOUNT(ctx, parent) {
        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.60f), .w = iui_pct(100.0f) }) {
            IUI_TEXTFIELD(&(iui_textfield_t){
                .doc         = it->title_doc,
                .placeholder = "Note title...",
                .a11y_label  = "Active note title field",
                .w           = iui_pct(100.0f),
                .on_change   = ex_notes_on_title_change,
                .ud          = app,
            });
            IUI_CODE_EDITOR(&(iui_editor_t){
                .doc          = it->body_doc,
                .lang         = IUI_LANG_C11,
                .line_numbers = true,
                .w            = iui_pct(100.0f),
                .h            = iui_rem(18.5f),
                .a11y_label   = "Notes markdown and code editor",
                .on_change    = ex_notes_on_body_change,
                .ud           = app,
            });
        }
    }
}

static void ex_mount_notes(iui_ctx_t *ctx, iui_node_t parent, site_app_t *app, bool compact, bool narrow) {
    IUI_MOUNT(ctx, parent) {
        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.90f), .w = iui_pct(100.0f) }) {
            /* Header + Action Strip */
            IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                  .gap = iui_rem(0.60f), .wrap = true, .w = iui_pct(100.0f) }) {
                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.15f) }) {
                    iui_node_t h1 = IUI_TEXT("Notes  -  Split-Pane Workspace", &(iui_text_t){
                        .role = compact ? IUI_TYPE_H2 : IUI_TYPE_H1,
                        .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                    });
                    iui_a11y_set_role(ctx, h1, IUI_A11Y_ROLE_HEADING);
                    iui_a11y_set_heading_level(ctx, h1, 1u);
                    IUI_TEXT("Live UTF-8 gap-buffer editing with full-body search, syntax coloring, and coalesced Undo/Redo.",
                             &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                }
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .align_y = IUI_CENTER, .wrap = true }) {
                    IUI_BUTTON(&(iui_btn_t){ .label = "New Note", .icon = IUI_ICON_PLUS,  .variant = IUI_BTN_SOLID,   .on_click = ex_notes_on_new,  .ud = app });
                    IUI_BUTTON(&(iui_btn_t){ .label = "Undo",     .a11y_label = "Undo note edit", .variant = IUI_BTN_SURFACE, .on_click = ex_notes_on_undo, .ud = app });
                    IUI_BUTTON(&(iui_btn_t){ .label = "Redo",     .a11y_label = "Redo note edit", .variant = IUI_BTN_SURFACE, .on_click = ex_notes_on_redo, .ud = app });
                    IUI_BUTTON(&(iui_btn_t){ .label = "Copy",     .icon = IUI_ICON_COPY,  .variant = IUI_BTN_GHOST,   .on_click = ex_notes_on_copy, .ud = app });
                    IUI_BUTTON(&(iui_btn_t){ .label = "Delete",   .icon = IUI_ICON_CLOSE, .variant = IUI_BTN_GHOST,   .on_click = ex_notes_on_del,  .ud = app });
                }
            }

            /* Split Workspace */
            IUI_GRID(&(iui_grid_t){
                .cols = narrow ? "1fr" : "15.5rem 1fr",
                .gap  = iui_rem(0.90f),
            }) {
                IUI_CARD(&(iui_card_t){ .title = "Notebooks", .elev = IUI_ELEV_1, .gap = iui_rem(0.55f) }) {
                    IUI_TEXTFIELD(&(iui_textfield_t){
                        .doc         = app->ex_notes_search_doc,
                        .value_sig   = app->ex_notes_search_str,
                        .placeholder = "Search titles & body...",
                        .a11y_label  = "Search notes titles and body",
                        .w           = iui_pct(100.0f),
                    });
                    IUI_REACTIVE_SLOT(app->ex_notes_list_ver, ex_notes_mount_list, app);
                }

                IUI_CARD(&(iui_card_t){ .title = "Editor", .elev = IUI_ELEV_1, .gap = iui_rem(0.65f) }) {
                    IUI_REACTIVE_SLOT(app->ex_notes_active, ex_notes_mount_editor, app);
                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER,
                                    .pad = iui_pad_xy_rem(0.75f, 0.45f), .w = iui_pct(100.0f) },
                        .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                    .border_w = 1.0f, .radius_rem = 0.45f },
                    }) {
                        IUI_TEXT_BIND(app->ex_notes_stats_txt, &(iui_text_t){
                            .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true, .fixed_box = true,
                        });
                    }
                }
            }
        }
    }

    (void)iui_effect_create(ctx, ex_notes_search_effect, app);
}

/* ============================================================================================
 * APP 4: STEAM ISLAND — GAME LIBRARY & CONTROLLER-READY LAUNCHER (#/examples/steam-island)
 * ============================================================================================ */

typedef struct {
    const char *title;
    const char *dev;
    const char *genre;
    const char *playtime;
    const char *size_str;
    const char *flags;
    bool        def_installed;
    bool        def_favorite;
    bool        deck_verified;
    int32_t     def_proton; /* 0=Native Vulkan, 1=Proton 9.0-4, 2=Proton Experimental, 3=GE-Proton 9-20 */
    float       ach_frac;
    const char *ach_str;
    uint32_t    art_style;
} ex_steam_game_t;

static const ex_steam_game_t k_steam_games[EX_STEAM_GAME_COUNT] = {
    { "Hyperion Drift",     "Northgate Interactive", "Sci-Fi Racer",     "142.4 hrs", "48.2 GB", "PROTON_ENABLE_NVAPI=1 gamemoderun %command%", true,  true,  true,  1, 0.86f, "36 / 42 Achievements", 0u },
    { "Cinder Bastion",     "Stonebreak Forge",      "Tactical RPG",     "88.1 hrs",  "34.6 GB", "VK_ICD_FILENAMES=radv %command%",             true,  true,  true,  0, 0.72f, "29 / 40 Achievements", 1u },
    { "Orbital Salvage",    "Kepler Works",          "Zero-G Sim",       "64.0 hrs",  "22.8 GB", "MANGOHUD=1 %command% --vulkan",               true,  false, true,  0, 0.64f, "16 / 25 Achievements", 2u },
    { "Iron Cathedral",     "Dusk Bell Studio",      "Action Souls",     "119.5 hrs", "61.0 GB", "DXVK_ASYNC=1 gamemoderun %command%",          true,  true,  false, 2, 0.91f, "41 / 45 Achievements", 3u },
    { "Dune Runner 2099",   "Mirage Softworks",      "Open-World",       "23.6 hrs",  "54.4 GB", "VKD3D_CONFIG=dxr %command%",                  false, false, false, 1, 0.30f, "12 / 40 Achievements", 4u },
    { "Trench Signal",      "Pelagic Labs",          "Deep-Sea Mystery", "41.8 hrs",  "18.5 GB", "%command% --hdr --wayland",                   true,  false, true,  0, 0.58f, "14 / 24 Achievements", 5u },
    { "Valkyrie Protocol",  "Mecha Frame Collective","Mech Strategy",    "52.3 hrs",  "39.1 GB", "PROTON_HIDE_NVIDIA_GPU=0 %command%",          true,  true,  true,  3, 0.78f, "28 / 36 Achievements", 6u },
    { "Glass Archipelago",  "Solstice Collective",   "Co-op Survival",   "11.2 hrs",  "14.2 GB", "gamemoderun %command% --fsr3",                false, false, true,  1, 0.22f, "7 / 32 Achievements",  7u },
};

static const char *const k_steam_cat_labels[4]    = { "All", "Installed", "Favorites", "Deck Verified" };
static const char *const k_steam_proton_opts[4]   = { "Native Vulkan", "Proton 9.0-4", "Proton Experimental", "GE-Proton 9-20" };

static void ex_steam_paint_cover(iui_ctx_t *ctx, iui_node_t stage,
                                 iui_node_t v_bg, iui_node_t v_fg, uint32_t style) {
    const iui_theme_t  *th  = iui_ctx_theme(ctx);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    if (!th || !tok) return;

    iui_rgba_t c1 = th->accent, c2 = th->purple;
    switch (style % 8u) {
        case 0u: c1 = th->accent;  c2 = th->purple;  break;
        case 1u: c1 = th->crimson; c2 = th->amber;   break;
        case 2u: c1 = th->green;   c2 = th->accent;  break;
        case 3u: c1 = th->purple;  c2 = th->crimson; break;
        case 4u: c1 = th->amber;   c2 = th->accent;  break;
        case 5u: c1 = th->accent;  c2 = th->green;   break;
        case 6u: c1 = th->crimson; c2 = th->purple;  break;
        default: c1 = th->green;   c2 = th->amber;   break;
    }

    if (iui_node_is_alive(ctx, stage)) {
        iui_style_t st = *iui_node_get_style(ctx, stage);
        st.bg_kind         = (style % 2u == 0u) ? IUI_BG_LINEAR_GRAD : IUI_BG_RADIAL_GRAD;
        st.grad_angle_deg  = 130.0f;
        st.grad_stop_count = 3u;
        st.grad_stops[0]   = (iui_grad_stop_t){ iui_rgba_mix(th->bg_card, c1, th->is_dark ? 0.62f : 0.30f), 0.0f };
        st.grad_stops[1]   = (iui_grad_stop_t){ iui_rgba_mix(th->bg_card, c2, th->is_dark ? 0.42f : 0.18f), 0.55f };
        st.grad_stops[2]   = (iui_grad_stop_t){ iui_rgba_mix(tok->surface_base, th->bg_card, 0.50f), 1.0f };
        iui_node_set_style(ctx, stage, &st);
    }

    if (iui_node_is_alive(ctx, v_bg)) {
        iui_path_t p;
        iui_path_init(&p, iui_alloc_default());
        if (style % 4u == 0u) {
            /* Neon horizon grid */
            iui_path_move_to(&p, 0.0f, 76.0f); iui_path_line_to(&p, 240.0f, 76.0f);
            iui_path_move_to(&p, 0.0f, 94.0f); iui_path_line_to(&p, 240.0f, 94.0f);
            for (int k = 1; k <= 5; k++) {
                float tx = (float)k * 40.0f;
                iui_path_move_to(&p, tx, 76.0f);
                iui_path_line_to(&p, tx + (tx - 120.0f) * 0.55f, 120.0f);
            }
        } else if (style % 4u == 1u) {
            /* Orbital rings */
            iui_path_circle(&p, 165.0f, 52.0f, 44.0f);
            iui_path_circle(&p, 165.0f, 52.0f, 28.0f);
            iui_path_move_to(&p, 20.0f, 96.0f); iui_path_cubic_to(&p, 80.0f, 20.0f, 160.0f, 108.0f, 224.0f, 32.0f);
        } else if (style % 4u == 2u) {
            /* Sonar radar arcs */
            iui_path_circle(&p, 120.0f, 60.0f, 48.0f);
            iui_path_circle(&p, 120.0f, 60.0f, 30.0f);
            iui_path_move_to(&p, 120.0f, 10.0f); iui_path_line_to(&p, 120.0f, 110.0f);
            iui_path_move_to(&p, 40.0f, 60.0f);  iui_path_line_to(&p, 200.0f, 60.0f);
        } else {
            /* Cathedral / mountain ridges */
            iui_path_move_to(&p, 0.0f, 95.0f); iui_path_line_to(&p, 65.0f, 44.0f);
            iui_path_line_to(&p, 115.0f, 76.0f); iui_path_line_to(&p, 175.0f, 32.0f);
            iui_path_line_to(&p, 240.0f, 90.0f);
        }
        iui_node_set_vector(ctx, v_bg, p.cmds, p.count,
                            iui_rgba(0.0f, 0.0f, 0.0f, 0.0f),
                            iui_rgba_a(tok->fg_primary, th->is_dark ? 0.30f : 0.24f), 1.8f);
        iui_node_set_vector_viewbox(ctx, v_bg, 240.0f, 120.0f);
        iui_path_free(&p);
    }

    if (iui_node_is_alive(ctx, v_fg)) {
        iui_path_t p;
        iui_path_init(&p, iui_alloc_default());
        if (style % 4u == 0u) {
            /* Sleek craft chevron + sun */
            iui_path_circle(&p, 120.0f, 52.0f, 22.0f);
            iui_path_move_to(&p, 92.0f, 96.0f); iui_path_line_to(&p, 120.0f, 44.0f);
            iui_path_line_to(&p, 148.0f, 96.0f); iui_path_line_to(&p, 120.0f, 80.0f);
            iui_path_close(&p);
        } else if (style % 4u == 1u) {
            /* Twin bastion spires */
            iui_path_move_to(&p, 56.0f, 102.0f); iui_path_line_to(&p, 78.0f, 28.0f);
            iui_path_line_to(&p, 102.0f, 102.0f); iui_path_close(&p);
            iui_path_move_to(&p, 124.0f, 102.0f); iui_path_line_to(&p, 152.0f, 18.0f);
            iui_path_line_to(&p, 180.0f, 102.0f); iui_path_close(&p);
        } else if (style % 4u == 2u) {
            /* Orbital planet & moon */
            iui_path_circle(&p, 118.0f, 58.0f, 26.0f);
            iui_path_circle(&p, 168.0f, 38.0f, 9.0f);
        } else {
            /* Mecha visor & crest */
            iui_path_move_to(&p, 64.0f, 44.0f); iui_path_line_to(&p, 176.0f, 44.0f);
            iui_path_line_to(&p, 158.0f, 78.0f); iui_path_line_to(&p, 82.0f, 78.0f);
            iui_path_close(&p);
            iui_path_rounded_rect(&p, 98.0f, 22.0f, 44.0f, 12.0f, 4.0f);
        }
        iui_node_set_vector(ctx, v_fg, p.cmds, p.count,
                            iui_rgba_a(c1, th->is_dark ? 0.78f : 0.62f),
                            iui_rgba_a(tok->fg_primary, th->is_dark ? 0.62f : 0.42f), 1.9f);
        iui_node_set_vector_viewbox(ctx, v_fg, 240.0f, 120.0f);
        iui_path_free(&p);
    }
}

static void ex_steam_compute_launch_lbl(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t sel = iui_sig_get_i32(ctx, app->ex_steam_sel_idx);
    int32_t run = iui_sig_get_i32(ctx, app->ex_steam_running_idx);
    (void)iui_sig_get_i32(ctx, app->ex_steam_grid_ver);
    if (sel < 0 || (uint32_t)sel >= EX_STEAM_GAME_COUNT) sel = 0;
    if (run == sel) {
        iui_str_buf_set_cstr(out, "Stop Running Game");
    } else if (app->ex_steam_installed[sel]) {
        iui_str_buf_set_cstr(out, "Launch Game");
    } else {
        iui_str_buf_set_cstr(out, "Install Title");
    }
}

static void ex_steam_open_game(iui_ctx_t *ctx, site_app_t *app, int32_t idx) {
    if (idx < 0 || (uint32_t)idx >= EX_STEAM_GAME_COUNT) return;
    app->ex_steam_syncing_drawer = true;
    IUI_BATCH(ctx) {
        iui_sig_set_i32(ctx, app->ex_steam_sel_idx, idx);
        iui_sig_set_bool(ctx, app->ex_steam_fav_sig, app->ex_steam_favorite[idx]);
        iui_sig_set_i32(ctx, app->ex_steam_proton_sig, app->ex_steam_proton[idx]);
        iui_sig_set_bool(ctx, app->ex_steam_drawer_open, true);
    }
    app->ex_steam_syncing_drawer = false;
}

typedef struct {
    site_app_t *app;
    int32_t     idx;
} ex_steam_pick_ud_t;

static void ex_steam_on_card_click(iui_ev_t *ev, void *ud) {
    ex_steam_pick_ud_t *pu = (ex_steam_pick_ud_t *)ud;
    if (!pu || !pu->app) return;
    ex_steam_open_game(ev->ctx, pu->app, pu->idx);
}

static void ex_steam_on_card_key(iui_ev_t *ev, void *ud) {
    ex_steam_pick_ud_t *pu = (ex_steam_pick_ud_t *)ud;
    if (!pu || !pu->app) return;
    if (ev->key == IUI_KEY_ENTER || ev->key == IUI_KEY_SPACE) {
        ex_steam_open_game(ev->ctx, pu->app, pu->idx);
        ev->prevent_default = true;
    }
}

static void ex_steam_on_launch_btn(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t sel = iui_sig_get_i32(ev->ctx, app->ex_steam_sel_idx);
    if (sel < 0 || (uint32_t)sel >= EX_STEAM_GAME_COUNT) sel = 0;
    int32_t run = iui_sig_get_i32(ev->ctx, app->ex_steam_running_idx);

    char msg[128];
    if (!app->ex_steam_installed[sel]) {
        app->ex_steam_installed[sel] = true;
        snprintf(msg, sizeof(msg), "Installed %s (%s) — ready to launch",
                 k_steam_games[sel].title, k_steam_games[sel].size_str);
        iui_sig_set_str(ev->ctx, app->ex_steam_status_txt, msg);
        iui_sig_set_i32(ev->ctx, app->ex_steam_grid_ver, iui_sig_get_i32(ev->ctx, app->ex_steam_grid_ver) + 1);
        if (app->toasts) iui_toast_push(app->toasts, msg, IUI_TONE_SUCCESS, 1800u);
    } else if (run == sel) {
        iui_sig_set_i32(ev->ctx, app->ex_steam_running_idx, -1);
        snprintf(msg, sizeof(msg), "Closed %s cleanly — cloud saves synced", k_steam_games[sel].title);
        iui_sig_set_str(ev->ctx, app->ex_steam_status_txt, msg);
        iui_sig_set_i32(ev->ctx, app->ex_steam_grid_ver, iui_sig_get_i32(ev->ctx, app->ex_steam_grid_ver) + 1);
        if (app->toasts) iui_toast_push(app->toasts, msg, IUI_TONE_DEFAULT, 1600u);
    } else {
        int32_t pr = app->ex_steam_proton[sel];
        if (pr < 0 || pr > 3) pr = 0;
        iui_sig_set_i32(ev->ctx, app->ex_steam_running_idx, sel);
        snprintf(msg, sizeof(msg), "Launched %s via %s", k_steam_games[sel].title, k_steam_proton_opts[pr]);
        iui_sig_set_str(ev->ctx, app->ex_steam_status_txt, msg);
        iui_sig_set_i32(ev->ctx, app->ex_steam_grid_ver, iui_sig_get_i32(ev->ctx, app->ex_steam_grid_ver) + 1);
        if (app->toasts) iui_toast_push(app->toasts, msg, IUI_TONE_ACCENT, 1800u);
    }
}

static void ex_steam_on_close_drawer(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_sig_set_bool(ev->ctx, app->ex_steam_drawer_open, false);
}

static void ex_steam_drawer_write_effect(iui_ctx_t *ctx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    bool    fav = iui_sig_get_bool(ctx, app->ex_steam_fav_sig);
    int32_t pr  = iui_sig_get_i32(ctx, app->ex_steam_proton_sig);
    if (app->ex_steam_syncing_drawer) return;
    IUI_UNTRACK(ctx) {
        int32_t sel = iui_sig_get_i32(ctx, app->ex_steam_sel_idx);
        if (sel < 0 || (uint32_t)sel >= EX_STEAM_GAME_COUNT) sel = 0;
        if (app->ex_steam_favorite[sel] != fav || app->ex_steam_proton[sel] != pr) {
            app->ex_steam_favorite[sel] = fav;
            app->ex_steam_proton[sel]   = pr;
            iui_sig_set_i32(ctx, app->ex_steam_grid_ver, iui_sig_get_i32(ctx, app->ex_steam_grid_ver) + 1);
        }
    }
}

static void ex_steam_mount_grid(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t cat = iui_sig_get_i32(ctx, app->ex_steam_cat);
    const char *q = iui_sig_get_str(ctx, app->ex_steam_search_str);
    int32_t run = iui_sig_get_i32(ctx, app->ex_steam_running_idx);
    (void)iui_sig_get_i32(ctx, app->ex_steam_grid_ver);

    float win_w = 1280.0f, win_h = 800.0f;
    iui_win_size(ctx, app->win, &win_w, &win_h);
    bool compact = (iui_breakpoint(iui_ctx_tokens(ctx), win_w) <= IUI_BP_SM);

    IUI_MOUNT(ctx, parent) {
        uint32_t shown = 0u;
        IUI_GRID(&(iui_grid_t){
            .cols = compact ? "1fr" : "repeat(auto-fit, minmax(13.5rem, 1fr))",
            .gap  = iui_rem(0.80f),
        }) {
            for (uint32_t i = 0u; i < EX_STEAM_GAME_COUNT; i++) {
                const ex_steam_game_t *gm = &k_steam_games[i];
                if (cat == 1 && !app->ex_steam_installed[i]) continue;
                if (cat == 2 && !app->ex_steam_favorite[i])  continue;
                if (cat == 3 && !gm->deck_verified)          continue;
                if (q && q[0] &&
                    !site_str_icontains(gm->title, q) &&
                    !site_str_icontains(gm->genre, q) &&
                    !site_str_icontains(gm->dev, q)) {
                    continue;
                }
                shown++;
                ex_steam_pick_ud_t *pu = (ex_steam_pick_ud_t *)iui_scope_alloc(ctx, sizeof(ex_steam_pick_ud_t));
                if (!pu) continue;
                pu->app = app;
                pu->idx = (int32_t)i;

                bool is_run = ((int32_t)i == run);
                bool inst   = app->ex_steam_installed[i];
                char a11y[96];
                snprintf(a11y, sizeof(a11y), "Open %s game details", gm->title);

                iui_node_t card = iui_build_box(ctx, &(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.50f),
                                .pad = iui_pad_rem(0.65f), .w = iui_pct(100.0f),
                                .cursor = IUI_CURSOR_POINTER },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_CARD,
                                .border_tok = is_run ? IUI_TOK_ACCENT : IUI_TOK_BORDER_STRONG,
                                .border_w = is_run ? 2.0f : 1.0f, .radius_rem = 0.65f, .elev = IUI_ELEV_1 },
                    .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = a11y,
                });
                IUI_INTO(card) {
                    /* Bespoke 2D Vector Cover Artwork */
                    iui_node_t art = iui_build_box(ctx, &(iui_box_t){
                        .layout = { .w = iui_pct(100.0f), .h = iui_rem(6.4f), .clip_overflow = true },
                        .style  = { .border_tok = IUI_TOK_BORDER_SUBTLE, .border_w = 1.0f, .radius_rem = 0.45f },
                    });
                    iui_layout_in_t vli = iui_layout_in_default();
                    vli.pos = IUI_POS_ABSOLUTE; vli.inset_x = iui_px(0.0f); vli.inset_y = iui_px(0.0f);
                    vli.width = iui_pct(100.0f); vli.height = iui_pct(100.0f);

                    iui_node_t vb = iui_node_create(ctx, IUI_NODE_VECTOR);
                    iui_node_append(ctx, art, vb); iui_node_set_layout(ctx, vb, &vli);
                    iui_node_set_pointer_events(ctx, vb, IUI_PE_NONE);

                    iui_node_t vf = iui_node_create(ctx, IUI_NODE_VECTOR);
                    iui_node_append(ctx, art, vf); iui_node_set_layout(ctx, vf, &vli);
                    iui_node_set_pointer_events(ctx, vf, IUI_PE_NONE);

                    ex_bind_art_theme(ctx, art, vb, vf, gm->art_style, true);

                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.12f), .w = iui_pct(100.0f) }) {
                        IUI_TEXT(gm->title, &(iui_text_t){
                            .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .overflow = IUI_TEXT_ELLIPSIS,
                        });
                        IUI_TEXT(gm->genre, &(iui_text_t){
                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .overflow = IUI_TEXT_ELLIPSIS,
                        });
                    }

                    IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                          .gap = iui_rem(0.35f), .wrap = true, .w = iui_pct(100.0f) }) {
                        IUI_TEXT(gm->playtime, &(iui_text_t){
                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .monospace = true,
                        });
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.25f), .align_y = IUI_CENTER }) {
                            if (gm->deck_verified) {
                                IUI_BADGE(&(iui_badge_t){ .text = "Deck", .tone = IUI_TONE_ACCENT });
                            }
                            IUI_BADGE(&(iui_badge_t){
                                .text = is_run ? "Running" : (inst ? "Installed" : "Cloud"),
                                .tone = is_run ? IUI_TONE_ACCENT : (inst ? IUI_TONE_SUCCESS : IUI_TONE_MUTED),
                            });
                        }
                    }
                }
                iui_a11y_set_states(ctx, card, IUI_A11Y_STATE_FOCUSABLE, true);
                iui_node_on(ctx, card, IUI_EV_CLICK,    false, ex_steam_on_card_click, pu);
                iui_node_on(ctx, card, IUI_EV_KEY_DOWN, false, ex_steam_on_card_key,   pu);
            }
        }
        if (shown == 0u) {
            IUI_TEXT("No games match this filter.", &(iui_text_t){
                .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
            });
        }
    }
}

static void ex_steam_grid_effect(iui_ctx_t *ctx, void *ud) {
    ex_slot_rt_t *rt = (ex_slot_rt_t *)ud;
    if (!rt || !rt->app || !iui_node_is_alive(ctx, rt->host)) return;
    (void)iui_sig_get_i32(ctx, rt->app->ex_steam_cat);
    (void)iui_sig_get_str(ctx, rt->app->ex_steam_search_str);
    (void)iui_sig_get_i32(ctx, rt->app->ex_steam_grid_ver);
    (void)iui_sig_get_i32(ctx, rt->app->ex_steam_running_idx);
    IUI_UNTRACK(ctx) {
        if (!iui_scope_is_null(rt->child_scope)) {
            iui_scope_dispose(ctx, rt->child_scope);
            rt->child_scope = IUI_SCOPE_NULL;
        }
        rt->child_scope = iui_scope_create(ctx, rt->parent_scope);
        iui_scope_push(ctx, rt->child_scope);
        ex_steam_mount_grid(ctx, rt->host, rt->app);
        iui_scope_pop(ctx);
    }
}

static void ex_steam_mount_drawer_body(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t sel = iui_sig_get_i32(ctx, app->ex_steam_sel_idx);
    if (sel < 0 || (uint32_t)sel >= EX_STEAM_GAME_COUNT) sel = 0;
    const ex_steam_game_t *gm = &k_steam_games[sel];
    iui_sig_t ach_sig = iui_sig_f32(ctx, gm->ach_frac);

    IUI_MOUNT(ctx, parent) {
        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.55f), .w = iui_pct(100.0f) }) {
            /* Drawer Cover Banner */
            iui_node_t art = iui_build_box(ctx, &(iui_box_t){
                .layout = { .w = iui_pct(100.0f), .h = iui_rem(5.6f), .clip_overflow = true },
                .style  = { .border_tok = IUI_TOK_BORDER_STRONG, .border_w = 1.0f, .radius_rem = 0.55f },
            });
            iui_layout_in_t vli = iui_layout_in_default();
            vli.pos = IUI_POS_ABSOLUTE; vli.inset_x = iui_px(0.0f); vli.inset_y = iui_px(0.0f);
            vli.width = iui_pct(100.0f); vli.height = iui_pct(100.0f);
            iui_node_t vb = iui_node_create(ctx, IUI_NODE_VECTOR);
            iui_node_append(ctx, art, vb); iui_node_set_layout(ctx, vb, &vli);
            iui_node_set_pointer_events(ctx, vb, IUI_PE_NONE);
            iui_node_t vf = iui_node_create(ctx, IUI_NODE_VECTOR);
            iui_node_append(ctx, art, vf); iui_node_set_layout(ctx, vf, &vli);
            iui_node_set_pointer_events(ctx, vf, IUI_PE_NONE);
            ex_bind_art_theme(ctx, art, vb, vf, gm->art_style, true);

            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.10f), .w = iui_pct(100.0f) }) {
                IUI_TEXT(gm->title, &(iui_text_t){ .role = IUI_TYPE_H2, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true });
                IUI_TEXT(gm->dev, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
            }

            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .wrap = true }) {
                IUI_BUTTON(&(iui_btn_t){
                    .label_sig = app->ex_steam_launch_lbl, .a11y_label = "Launch or install selected game",
                    .icon = IUI_ICON_PLAY, .variant = IUI_BTN_SOLID,
                    .on_click = ex_steam_on_launch_btn, .ud = app,
                });
                IUI_BUTTON(&(iui_btn_t){
                    .label = "Close", .a11y_label = "Close game launch drawer",
                    .variant = IUI_BTN_SURFACE, .on_click = ex_steam_on_close_drawer, .ud = app,
                });
            }

            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.18f), .w = iui_pct(100.0f) }) {
                IUI_KV_ROW(&(iui_kv_row_t){ .key = "Playtime",   .value = gm->playtime });
                IUI_KV_ROW(&(iui_kv_row_t){ .key = "Disk Size",  .value = gm->size_str });
                IUI_KV_ROW(&(iui_kv_row_t){ .key = "Steam Deck", .value = gm->deck_verified ? "Verified" : "Playable",
                                            .tone = gm->deck_verified ? IUI_TONE_SUCCESS : IUI_TONE_WARNING });
            }

            IUI_PROGRESS_BAR(&(iui_progress_t){
                .label = gm->ach_str, .value = ach_sig, .tone = IUI_TONE_ACCENT, .w = iui_pct(100.0f),
            });

            IUI_TOGGLE_SWITCH(&(iui_switch_t){
                .label    = "Favorite Title",
                .sublabel = "Pin to the Favorites collection",
                .checked  = app->ex_steam_fav_sig,
            });

            IUI_SELECT(&(iui_select_t){
                .label = "Proton / Vulkan Runtime", .options = k_steam_proton_opts,
                .count = 4u, .selected = app->ex_steam_proton_sig, .w = iui_pct(100.0f),
            });

            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.25f), .w = iui_pct(100.0f) }) {
                IUI_CHECKBOX(&(iui_checkbox_t){
                    .label = "MangoHud Frametime Overlay", .checked = app->ex_steam_mangohud,
                });
                IUI_CHECKBOX(&(iui_checkbox_t){
                    .label = "GameMode CPU Governor", .checked = app->ex_steam_gamemode,
                });
            }

            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.20f), .w = iui_pct(100.0f) }) {
                IUI_TEXT("Launch Flags", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY });
                IUI_BOX(&(iui_box_t){
                    .layout = { .pad = iui_pad_xy_rem(0.60f, 0.40f), .w = iui_pct(100.0f) },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.40f },
                }) {
                    IUI_TEXT(gm->flags, &(iui_text_t){
                        .role = IUI_TYPE_CODE, .fg_tok = IUI_TOK_ACCENT_FG, .monospace = true, .wrap = true, .selectable = true,
                    });
                }
            }
        }
    }
}

static void ex_mount_steam_island(iui_ctx_t *ctx, iui_node_t parent, site_app_t *app, bool compact, bool narrow) {
    (void)narrow;
    IUI_MOUNT(ctx, parent) {
        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.95f), .w = iui_pct(100.0f) }) {
            /* Header */
            IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                  .gap = iui_rem(0.60f), .wrap = true, .w = iui_pct(100.0f) }) {
                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.15f) }) {
                    iui_node_t h1 = IUI_TEXT("Steam Island  -  Game Library", &(iui_text_t){
                        .role = compact ? IUI_TYPE_H2 : IUI_TYPE_H1,
                        .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                    });
                    iui_a11y_set_role(ctx, h1, IUI_A11Y_ROLE_HEADING);
                    iui_a11y_set_heading_level(ctx, h1, 1u);
                    IUI_TEXT_BIND(app->ex_steam_status_txt, &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true, .fixed_box = true,
                    });
                }
                IUI_BADGE(&(iui_badge_t){ .text = "8 Titles  -  Controller Ready", .tone = IUI_TONE_ACCENT });
            }

            /* Search & Category Chips Toolbar */
            IUI_CARD(&(iui_card_t){ .elev = IUI_ELEV_1, .gap = iui_rem(0.65f) }) {
                IUI_GRID(&(iui_grid_t){
                    .cols = compact ? "1fr" : "1fr 16rem",
                    .gap  = iui_rem(0.65f),
                }) {
                    IUI_CHIP_FLOW(&(iui_chip_flow_t){
                        .labels = k_steam_cat_labels, .count = 4u,
                        .active_sig = app->ex_steam_cat,
                    });
                    IUI_TEXTFIELD(&(iui_textfield_t){
                        .doc         = app->ex_steam_search_doc,
                        .value_sig   = app->ex_steam_search_str,
                        .placeholder = "Search library...",
                        .a11y_label  = "Search Steam Island game library",
                        .w           = iui_pct(100.0f),
                    });
                }
            }

            /* Responsive Multi-Column Game Cover Card Grid */
            iui_node_t g_host = iui_build_col(ctx, &(iui_col_t){ .w = iui_pct(100.0f) });
            ex_slot_rt_t *grt = (ex_slot_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(ex_slot_rt_t));
            if (grt) {
                grt->app          = app;
                grt->host         = g_host;
                grt->parent_scope = iui_scope_current(ctx);
                (void)iui_effect_create(ctx, ex_steam_grid_effect, grt);
            }

            /* Slide-In Launch Detail Drawer (Esc closes & restores focus) */
            IUI_DRAWER(&(iui_drawer_t){
                .title = "Launch Details",
                .open  = app->ex_steam_drawer_open,
                .width = compact ? iui_rem(18.0f) : iui_rem(22.5f),
            }) {
                iui_node_t drw_body = iui_builder_parent(ctx);
                iui_layout_in_t dbli = *iui_node_get_layout(ctx, drw_body);
                dbli.height   = iui_grow(1.0f);
                dbli.flex_grow = 1.0f;
                dbli.scroll_y = true;
                dbli.clip_overflow = true;
                dbli.auto_gutter = true;
                iui_node_set_layout(ctx, drw_body, &dbli);
                IUI_REACTIVE_SLOT(app->ex_steam_sel_idx, ex_steam_mount_drawer_body, app);
            }
        }
    }

    (void)iui_effect_create(ctx, ex_steam_drawer_write_effect, app);
}

/* ============================================================================================
 * EXAMPLES SHELL: LEFT SWITCHER SIDEBAR + RESPONSIVE DRAWER + ROUTED CONTENT
 * ============================================================================================ */

typedef struct {
    site_app_t *app;
    uint32_t    ex_idx;
} ex_nav_ud_t;

static ex_nav_ud_t g_ex_nav_uds[SITE_EX_COUNT];

static void ex_on_select_app(iui_ev_t *ev, void *ud) {
    ex_nav_ud_t *nu = (ex_nav_ud_t *)ud;
    if (!nu || !nu->app) return;
    site_navigate_example(nu->app, (int32_t)nu->ex_idx);
    float win_w = 1280.0f, win_h = 800.0f;
    iui_win_size(ev->ctx, nu->app->win, &win_w, &win_h);
    if (iui_breakpoint(iui_ctx_tokens(ev->ctx), win_w) <= IUI_BP_MD) {
        iui_sig_set_bool(ev->ctx, nu->app->ex_sidebar_sig, false);
    }
}

static void ex_on_toggle_sidebar(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    bool cur = iui_sig_get_bool(ev->ctx, app->ex_sidebar_sig);
    iui_sig_set_bool(ev->ctx, app->ex_sidebar_sig, !cur);
}

static void ex_sidebar_list_sync(iui_ctx_t *ctx, void *ud) {
    ex_slot_rt_t *rt = (ex_slot_rt_t *)ud;
    if (!rt || !rt->app || !iui_node_is_alive(ctx, rt->host)) return;
    int32_t active = iui_sig_get_i32(ctx, rt->app->ex_idx_sig);
    IUI_UNTRACK(ctx) {
        if (!iui_scope_is_null(rt->child_scope)) {
            iui_scope_dispose(ctx, rt->child_scope);
            rt->child_scope = IUI_SCOPE_NULL;
        }
        rt->child_scope = iui_scope_create(ctx, rt->parent_scope);
        iui_scope_push(ctx, rt->child_scope);
        IUI_MOUNT(ctx, rt->host) {
            for (uint32_t i = 0u; i < SITE_EX_COUNT; i++) {
                const site_ex_page_t *ep = &k_site_ex_pages[i];
                bool sel = ((int32_t)i == active);
                g_ex_nav_uds[i].app    = rt->app;
                g_ex_nav_uds[i].ex_idx = i;

                char a11y[96];
                snprintf(a11y, sizeof(a11y), "Switch to %s example app", ep->title);

                iui_node_t row = iui_build_box(ctx, &(iui_box_t){
                    .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER,
                                .gap = iui_rem(0.55f), .pad = iui_pad_xy_rem(0.65f, 0.50f),
                                .w = iui_pct(100.0f), .min_h = iui_rem(3.1f),
                                .cursor = IUI_CURSOR_POINTER },
                    .style  = { .bg_tok = sel ? IUI_TOK_SURFACE_TINTED : IUI_TOK_NONE,
                                .border_tok = sel ? IUI_TOK_BORDER_STRONG : IUI_TOK_NONE,
                                .border_w = sel ? 1.0f : 0.0f, .radius_rem = 0.50f },
                    .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = a11y,
                });
                IUI_INTO(row) {
                    IUI_BOX(&(iui_box_t){
                        .layout = { .w = iui_rem(1.9f), .h = iui_rem(1.9f), .no_shrink = true,
                                    .align_x = IUI_CENTER, .align_y = IUI_CENTER },
                        .style  = { .bg_tok = sel ? IUI_TOK_ACCENT : IUI_TOK_SURFACE_ELEVATED,
                                    .border_tok = sel ? IUI_TOK_ACCENT : IUI_TOK_BORDER_SUBTLE,
                                    .border_w = 1.0f, .radius_rem = 0.42f },
                    }) {
                        IUI_ICON(ep->icon, &(iui_icon_spec_t){
                            .size_rem = 0.95f,
                            .fg_tok = sel ? IUI_TOK_ACCENT_ON : IUI_TOK_FG_PRIMARY,
                        });
                    }
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.06f), .w = iui_grow(1.0f) }) {
                        IUI_TEXT(ep->title, &(iui_text_t){
                            .role = IUI_TYPE_SMALL,
                            .fg_tok = sel ? IUI_TOK_ACCENT_FG : IUI_TOK_FG_PRIMARY,
                            .overflow = IUI_TEXT_ELLIPSIS,
                        });
                        IUI_TEXT(ep->category, &(iui_text_t){
                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY,
                            .overflow = IUI_TEXT_ELLIPSIS,
                        });
                    }
                }
                iui_a11y_set_states(ctx, row, IUI_A11Y_STATE_FOCUSABLE, true);
                iui_a11y_set_states(ctx, row, IUI_A11Y_STATE_SELECTED, sel);
                iui_node_on(ctx, row, IUI_EV_CLICK, false, ex_on_select_app, &g_ex_nav_uds[i]);
            }
        }
        iui_scope_pop(ctx);
    }
}

static void ex_mount_sidebar(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    float win_w = 1280.0f, win_h = 800.0f;
    iui_win_size(ctx, app->win, &win_w, &win_h);
    bool narrow = (iui_breakpoint(iui_ctx_tokens(ctx), win_w) <= IUI_BP_MD);

    IUI_MOUNT(ctx, parent) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL,
                        .w = narrow ? iui_pct(100.0f) : iui_rem(16.0f),
                        .h = narrow ? iui_auto() : iui_pct(100.0f),
                        .pad = iui_pad_xy_rem(0.70f, 0.85f), .gap = iui_rem(0.45f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE, .border_w = 1.0f },
            .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Real App Examples Navigation",
        }) {
            IUI_TEXT("BUILT WITH IGNITE UI", &(iui_text_t){
                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY,
            });
            IUI_TEXT("5 real desktop slices running identically on Native Linux and WebAssembly.", &(iui_text_t){
                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
            });
            IUI_SCROLL(&(iui_scroll_t){
                .scroll_y = true, .fill = !narrow, .w = iui_pct(100.0f),
                .h = narrow ? iui_rem(12.0f) : iui_auto(),
                .pad = iui_pad_trbl_rem(0.20f, 0.80f, 0.25f, 0.0f),
            }) {
                iui_node_t list_col = iui_build_col(ctx, &(iui_col_t){ .gap = iui_rem(0.25f), .w = iui_pct(100.0f) });
                ex_slot_rt_t *rt = (ex_slot_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(ex_slot_rt_t));
                if (rt) {
                    rt->app          = app;
                    rt->host         = list_col;
                    rt->parent_scope = iui_scope_current(ctx);
                    (void)iui_effect_create(ctx, ex_sidebar_list_sync, rt);
                }
            }
        }
    }
}

static void ex_mount_page_content(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t idx = iui_sig_get_i32(ctx, app->ex_idx_sig);
    if (idx < 0 || (uint32_t)idx >= SITE_EX_COUNT) idx = 0;

    float win_w = 1280.0f, win_h = 800.0f;
    iui_win_size(ctx, app->win, &win_w, &win_h);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    iui_bp_t bp = iui_breakpoint(tok, win_w);
    bool compact = (bp <= IUI_BP_SM);
    bool narrow  = (bp <= IUI_BP_MD);
    /* Account for the 16rem left switcher sidebar when calculating inner app layout regimes */
    float inner_w = narrow ? win_w : (win_w - iui_rem_px(tok, 16.0f));
    bool app_compact = compact || (inner_w < iui_rem_px(tok, 30.0f));
    bool app_narrow  = narrow  || (inner_w < iui_rem_px(tok, 46.0f));

    IUI_MOUNT(ctx, parent) {
        IUI_SCROLL(&(iui_scroll_t){
            .scroll_y = true, .fill = true,
            .pad = compact ? iui_pad_trbl_rem(0.65f, 0.95f, 1.5f, 0.50f)
                           : iui_pad_trbl_rem(1.15f, 1.25f, 2.2f, 1.15f),
        }) {
            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.95f), .align_x = IUI_CENTER, .w = iui_pct(100.0f) }) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.90f),
                                .w = iui_pct(100.0f), .max_w = iui_rem(72.0f) },
                }) {
                    /* Compact Sidebar Switcher Bar on < 48rem viewports */
                    if (narrow) {
                        IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                              .gap = iui_rem(0.50f), .wrap = true, .w = iui_pct(100.0f) }) {
                            IUI_BUTTON(&(iui_btn_t){
                                .label = "Apps Menu", .a11y_label = "Toggle example apps switcher sidebar",
                                .icon = IUI_ICON_MENU, .variant = IUI_BTN_SURFACE,
                                .on_click = ex_on_toggle_sidebar, .ud = app,
                            });
                            IUI_TEXT("5 Real Desktop Apps", &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY,
                            });
                        }
                    }

                    iui_node_t app_host = iui_build_col(ctx, &(iui_col_t){ .w = iui_pct(100.0f) });
                    switch (idx) {
                        case 0:  ex_mount_swampbox(ctx,     app_host, app, app_compact, app_narrow); break;
                        case 1:  ex_mount_multicast(ctx,    app_host, app, app_compact, app_narrow); break;
                        case 2:  ex_mount_sysmon(ctx,       app_host, app, app_compact, app_narrow); break;
                        case 3:  ex_mount_notes(ctx,        app_host, app, app_compact, app_narrow); break;
                        case 4:  ex_mount_steam_island(ctx, app_host, app, app_compact, app_narrow); break;
                        default: ex_mount_swampbox(ctx,     app_host, app, app_compact, app_narrow); break;
                    }
                }
            }
        }
    }
}

typedef struct {
    site_app_t *app;
    iui_node_t  outer;
    iui_node_t  sb_host;
    bool        was_narrow;
} ex_resize_rt_t;

static void ex_resize_effect(iui_ctx_t *ctx, void *ud) {
    ex_resize_rt_t *rt = (ex_resize_rt_t *)ud;
    if (!rt || !rt->app) return;
    (void)iui_sig_get_i32(ctx, iui_win_size_signal(ctx, rt->app->win));
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    float win_w = 1280.0f, win_h = 800.0f;
    iui_win_size(ctx, rt->app->win, &win_w, &win_h);
    bool narrow = (iui_breakpoint(iui_ctx_tokens(ctx), win_w) <= IUI_BP_MD);
    if (narrow == rt->was_narrow) return;
    rt->was_narrow = narrow;
    IUI_UNTRACK(ctx) {
        if (iui_node_is_alive(ctx, rt->outer)) {
            iui_layout_in_t oli = *iui_node_get_layout(ctx, rt->outer);
            oli.dir = narrow ? IUI_DIR_COL : IUI_DIR_ROW;
            iui_node_set_layout(ctx, rt->outer, &oli);
        }
        if (iui_node_is_alive(ctx, rt->sb_host)) {
            iui_layout_in_t sli = *iui_node_get_layout(ctx, rt->sb_host);
            sli.height = narrow ? iui_auto() : iui_pct(100.0f);
            iui_node_set_layout(ctx, rt->sb_host, &sli);
        }
        if (narrow) {
            iui_sig_set_bool(ctx, rt->app->ex_sidebar_sig, false);
        }
    }
}

static void examples_mount_section(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    float win_w = 1280.0f, win_h = 800.0f;
    iui_win_size(ctx, app->win, &win_w, &win_h);
    bool narrow = (iui_breakpoint(iui_ctx_tokens(ctx), win_w) <= IUI_BP_MD);
    if (narrow) iui_sig_set_bool(ctx, app->ex_sidebar_sig, false);

    iui_node_t outer = IUI_NODE_NULL;
    iui_node_t sb_host = IUI_NODE_NULL;
    IUI_MOUNT(ctx, parent) {
        outer = iui_build_box(ctx, &(iui_box_t){
            .layout = { .dir = narrow ? IUI_DIR_COL : IUI_DIR_ROW, .fill = true,
                        .w = iui_pct(100.0f), .h = iui_pct(100.0f) },
        });
        IUI_INTO(outer) {
            sb_host = IUI_SHOW(app->ex_sidebar_sig, ex_mount_sidebar, NULL, app);
            if (!narrow && !iui_node_is_null(sb_host)) {
                iui_layout_in_t sli = *iui_node_get_layout(ctx, sb_host);
                sli.height = iui_pct(100.0f);
                iui_node_set_layout(ctx, sb_host, &sli);
            }
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .fill = true, .w = iui_grow(1.0f), .h = iui_grow(1.0f) },
            }) {
                IUI_SWITCH(app->ex_idx_sig) {
                    for (int32_t e = 0; e < (int32_t)SITE_EX_COUNT; e++) {
                        IUI_MATCH(e, ex_mount_page_content, app);
                    }
                    IUI_MATCH_DEFAULT(ex_mount_page_content, app);
                }
            }
        }
    }
    ex_resize_rt_t *rrt = (ex_resize_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(ex_resize_rt_t));
    if (rrt) {
        rrt->app        = app;
        rrt->outer      = outer;
        rrt->sb_host    = sb_host;
        rrt->was_narrow = narrow;
        (void)iui_effect_create(ctx, ex_resize_effect, rrt);
    }
}

/* ==================== State Initialization (Called Once From site_app_mount_into) ==================== */

static void ex_init_state(iui_ctx_t *ctx, site_app_t *app) {
    /* 0. Swampbox */
    app->ex_swamp_track      = iui_sig_i32(ctx, 0);
    app->ex_swamp_playing    = iui_sig_bool(ctx, false); /* Paused on mount -> 0% idle CPU */
    app->ex_swamp_pos_sec    = iui_sig_f32(ctx, 74.0f);
    app->ex_swamp_vol        = iui_sig_f32(ctx, 0.78f);
    app->ex_swamp_shuffle    = iui_sig_bool(ctx, false);
    app->ex_swamp_repeat     = iui_sig_bool(ctx, false);
    app->ex_swamp_eq_bass    = iui_sig_f32(ctx, 2.5f);
    app->ex_swamp_eq_mid     = iui_sig_f32(ctx, 0.0f);
    app->ex_swamp_eq_treble  = iui_sig_f32(ctx, 2.0f);
    app->ex_swamp_search_doc = iui_doc_create(ctx, "");
    app->ex_swamp_search_sig = iui_sig_str(ctx, "");
    app->ex_swamp_paint_ops  = iui_sig_i32(ctx, 0);
    app->ex_swamp_title_txt  = iui_memo_str(ctx, ex_swamp_compute_title, app);
    app->ex_swamp_artist_txt = iui_memo_str(ctx, ex_swamp_compute_artist, app);
    app->ex_swamp_codec_txt  = iui_memo_str(ctx, ex_swamp_compute_codec, app);
    app->ex_swamp_time_txt   = iui_memo_str(ctx, ex_swamp_compute_time, app);
    app->ex_swamp_play_lbl   = iui_memo_str(ctx, ex_swamp_compute_play_lbl, app);
    app->ex_swamp_status_txt = iui_memo_str(ctx, ex_swamp_compute_status, app);
    app->ex_swamp_timer      = IUI_TIMER_NULL;

    /* 1. Multicast */
    for (uint32_t i = 0u; i < EX_MC_NODE_COUNT; i++) {
        app->ex_mc_bitrate[i] = k_mc_nodes[i].def_bitrate;
        app->ex_mc_preset[i]  = k_mc_nodes[i].def_preset;
        app->ex_mc_enabled[i] = k_mc_nodes[i].def_enabled;
        app->ex_mc_dropped[i] = 0;
        app->ex_mc_rtt[i]     = k_mc_nodes[i].def_rtt;
        for (uint32_t k = 0u; k < EX_MC_HIST_LEN; k++) {
            float v = k_mc_nodes[i].def_enabled
                ? iui_clampf(k_mc_nodes[i].def_bitrate + 0.45f * sinf((float)k * 0.55f + (float)i), 0.5f, 32.0f)
                : 0.0f;
            app->ex_mc_hist[i][k] = v;
        }
        char nrate[32];
        snprintf(nrate, sizeof(nrate), "%s  %.1f Mbps",
                 app->ex_mc_enabled[i] ? "ON" : "MUTED", (double)app->ex_mc_bitrate[i]);
        app->ex_mc_node_rate[i] = iui_sig_str(ctx, nrate);
    }
    memcpy(app->ex_mc_active_hist, app->ex_mc_hist[1], sizeof(app->ex_mc_active_hist));
    app->ex_mc_selected    = iui_sig_i32(ctx, 1);
    app->ex_mc_live        = iui_sig_bool(ctx, false); /* Standby on mount -> 0% idle CPU */
    app->ex_mc_bitrate_sig = iui_sig_f32(ctx, app->ex_mc_bitrate[1]);
    app->ex_mc_preset_sig  = iui_sig_i32(ctx, app->ex_mc_preset[1]);
    app->ex_mc_enabled_sig = iui_sig_bool(ctx, app->ex_mc_enabled[1]);
    app->ex_mc_ver         = iui_sig_i32(ctx, 1);
    app->ex_mc_live_lbl    = iui_memo_str(ctx, ex_mc_compute_live_lbl, app);
    app->ex_mc_live_badge  = iui_memo_str(ctx, ex_mc_compute_live_badge, app);
    app->ex_mc_live_tone   = iui_memo_i32(ctx, ex_mc_compute_live_tone, app);
    app->ex_mc_global_txt  = iui_sig_str(ctx, "Standby (0% idle CPU)");
    app->ex_mc_insp_title  = iui_sig_str(ctx, k_mc_nodes[1].name);
    app->ex_mc_insp_sub    = iui_sig_str(ctx, "Transcoder  -  AV1 + H.264");
    app->ex_mc_insp_badge  = iui_sig_str(ctx, "ARMED");
    app->ex_mc_insp_tone   = iui_sig_i32(ctx, (int32_t)IUI_TONE_ACCENT);
    app->ex_mc_insp_drop   = iui_sig_str(ctx, "0 (0.00%)");
    app->ex_mc_insp_rtt    = iui_sig_str(ctx, "3.8 ms");
    app->ex_mc_insp_route  = iui_sig_str(ctx, k_mc_nodes[1].endpoint);
    app->ex_mc_timer       = IUI_TIMER_NULL;
    ex_mc_refresh_inspector_strings(ctx, app);

    /* 2. System Monitor */
    memcpy(app->ex_sys_procs, k_sys_seed_procs, sizeof(k_sys_seed_procs));
    app->ex_sys_selected_pid = k_sys_seed_procs[3].pid;
    app->ex_sys_live         = iui_sig_bool(ctx, false); /* Paused on mount -> 0% idle CPU */
    app->ex_sys_live_lbl     = iui_memo_str(ctx, ex_sys_compute_live_lbl, app);
    app->ex_sys_cpu_frac     = iui_sig_f32(ctx, 0.36f);
    app->ex_sys_mem_frac     = iui_sig_f32(ctx, 0.44f);
    app->ex_sys_swap_frac    = iui_sig_f32(ctx, 0.10f);
    for (uint32_t c = 0u; c < EX_SYS_CORE_COUNT; c++) {
        app->ex_sys_core_frac[c] = iui_sig_f32(ctx, 0.25f);
    }
    app->ex_sys_cpu_lbl     = iui_sig_str(ctx, "Aggregate CPU");
    app->ex_sys_mem_lbl     = iui_sig_str(ctx, "RAM");
    app->ex_sys_swap_lbl    = iui_sig_str(ctx, "Swap");
    app->ex_sys_load_lbl    = iui_sig_str(ctx, "Load");
    app->ex_sys_spark_ver   = iui_sig_i32(ctx, 1);
    app->ex_sys_sort_mode   = iui_sig_i32(ctx, 0);
    app->ex_sys_table_ver   = iui_sig_i32(ctx, 1);
    app->ex_sys_sel_row     = iui_sig_i32(ctx, 0);
    app->ex_sys_proc_detail = iui_sig_str(ctx, "");
    app->ex_sys_filter_doc  = iui_doc_create(ctx, "");
    app->ex_sys_filter_str  = iui_sig_str(ctx, "");
    app->ex_sys_timer       = IUI_TIMER_NULL;
    for (uint32_t k = 0u; k < EX_SYS_HIST_LEN; k++) {
        app->ex_sys_cpu_hist[k] = 28.0f + 12.0f * sinf((float)k * 0.35f);
        app->ex_sys_mem_hist[k] = 43.0f + 2.0f * cosf((float)k * 0.25f);
    }
    ex_sys_sample_snapshot(ctx, app);

    /* 3. Notes Workspace */
    app->ex_notes_count      = 0u;
    app->ex_notes_next_id    = 0u;
    app->ex_notes_active     = iui_sig_i32(ctx, 0);
    app->ex_notes_list_ver   = iui_sig_i32(ctx, 1);
    app->ex_notes_search_doc = iui_doc_create(ctx, "");
    app->ex_notes_search_str = iui_sig_str(ctx, "");
    ex_notes_add(ctx, app, "Release Checklist v0.1.0",
        "# Stonebreak Labs - Ignite UI v0.1.0\n"
        "\n"
        "[x] Pure ISO C11 core (zero OS/POSIX headers)\n"
        "[x] Static musl unity build + freestanding 81 KB wasm32 core\n"
        "[x] 15 mechanical WCAG 2.2 AA & overflow audit rules\n"
        "[x] 4x MSAA linear-light SDF + OLED 4-phase CIE L* text\n"
        "[ ] Next milestone: GPU Image Pipeline & Native File Portals\n");
    ex_notes_add(ctx, app, "DOD Scene Graph Notes",
        "/* Contiguous 64-byte hot slab: zero pointer chasing */\n"
        "typedef struct {\n"
        "    uint32_t raw; /* 20-bit index | 12-bit generation */\n"
        "} iui_node_t;\n"
        "\n"
        "/* Paint-only signal updates skip layout completely:\n"
        " * 39 ns/update, 0 layout passes, 144 Hz smooth scrolling. */\n");
    ex_notes_add(ctx, app, "Swampbox Audio Graph",
        "PipeWire Quantum: 128 frames @ 96 kHz (1.33 ms latency)\n"
        "Output: Direct exclusive DAC sink, 24-bit FLAC decode\n"
        "UI Thread: Scope-owned 500ms playhead timer, 0% idle CPU\n");
    ex_notes_add(ctx, app, "Shader Calibration",
        "OLED Grayscale Text Pipeline:\n"
        "- FT_LOAD_TARGET_LIGHT vertical-only auto-hinting\n"
        "- 4-phase subpixel horizontal cache (0.00 / 0.25 / 0.50 / 0.75)\n"
        "- Dual-envelope CIE L* coverage for dark & light theme parity\n");
    app->ex_notes_stats_txt = iui_memo_str(ctx, ex_notes_compute_stats, app);

    /* 4. Steam Island */
    for (uint32_t i = 0u; i < EX_STEAM_GAME_COUNT; i++) {
        app->ex_steam_installed[i] = k_steam_games[i].def_installed;
        app->ex_steam_favorite[i]  = k_steam_games[i].def_favorite;
        app->ex_steam_proton[i]    = k_steam_games[i].def_proton;
    }
    app->ex_steam_cat         = iui_sig_i32(ctx, 0);
    app->ex_steam_search_doc  = iui_doc_create(ctx, "");
    app->ex_steam_search_str  = iui_sig_str(ctx, "");
    app->ex_steam_grid_ver    = iui_sig_i32(ctx, 1);
    app->ex_steam_sel_idx     = iui_sig_i32(ctx, 0);
    app->ex_steam_drawer_open = iui_sig_bool(ctx, false);
    app->ex_steam_running_idx = iui_sig_i32(ctx, -1);
    app->ex_steam_fav_sig     = iui_sig_bool(ctx, app->ex_steam_favorite[0]);
    app->ex_steam_proton_sig  = iui_sig_i32(ctx, app->ex_steam_proton[0]);
    app->ex_steam_mangohud    = iui_sig_bool(ctx, true);
    app->ex_steam_gamemode    = iui_sig_bool(ctx, true);
    app->ex_steam_launch_lbl  = iui_memo_str(ctx, ex_steam_compute_launch_lbl, app);
    app->ex_steam_status_txt  = iui_sig_str(ctx, "Click any cover card (or press Enter) to open launch options, Proton runtime, and Vulkan flags.");
}

#endif /* IGNITE_FLAGSHIP_SITE_VIEW_EXAMPLES_H */
