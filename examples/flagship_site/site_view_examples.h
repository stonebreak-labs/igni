#ifndef IGNITE_FLAGSHIP_SITE_VIEW_EXAMPLES_H
#define IGNITE_FLAGSHIP_SITE_VIEW_EXAMPLES_H

#include "site_state.h"
#include "site_music_viz.h"

/* ==================== Section 3b: Authentic Full-Bleed Desktop App Slices ====================
 * 100% pure ISO C11 — ZERO OS/POSIX headers, ZERO #ifdef __wasm__ UI divergence.
 * Showcases two full-bleed desktop application slices without synthetic card-in-card chrome:
 *   0. Hardware Topology (#/examples, #/examples/topology) — Dual-GPU & CPU routing graph + inspector
 *   1. Music Player      (#/examples/music-player)         — Full-bleed atmospheric desktop player
 */

static const site_ex_page_t k_site_ex_pages[SITE_EX_COUNT] = {
    {
        "topology",
        "Hardware Topology",
        "Hardware Topology",
        "System  -  Dual-GPU Routing",
        "Dual-GPU & CPU routing graph with live Bezier ribbons, VRAM telemetry, and per-app affinity inspector.",
        "Dual-GPU",
        IUI_ICON_LAYERS
    },
    {
        "music-player",
        "Music Player",
        "Music Player",
        "Audio  -  Desktop Player",
        "Atmospheric desktop player with CD wheel, spectrum visualizer, seek scrubber, and frosted utility drawers.",
        "Audio",
        IUI_ICON_PLAY
    },
};

static const site_ex_page_t *site_get_ex_page(uint32_t idx) {
    if (idx >= SITE_EX_COUNT) idx = 0u;
    return &k_site_ex_pages[idx];
}

/* ==================== Theme-Derived Semantic Color Helpers (Zero Raw Color Literals) ==================== */

static inline iui_rgba_t ex_col_cyan(const iui_theme_t *th) {
    return iui_rgba_mix(th->green, th->purple, 0.48f);
}

static inline iui_rgba_t ex_col_pill_bg(const iui_tokens_t *tok, iui_rgba_t tint, bool active) {
    if (!active) return tok->surface_elevated;
    return iui_rgba_mix(tok->surface_card, tint, tok->is_dark ? 0.22f : 0.14f);
}

static inline iui_rgba_t ex_col_pill_border(const iui_theme_t *th, const iui_tokens_t *tok,
                                            iui_rgba_t tint, bool active) {
    if (!active) return iui_wcag_adapt_fg(tok->border_strong, tok->surface_base, th, 3.8f);
    return iui_wcag_adapt_fg(tint, tok->surface_base, th, 3.8f);
}

static inline iui_rgba_t ex_col_pill_fg(const iui_theme_t *th, iui_rgba_t tint, iui_rgba_t bg) {
    return iui_wcag_adapt_fg(tint, bg, th, 4.8f);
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
    if (iui_sig_is_alive(app->ctx, app->ex_swamp_playing)) {
        iui_sig_set_bool(app->ctx, app->ex_swamp_playing, false);
    }
}

static void ex_cleanup_docs(site_app_t *app) {
    if (!app || !app->ctx) return;
    ex_cleanup_all_timers(app);
}

/* ==================== Cubic Bezier Helpers for Live Topology Ribbons ==================== */

static void ex_path_bezier_ribbon(iui_path_t *p, float x0, float y0, float x1, float y1) {
    float dx = (x1 - x0) * 0.52f;
    iui_path_move_to(p, x0, y0);
    iui_path_cubic_to(p, x0 + dx, y0, x1 - dx, y1, x1, y1);
}

static void ex_path_dashed_bezier(iui_path_t *p, float x0, float y0, float x1, float y1, uint32_t segs) {
    float dx = (x1 - x0) * 0.52f;
    float c1x = x0 + dx, c1y = y0;
    float c2x = x1 - dx, c2y = y1;
    for (uint32_t i = 0u; i < segs; i += 2u) {
        float t0 = (float)i / (float)segs;
        float t1 = (float)(i + 1u) / (float)segs;
        if (t1 > 1.0f) t1 = 1.0f;
        float u0 = 1.0f - t0, u1 = 1.0f - t1;
        float px0 = u0*u0*u0*x0 + 3.0f*u0*u0*t0*c1x + 3.0f*u0*t0*t0*c2x + t0*t0*t0*x1;
        float py0 = u0*u0*u0*y0 + 3.0f*u0*u0*t0*c1y + 3.0f*u0*t0*t0*c2y + t0*t0*t0*y1;
        float px1 = u1*u1*u1*x0 + 3.0f*u1*u1*t1*c1x + 3.0f*u1*t1*t1*c2x + t1*t1*t1*x1;
        float py1 = u1*u1*u1*y0 + 3.0f*u1*u1*t1*c1y + 3.0f*u1*t1*t1*c2y + t1*t1*t1*y1;
        iui_path_move_to(p, px0, py0);
        iui_path_line_to(p, px1, py1);
    }
}

/* ============================================================================================
 * APP 0: MULTICAST — HARDWARE TOPOLOGY CONTROL CENTER (#/examples & #/examples/multicast)
 * ============================================================================================ */

typedef struct {
    const char *name;
    const char *mem_str;
    float       vram_mib;
    float       cpu_load_pct;
    iui_icon_t  icon;
    bool        is_game;
    bool        on_ext_mon; /* true = DISP-EXT-1 (RTX 5060 wired), false = DISP-INT-1 (Radeon 610M wired) */
} ex_mc_app_info_t;

static const ex_mc_app_info_t k_mc_apps[EX_MC_APP_COUNT] = {
    { "Counter-Strike: Source", "1.8 GiB", 1843.0f, 34.0f, IUI_ICON_ZAP,      true,  true  },
    { "Zen Browser",            "188 MiB",  188.0f,  7.0f, IUI_ICON_WINDOW,   false, true  },
    { "Discord",                "94 MiB",    94.0f,  4.0f, IUI_ICON_INFO,     false, true  },
    { "Terminal",               "18 MiB",    18.0f,  2.0f, IUI_ICON_TERMINAL, false, false },
    { "Steam",                  "142 MiB",  142.0f,  5.0f, IUI_ICON_LAYERS,   false, false },
};

static bool ex_mc_app_is_direct_bypass(const site_app_t *app, iui_ctx_t *ctx, uint32_t i) {
    if (i >= EX_MC_APP_COUNT) return false;
    return k_mc_apps[i].is_game &&
           app->ex_mc_app_gpu[i] == 0 &&
           iui_sig_get_bool(ctx, app->ex_mc_direct_bypass);
}

static bool ex_mc_app_is_cross_gpu(const site_app_t *app, uint32_t i) {
    if (i >= EX_MC_APP_COUNT) return false;
    /* Integrated app rendering onto external dGPU monitor, or dGPU app rendering onto internal panel */
    return (k_mc_apps[i].on_ext_mon && app->ex_mc_app_gpu[i] == 1) ||
           (!k_mc_apps[i].on_ext_mon && app->ex_mc_app_gpu[i] == 0);
}

static bool ex_mc_app_visible_in_filter(const site_app_t *app, int32_t filter, uint32_t i) {
    if (filter == 1) return k_mc_apps[i].is_game;
    if (filter == 2) return ex_mc_app_is_cross_gpu(app, i);
    return true;
}

static void ex_mc_recompute_signals(iui_ctx_t *ctx, site_app_t *app) {
    bool    db  = iui_sig_get_bool(ctx, app->ex_mc_direct_bypass);
    int32_t flt = iui_sig_get_i32(ctx, app->ex_mc_filter);
    int32_t sel = iui_sig_get_i32(ctx, app->ex_mc_selected);
    if (sel < 0 || (uint32_t)sel >= EX_MC_APP_COUNT) sel = 0;

    float rtx_mib = 615.0f;
    float apu_mib = 104.0f;
    float ccd1_pct = 12.0f;
    float ccd2_pct = 1.0f;
    uint32_t saving_dgpu = 0u;
    uint32_t visible_cnt = 0u;
    bool any_bypass = false;

    for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
        if (ex_mc_app_visible_in_filter(app, flt, i)) visible_cnt++;
        if (app->ex_mc_app_gpu[i] == 0) {
            rtx_mib += k_mc_apps[i].vram_mib;
        } else {
            apu_mib += k_mc_apps[i].vram_mib * 0.55f;
            if (k_mc_apps[i].on_ext_mon) saving_dgpu++;
        }
        if (app->ex_mc_app_ccd[i] == 0) ccd1_pct += k_mc_apps[i].cpu_load_pct;
        else if (app->ex_mc_app_ccd[i] == 1) ccd2_pct += k_mc_apps[i].cpu_load_pct;
        else { ccd1_pct += k_mc_apps[i].cpu_load_pct * 0.4f; ccd2_pct += k_mc_apps[i].cpu_load_pct * 0.6f; }
        if (ex_mc_app_is_direct_bypass(app, ctx, i)) any_bypass = true;
    }

    if (rtx_mib > 7980.0f) rtx_mib = 7980.0f;
    if (apu_mib > 504.0f)  apu_mib = 504.0f;
    ccd1_pct = iui_clampf(ccd1_pct, 4.0f, 98.0f);
    ccd2_pct = iui_clampf(ccd2_pct, 4.0f, 98.0f);

    float rtx_gib = rtx_mib / 1024.0f;
    int   rtx_w   = (int)(12.0f + (rtx_mib / 8192.0f) * 86.0f + (db ? 0.0f : 4.0f));
    int   rtx_u   = (int)iui_clampf((rtx_mib / 8192.0f) * 180.0f, 8.0f, 99.0f);
    int   apu_w   = (int)(3.0f + (apu_mib / 512.0f) * 4.0f);
    int   apu_u   = (int)iui_clampf((apu_mib / 512.0f) * 26.0f, 4.0f, 88.0f);

    char b_db[40], b_open[24], b_sav_t[48], b_sav_d[96];
    char b_rtx_v[40], b_rtx_s[40], b_apu_v[40], b_apu_s[40];
    char b_c1[16], b_c2[16], b_sm[48], b_im[64];

    snprintf(b_db, sizeof(b_db), "Direct Bypass: %s", db ? "On" : "Off");
    snprintf(b_open, sizeof(b_open), "%u open", visible_cnt);
    snprintf(b_sav_t, sizeof(b_sav_t), "%u %s Saving Gaming GPU",
             saving_dgpu, saving_dgpu == 1u ? "App" : "Apps");
    snprintf(b_sav_d, sizeof(b_sav_d), "%s",
             saving_dgpu > 0u
                 ? "Running on integrated graphics to keep gaming memory free and fans quiet."
                 : "All external-monitor apps are on the gaming GPU. Move desktop apps to save VRAM.");
    snprintf(b_rtx_v, sizeof(b_rtx_v), "%.1f GiB / 8.0 GiB", (double)rtx_gib);
    snprintf(b_rtx_s, sizeof(b_rtx_s), "%d W  -  %d%%", rtx_w, rtx_u);
    snprintf(b_apu_v, sizeof(b_apu_v), "%.0f MiB / 512 MiB", (double)apu_mib);
    snprintf(b_apu_s, sizeof(b_apu_s), "%d W  -  %d%%", apu_w, apu_u);
    snprintf(b_c1, sizeof(b_c1), "%.0f%%", (double)ccd1_pct);
    snprintf(b_c2, sizeof(b_c2), "%.0f%%", (double)ccd2_pct);
    snprintf(b_sm, sizeof(b_sm), "DISP-EXT-1  %s",
             any_bypass ? "144 FPS  6.9ms" : "144 FPS  7.4ms");
    snprintf(b_im, sizeof(b_im), "%s  -  %s",
             k_mc_apps[sel].mem_str,
             k_mc_apps[sel].on_ext_mon ? "DISP-EXT-1" : "DISP-INT-1");

    app->ex_mc_syncing = true;
    IUI_BATCH(ctx) {
        iui_sig_set_str(ctx, app->ex_mc_bypass_pill, b_db);
        iui_sig_set_str(ctx, app->ex_mc_open_lbl, b_open);
        iui_sig_set_str(ctx, app->ex_mc_bypass_title,
                        any_bypass ? "Direct Bypass Active" : "Composited Output");
        iui_sig_set_str(ctx, app->ex_mc_bypass_desc,
                        any_bypass
                            ? "Your fullscreen game is talking straight to the monitor for lowest lag."
                            : "Enable Direct Bypass and assign the game to Gaming GPU for zero-copy scanout.");
        iui_sig_set_str(ctx, app->ex_mc_saving_title, b_sav_t);
        iui_sig_set_str(ctx, app->ex_mc_saving_desc, b_sav_d);
        iui_sig_set_str(ctx, app->ex_mc_insp_name, k_mc_apps[sel].name);
        iui_sig_set_str(ctx, app->ex_mc_insp_meta, b_im);
        iui_sig_set_str(ctx, app->ex_mc_rtx_vram, b_rtx_v);
        iui_sig_set_str(ctx, app->ex_mc_rtx_stats, b_rtx_s);
        iui_sig_set_str(ctx, app->ex_mc_apu_vram, b_apu_v);
        iui_sig_set_str(ctx, app->ex_mc_apu_stats, b_apu_s);
        iui_sig_set_str(ctx, app->ex_mc_ccd1_pct, b_c1);
        iui_sig_set_str(ctx, app->ex_mc_ccd2_pct, b_c2);
        iui_sig_set_str(ctx, app->ex_mc_smooth_stats, b_sm);
        iui_sig_set_f32(ctx, app->ex_mc_rtx_frac, iui_clampf(rtx_mib / 8192.0f, 0.04f, 1.0f));
        iui_sig_set_f32(ctx, app->ex_mc_apu_frac, iui_clampf(apu_mib / 512.0f, 0.08f, 1.0f));
        iui_sig_set_f32(ctx, app->ex_mc_ccd1_frac, ccd1_pct / 100.0f);
        iui_sig_set_f32(ctx, app->ex_mc_ccd2_frac, ccd2_pct / 100.0f);
        iui_sig_set_i32(ctx, app->ex_mc_gpu_sel, app->ex_mc_app_gpu[sel]);
        iui_sig_set_i32(ctx, app->ex_mc_ccd_sel, app->ex_mc_app_ccd[sel]);
        iui_sig_set_i32(ctx, app->ex_mc_rev, iui_sig_get_i32(ctx, app->ex_mc_rev) + 1);
    }
    app->ex_mc_syncing = false;
}

static void ex_mc_on_toggle_bypass(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    bool cur = iui_sig_get_bool(ev->ctx, app->ex_mc_direct_bypass);
    iui_sig_set_bool(ev->ctx, app->ex_mc_direct_bypass, !cur);
    ex_mc_recompute_signals(ev->ctx, app);
}

static void ex_mc_on_reset_topology(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    app->ex_mc_app_gpu[0] = 0; app->ex_mc_app_ccd[0] = 0;
    app->ex_mc_app_gpu[1] = 1; app->ex_mc_app_ccd[1] = 1;
    app->ex_mc_app_gpu[2] = 1; app->ex_mc_app_ccd[2] = 1;
    app->ex_mc_app_gpu[3] = 1; app->ex_mc_app_ccd[3] = 1;
    app->ex_mc_app_gpu[4] = 1; app->ex_mc_app_ccd[4] = 2;
    IUI_BATCH(ev->ctx) {
        iui_sig_set_bool(ev->ctx, app->ex_mc_direct_bypass, true);
        iui_sig_set_i32(ev->ctx, app->ex_mc_filter, 0);
        iui_sig_set_i32(ev->ctx, app->ex_mc_selected, 0);
    }
    ex_mc_recompute_signals(ev->ctx, app);
}

static void ex_mc_on_filter_change(iui_ctx_t *ctx, int32_t idx, void *ud) {
    (void)idx;
    ex_mc_recompute_signals(ctx, (site_app_t *)ud);
}

static void ex_mc_on_gpu_change(iui_ctx_t *ctx, int32_t idx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!app || app->ex_mc_syncing) return;
    int32_t sel = iui_sig_get_i32(ctx, app->ex_mc_selected);
    if (sel < 0 || (uint32_t)sel >= EX_MC_APP_COUNT) return;
    app->ex_mc_app_gpu[sel] = (idx == 0) ? 0 : 1;
    ex_mc_recompute_signals(ctx, app);
}

static void ex_mc_on_ccd_change(iui_ctx_t *ctx, int32_t idx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!app || app->ex_mc_syncing) return;
    int32_t sel = iui_sig_get_i32(ctx, app->ex_mc_selected);
    if (sel < 0 || (uint32_t)sel >= EX_MC_APP_COUNT) return;
    if (idx < 0 || idx > 2) idx = 2;
    app->ex_mc_app_ccd[sel] = idx;
    ex_mc_recompute_signals(ctx, app);
}

typedef struct {
    site_app_t *app;
    int32_t     idx;
} ex_mc_app_click_t;

static void ex_mc_on_app_click(iui_ev_t *ev, void *ud) {
    ex_mc_app_click_t *cu = (ex_mc_app_click_t *)ud;
    if (!cu || !cu->app) return;
    iui_sig_set_i32(ev->ctx, cu->app->ex_mc_selected, cu->idx);
    ex_mc_recompute_signals(ev->ctx, cu->app);
}

static void ex_mc_on_app_key(iui_ev_t *ev, void *ud) {
    ex_mc_app_click_t *cu = (ex_mc_app_click_t *)ud;
    if (!cu || !cu->app) return;
    if (ev->key == IUI_KEY_ENTER || ev->key == IUI_KEY_SPACE) {
        iui_sig_set_i32(ev->ctx, cu->app->ex_mc_selected, cu->idx);
        ex_mc_recompute_signals(ev->ctx, cu->app);
        ev->prevent_default = true;
    }
}

typedef struct {
    site_app_t *app;
    iui_node_t  pill_bypass, pill_bypass_txt;
    iui_node_t  pill_reset, pill_reset_txt;
    iui_node_t  app_cards[EX_MC_APP_COUNT];
    iui_node_t  app_tag_status[EX_MC_APP_COUNT];
    iui_node_t  app_tag_status_txt[EX_MC_APP_COUNT];
    iui_node_t  app_tag_gpu[EX_MC_APP_COUNT];
    iui_node_t  app_tag_gpu_txt[EX_MC_APP_COUNT];
    iui_node_t  app_tag_ccd[EX_MC_APP_COUNT];
    iui_node_t  app_tag_ccd_txt[EX_MC_APP_COUNT];
    iui_node_t  bar_ccd1, bar_ccd2, bar_ram, bar_rtx, bar_apu;
    iui_node_t  mon_bypass_pill, mon_bypass_txt;
    iui_node_t  ov_bypass_box, ov_bypass_title;
    iui_node_t  ov_saving_box, ov_saving_title;
    iui_node_t  rib_cpu_purple;
    iui_node_t  rib_gpu_crimson, rib_gpu_green, rib_gpu_cyan, rib_gpu_amber;
    iui_node_t  rib_mon_dgpu, rib_mon_apu, rib_mon_cross;
    iui_node_t  smooth_wave;
    iui_node_t  leg_dot_bypass, leg_dot_dgpu, leg_dot_apu, leg_dot_cross;
} ex_mc_rt_t;

static void ex_mc_style_tag(iui_ctx_t *ctx, iui_node_t box, iui_node_t txt,
                            const iui_theme_t *th, const iui_tokens_t *tok,
                            iui_rgba_t tint, const char *label, bool show) {
    if (!iui_node_is_alive(ctx, box)) return;
    if (!show) {
        iui_node_set_opacity(ctx, box, 0.0f);
        return;
    }
    iui_rgba_t bg  = iui_rgba_mix(tok->surface_card, tint, tok->is_dark ? 0.22f : 0.14f);
    iui_rgba_t brd = iui_wcag_adapt_fg(tint, tok->surface_card, th, 3.1f);
    iui_rgba_t fg  = iui_wcag_adapt_fg(tint, bg, th, 4.8f);
    iui_style_t st = *iui_node_get_style(ctx, box);
    st.opacity      = 1.0f;
    st.bg_kind      = IUI_BG_SOLID;
    st.bg_tok       = IUI_TOK_NONE;
    st.bg_color     = bg;
    st.border_tok   = IUI_TOK_NONE;
    st.border_color = brd;
    st.border_w     = 1.0f;
    iui_node_set_style(ctx, box, &st);
    if (iui_node_is_alive(ctx, txt)) {
        if (label) iui_node_set_text(ctx, txt, label);
        iui_node_set_fg_color(ctx, txt, fg);
    }
}

static void ex_mc_style_chrome_pill(iui_ctx_t *ctx, iui_node_t btn, iui_node_t txt,
                                    const iui_theme_t *th, const iui_tokens_t *tok,
                                    iui_rgba_t tint, bool active) {
    if (!iui_node_is_alive(ctx, btn)) return;
    iui_rgba_t bg  = ex_col_pill_bg(tok, tint, active);
    iui_rgba_t brd = ex_col_pill_border(th, tok, tint, active);
    iui_rgba_t fg  = active ? ex_col_pill_fg(th, tint, bg) : tok->fg_secondary;
    iui_style_t st = *iui_node_get_style(ctx, btn);
    st.bg_kind      = IUI_BG_SOLID;
    st.bg_tok       = IUI_TOK_NONE;
    st.bg_color     = bg;
    st.border_tok   = IUI_TOK_NONE;
    st.border_color = brd;
    st.border_w     = 1.0f;
    iui_node_set_style(ctx, btn, &st);
    if (iui_node_is_alive(ctx, txt)) {
        iui_node_set_fg_color(ctx, txt, fg);
    }
    iui_a11y_set_states(ctx, btn, IUI_A11Y_STATE_PRESSED, active);
}

static void ex_mc_set_bar_paint(iui_ctx_t *ctx, iui_node_t bar, float frac, iui_rgba_t col) {
    if (!iui_node_is_alive(ctx, bar)) return;
    iui_style_t st = *iui_node_get_style(ctx, bar);
    st.bg_kind        = IUI_BG_SOLID;
    st.bg_tok         = IUI_TOK_NONE;
    st.bg_color       = col;
    st.use_paint_frac = true;
    st.paint_w_frac   = iui_clampf(frac, 0.04f, 1.0f);
    st.paint_h_frac   = 1.0f;
    iui_node_set_style(ctx, bar, &st);
}

static void ex_mc_sync_effect(iui_ctx_t *ctx, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app) return;
    site_app_t *app = rt->app;

    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    (void)iui_sig_get_i32(ctx, app->ex_mc_rev);
    int32_t sel = iui_sig_get_i32(ctx, app->ex_mc_selected);
    int32_t flt = iui_sig_get_i32(ctx, app->ex_mc_filter);
    bool    db  = iui_sig_get_bool(ctx, app->ex_mc_direct_bypass);
    float   f_rtx  = iui_sig_get_f32(ctx, app->ex_mc_rtx_frac);
    float   f_apu  = iui_sig_get_f32(ctx, app->ex_mc_apu_frac);
    float   f_ccd1 = iui_sig_get_f32(ctx, app->ex_mc_ccd1_frac);
    float   f_ccd2 = iui_sig_get_f32(ctx, app->ex_mc_ccd2_frac);

    const iui_theme_t  *th  = iui_ctx_theme(ctx);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    if (!th || !tok) return;

    iui_rgba_t c_cyan    = ex_col_cyan(th);
    iui_rgba_t c_green   = th->green;
    iui_rgba_t c_crimson = th->crimson;
    iui_rgba_t c_amber   = th->amber;
    iui_rgba_t c_purple  = th->purple;

    /* 1. Top chrome hardware controls */
    ex_mc_style_chrome_pill(ctx, rt->pill_bypass, rt->pill_bypass_txt, th, tok, c_crimson, db);
    ex_mc_style_chrome_pill(ctx, rt->pill_reset,  rt->pill_reset_txt,  th, tok, tok->fg_secondary, false);

    /* 2. Progress bars (paint-only!) */
    ex_mc_set_bar_paint(ctx, rt->bar_ccd1, f_ccd1, c_purple);
    ex_mc_set_bar_paint(ctx, rt->bar_ccd2, f_ccd2, c_purple);
    ex_mc_set_bar_paint(ctx, rt->bar_ram,  0.42f,  c_cyan);
    ex_mc_set_bar_paint(ctx, rt->bar_rtx,  f_rtx,  c_green);
    ex_mc_set_bar_paint(ctx, rt->bar_apu,  f_apu,  c_cyan);

    /* 3. App cards, visibility filter & paint-only status/GPU/CCD tags */
    bool any_bypass = false;
    bool any_cross_ext = false;
    uint32_t vis_slots[EX_MC_APP_COUNT];
    uint32_t vis_count = 0u;

    for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
        bool vis     = ex_mc_app_visible_in_filter(app, flt, i);
        bool is_sel  = ((int32_t)i == sel);
        bool bypass  = ex_mc_app_is_direct_bypass(app, ctx, i);
        bool cross   = ex_mc_app_is_cross_gpu(app, i);
        bool on_dgpu = (app->ex_mc_app_gpu[i] == 0);
        int32_t ccd  = app->ex_mc_app_ccd[i];

        if (bypass) any_bypass = true;
        if (k_mc_apps[i].on_ext_mon && !on_dgpu) any_cross_ext = true;
        if (vis) vis_slots[vis_count++] = i;

        if (iui_node_is_alive(ctx, rt->app_cards[i])) {
            iui_layout_in_t li = *iui_node_get_layout(ctx, rt->app_cards[i]);
            iui_display_t want_disp = vis ? IUI_DISPLAY_FLEX : IUI_DISPLAY_NONE;
            if (li.display != want_disp) {
                li.display = want_disp;
                iui_node_set_layout(ctx, rt->app_cards[i], &li);
            }
            iui_style_t st = *iui_node_get_style(ctx, rt->app_cards[i]);
            st.bg_kind      = IUI_BG_SOLID;
            st.bg_tok       = IUI_TOK_NONE;
            st.bg_color     = is_sel
                ? iui_rgba_mix(tok->surface_card, c_purple, tok->is_dark ? 0.16f : 0.10f)
                : tok->surface_card;
            st.border_tok   = IUI_TOK_NONE;
            st.border_color = is_sel
                ? iui_wcag_adapt_fg(c_purple, tok->surface_base, th, 4.0f)
                : iui_wcag_adapt_fg(tok->border_strong, tok->surface_base, th, 3.6f);
            st.border_w     = is_sel ? 1.5f : 1.0f;
            iui_node_set_style(ctx, rt->app_cards[i], &st);
            iui_a11y_set_states(ctx, rt->app_cards[i], IUI_A11Y_STATE_SELECTED, is_sel);
        }

        if (bypass) {
            ex_mc_style_tag(ctx, rt->app_tag_status[i], rt->app_tag_status_txt[i],
                            th, tok, c_crimson, "Direct Bypass", true);
        } else if (cross) {
            ex_mc_style_tag(ctx, rt->app_tag_status[i], rt->app_tag_status_txt[i],
                            th, tok, c_amber, "Cross-GPU", true);
        } else {
            ex_mc_style_tag(ctx, rt->app_tag_status[i], rt->app_tag_status_txt[i],
                            th, tok, tok->fg_tertiary, "Native", true);
        }

        ex_mc_style_tag(ctx, rt->app_tag_gpu[i], rt->app_tag_gpu_txt[i],
                        th, tok, on_dgpu ? c_green : c_cyan,
                        on_dgpu ? "Gaming GPU" : "Integrated", true);

        ex_mc_style_tag(ctx, rt->app_tag_ccd[i], rt->app_tag_ccd_txt[i],
                        th, tok, ccd < 2 ? c_purple : tok->fg_tertiary,
                        ccd == 0 ? "Group 1" : (ccd == 1 ? "Group 2" : "Auto"), true);
    }

    /* 4. Monitor Direct Bypass badge & Right Overview Callouts */
    ex_mc_style_tag(ctx, rt->mon_bypass_pill, rt->mon_bypass_txt,
                    th, tok, any_bypass ? c_crimson : tok->fg_tertiary,
                    any_bypass ? "Direct Bypass" : "Composited", true);

    if (iui_node_is_alive(ctx, rt->ov_bypass_box)) {
        iui_rgba_t tint = any_bypass ? c_green : c_amber;
        iui_rgba_t bg   = iui_rgba_mix(tok->surface_card, tint, tok->is_dark ? 0.10f : 0.08f);
        iui_style_t st  = *iui_node_get_style(ctx, rt->ov_bypass_box);
        st.bg_kind      = IUI_BG_SOLID;
        st.bg_tok       = IUI_TOK_NONE;
        st.bg_color     = bg;
        st.border_tok   = IUI_TOK_NONE;
        st.border_color = iui_wcag_adapt_fg(tint, tok->surface_base, th, 3.0f);
        st.border_w     = 1.0f;
        iui_node_set_style(ctx, rt->ov_bypass_box, &st);
        if (iui_node_is_alive(ctx, rt->ov_bypass_title)) {
            iui_node_set_fg_color(ctx, rt->ov_bypass_title, iui_wcag_adapt_fg(tint, bg, th, 4.8f));
        }
    }
    if (iui_node_is_alive(ctx, rt->ov_saving_box)) {
        iui_rgba_t bg   = iui_rgba_mix(tok->surface_card, c_cyan, tok->is_dark ? 0.10f : 0.08f);
        iui_style_t st  = *iui_node_get_style(ctx, rt->ov_saving_box);
        st.bg_kind      = IUI_BG_SOLID;
        st.bg_tok       = IUI_TOK_NONE;
        st.bg_color     = bg;
        st.border_tok   = IUI_TOK_NONE;
        st.border_color = iui_wcag_adapt_fg(c_cyan, tok->surface_base, th, 3.0f);
        st.border_w     = 1.0f;
        iui_node_set_style(ctx, rt->ov_saving_box, &st);
        if (iui_node_is_alive(ctx, rt->ov_saving_title)) {
            iui_node_set_fg_color(ctx, rt->ov_saving_title, iui_wcag_adapt_fg(c_cyan, bg, th, 4.8f));
        }
    }

    /* 5. Legend indicator dots */
    if (iui_node_is_alive(ctx, rt->leg_dot_bypass)) iui_node_set_bg_color(ctx, rt->leg_dot_bypass, c_crimson);
    if (iui_node_is_alive(ctx, rt->leg_dot_dgpu))   iui_node_set_bg_color(ctx, rt->leg_dot_dgpu,   c_green);
    if (iui_node_is_alive(ctx, rt->leg_dot_apu))    iui_node_set_bg_color(ctx, rt->leg_dot_apu,    c_cyan);
    if (iui_node_is_alive(ctx, rt->leg_dot_cross))  iui_node_set_bg_color(ctx, rt->leg_dot_cross,  c_amber);

    /* 6. Live Multi-Color Cubic Bezier Topology Ribbons (Wide Desktop 4-Column Stage) */
    const float k_app_y[5] = { 255.0f, 412.0f, 568.0f, 724.0f, 878.0f };
    const float k_ccd1_y   = 372.0f;
    const float k_ccd2_y   = 518.0f;
    const float k_rtx_y    = 405.0f;
    const float k_apu_y    = 598.0f;
    const float k_ext_y    = 418.0f;
    const float k_int_y    = 588.0f;
    iui_rgba_t none_col    = iui_rgba(0.0f, 0.0f, 0.0f, 0.0f);

    if (iui_node_is_alive(ctx, rt->rib_cpu_purple)) {
        iui_path_t p;
        iui_path_init(&p, iui_alloc_default());
        for (uint32_t s = 0u; s < vis_count; s++) {
            uint32_t idx = vis_slots[s];
            int32_t ccd = app->ex_mc_app_ccd[idx];
            if (ccd == 0 || ccd == 1) {
                float y0 = (ccd == 0) ? k_ccd1_y : k_ccd2_y;
                float y1 = k_app_y[s];
                ex_path_bezier_ribbon(&p, 3.0f, y0, 97.0f, y1);
            }
        }
        iui_node_set_vector(ctx, rt->rib_cpu_purple, p.cmds, p.count,
                            none_col, iui_rgba_a(c_purple, th->is_dark ? 0.68f : 0.78f), 1.85f);
        iui_node_set_vector_viewbox(ctx, rt->rib_cpu_purple, 100.0f, 1000.0f);
        iui_path_free(&p);
    }

    if (iui_node_is_alive(ctx, rt->rib_gpu_crimson)) {
        iui_path_t p_cr, p_gr, p_cy, p_am;
        iui_path_init(&p_cr, iui_alloc_default());
        iui_path_init(&p_gr, iui_alloc_default());
        iui_path_init(&p_cy, iui_alloc_default());
        iui_path_init(&p_am, iui_alloc_default());
        for (uint32_t s = 0u; s < vis_count; s++) {
            uint32_t idx = vis_slots[s];
            float y0 = k_app_y[s];
            bool on_dgpu = (app->ex_mc_app_gpu[idx] == 0);
            float y1 = on_dgpu ? k_rtx_y : k_apu_y;
            if (ex_mc_app_is_direct_bypass(app, ctx, idx)) {
                ex_path_bezier_ribbon(&p_cr, 3.0f, y0, 97.0f, y1);
            } else if (ex_mc_app_is_cross_gpu(app, idx)) {
                ex_path_bezier_ribbon(&p_am, 3.0f, y0, 97.0f, y1);
            } else if (on_dgpu) {
                ex_path_bezier_ribbon(&p_gr, 3.0f, y0, 97.0f, y1);
            } else {
                ex_path_bezier_ribbon(&p_cy, 3.0f, y0, 97.0f, y1);
            }
        }
        float alpha = th->is_dark ? 0.78f : 0.85f;
        iui_node_set_vector(ctx, rt->rib_gpu_crimson, p_cr.cmds, p_cr.count, none_col, iui_rgba_a(c_crimson, alpha), 2.25f);
        iui_node_set_vector_viewbox(ctx, rt->rib_gpu_crimson, 100.0f, 1000.0f);
        iui_node_set_vector(ctx, rt->rib_gpu_green,   p_gr.cmds, p_gr.count, none_col, iui_rgba_a(c_green,   alpha), 2.0f);
        iui_node_set_vector_viewbox(ctx, rt->rib_gpu_green, 100.0f, 1000.0f);
        iui_node_set_vector(ctx, rt->rib_gpu_cyan,    p_cy.cmds, p_cy.count, none_col, iui_rgba_a(c_cyan,    alpha), 1.95f);
        iui_node_set_vector_viewbox(ctx, rt->rib_gpu_cyan, 100.0f, 1000.0f);
        iui_node_set_vector(ctx, rt->rib_gpu_amber,   p_am.cmds, p_am.count, none_col, iui_rgba_a(c_amber,   alpha), 1.95f);
        iui_node_set_vector_viewbox(ctx, rt->rib_gpu_amber, 100.0f, 1000.0f);
        iui_path_free(&p_cr); iui_path_free(&p_gr); iui_path_free(&p_cy); iui_path_free(&p_am);
    }

    if (iui_node_is_alive(ctx, rt->rib_mon_dgpu)) {
        iui_path_t p_d, p_a, p_x;
        iui_path_init(&p_d, iui_alloc_default());
        iui_path_init(&p_a, iui_alloc_default());
        iui_path_init(&p_x, iui_alloc_default());
        ex_path_bezier_ribbon(&p_d, 3.0f, k_rtx_y, 97.0f, k_ext_y);
        ex_path_bezier_ribbon(&p_a, 3.0f, k_apu_y, 97.0f, k_int_y);
        if (any_cross_ext) {
            ex_path_dashed_bezier(&p_x, 3.0f, k_apu_y - 12.0f, 97.0f, k_ext_y + 18.0f, 14u);
        }
        iui_rgba_t dgpu_col = any_bypass ? c_crimson : c_green;
        iui_node_set_vector(ctx, rt->rib_mon_dgpu,  p_d.cmds, p_d.count, none_col, iui_rgba_a(dgpu_col, 0.85f), 2.35f);
        iui_node_set_vector_viewbox(ctx, rt->rib_mon_dgpu, 100.0f, 1000.0f);
        iui_node_set_vector(ctx, rt->rib_mon_apu,   p_a.cmds, p_a.count, none_col, iui_rgba_a(c_cyan, 0.85f),   2.15f);
        iui_node_set_vector_viewbox(ctx, rt->rib_mon_apu, 100.0f, 1000.0f);
        iui_node_set_vector(ctx, rt->rib_mon_cross, p_x.cmds, p_x.count, none_col, iui_rgba_a(c_amber, 0.85f),  1.90f);
        iui_node_set_vector_viewbox(ctx, rt->rib_mon_cross, 100.0f, 1000.0f);
        iui_path_free(&p_d); iui_path_free(&p_a); iui_path_free(&p_x);
    }

    /* 7. Bottom-right FRAME SMOOTHNESS smooth cosine wave */
    if (iui_node_is_alive(ctx, rt->smooth_wave)) {
        iui_path_t p;
        iui_path_init(&p, iui_alloc_default());
        float amp = any_bypass ? 10.5f : 17.5f;
        for (uint32_t s = 0u; s <= 40u; s++) {
            float t = (float)s / 40.0f;
            float x = t * 240.0f;
            float y = 30.0f + sinf(t * 14.5f) * amp + cosf(t * 6.2f) * (amp * 0.25f);
            if (s == 0u) iui_path_move_to(&p, x, y);
            else         iui_path_line_to(&p, x, y);
        }
        iui_node_set_vector(ctx, rt->smooth_wave, p.cmds, p.count,
                            none_col, iui_rgba_a(any_bypass ? c_crimson : c_amber, 0.90f), 2.0f);
        iui_node_set_vector_viewbox(ctx, rt->smooth_wave, 240.0f, 60.0f);
        iui_path_free(&p);
    }
}

static iui_node_t ex_mc_mount_chrome_pill(iui_ctx_t *ctx, site_app_t *app, iui_icon_t icon,
                                          const char *static_lbl, iui_sig_t lbl_sig,
                                          const char *a11y_label, iui_ev_fn on_click,
                                          iui_node_t *out_txt) {
    iui_node_t btn = iui_build_box(ctx, &(iui_box_t){
        .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER, .gap = iui_rem(0.35f),
                    .pad = iui_pad_xy_rem(0.62f, 0.34f), .min_h = iui_rem(2.05f),
                    .no_shrink = true, .cursor = IUI_CURSOR_POINTER },
        .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_STRONG,
                    .border_w = 1.0f, .radius_rem = 0.42f },
        .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = a11y_label,
    });
    IUI_MOUNT(ctx, btn) {
        IUI_ICON(icon, &(iui_icon_spec_t){ .size_rem = 0.80f, .fg_tok = IUI_TOK_FG_SECONDARY });
        if (!iui_sig_is_null(lbl_sig)) {
            *out_txt = IUI_TEXT_BIND(lbl_sig, &(iui_text_t){
                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .fixed_box = true, .non_selectable = true,
            });
        } else {
            *out_txt = IUI_TEXT(static_lbl, &(iui_text_t){
                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .non_selectable = true,
            });
        }
    }
    iui_a11y_set_states(ctx, btn, IUI_A11Y_STATE_FOCUSABLE, true);
    iui_node_on(ctx, btn, IUI_EV_CLICK, false, on_click, app);
    return btn;
}

static iui_node_t ex_mc_mount_bar(iui_ctx_t *ctx) {
    iui_node_t fill = IUI_NODE_NULL;
    IUI_MOUNT(ctx, iui_builder_parent(ctx)) {
        IUI_BOX(&(iui_box_t){
            .layout = { .w = iui_pct(100.0f), .h = iui_rem(0.36f), .clip_overflow = true },
            .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .radius_rem = 0.20f },
        }) {
            IUI_BOX(&(iui_box_t){
                .layout = { .w = iui_pct(100.0f), .h = iui_pct(100.0f) },
                .style  = { .bg_tok = IUI_TOK_ACCENT, .radius_rem = 0.20f },
            }) {
                fill = iui_builder_parent(ctx);
            }
        }
    }
    return fill;
}

static void ex_mc_mount_tag_pill(iui_ctx_t *ctx, const char *init_lbl, iui_node_t *out_box, iui_node_t *out_txt) {
    IUI_MOUNT(ctx, iui_builder_parent(ctx)) {
        IUI_BOX(&(iui_box_t){
            .layout = { .pad = iui_pad_xy_rem(0.42f, 0.14f), .align_y = IUI_CENTER },
            .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.30f },
        }) {
            *out_box = iui_builder_parent(ctx);
            *out_txt = IUI_TEXT(init_lbl, &(iui_text_t){
                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .fixed_box = true, .non_selectable = true,
            });
        }
    }
}

static void ex_mc_mount_proc_col(iui_ctx_t *ctx, site_app_t *app, ex_mc_rt_t *rt, bool stretch_center) {
    IUI_MOUNT(ctx, iui_builder_parent(ctx)) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.55f), .w = iui_pct(100.0f),
                        .h = stretch_center ? iui_pct(100.0f) : iui_auto(),
                        .align_y = stretch_center ? IUI_CENTER : IUI_START },
        }) {
            IUI_TEXT("PROCESSOR & MEMORY", &(iui_text_t){
                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true, .no_shrink = true,
            });
            /* Core Group 1 */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.32f), .pad = iui_pad_xy_rem(0.68f, 0.56f),
                            .w = iui_pct(100.0f), .no_shrink = true },
                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f, .radius_rem = 0.50f },
            }) {
                IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .w = iui_pct(100.0f) }) {
                    IUI_TEXT("Core Group 1", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .overflow = IUI_TEXT_ELLIPSIS });
                    IUI_TEXT_BIND(app->ex_mc_ccd1_pct, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG, .monospace = true, .fixed_box = true });
                }
                IUI_TEXT("Cores 0-7, 16-23", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true });
                rt->bar_ccd1 = ex_mc_mount_bar(ctx);
            }
            /* Core Group 2 */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.32f), .pad = iui_pad_xy_rem(0.68f, 0.56f),
                            .w = iui_pct(100.0f), .no_shrink = true },
                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f, .radius_rem = 0.50f },
            }) {
                IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .w = iui_pct(100.0f) }) {
                    IUI_TEXT("Core Group 2", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .overflow = IUI_TEXT_ELLIPSIS });
                    IUI_TEXT_BIND(app->ex_mc_ccd2_pct, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG, .monospace = true, .fixed_box = true });
                }
                IUI_TEXT("Cores 8-15, 24-31", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true });
                rt->bar_ccd2 = ex_mc_mount_bar(ctx);
            }
            /* System RAM */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.32f), .pad = iui_pad_xy_rem(0.68f, 0.56f),
                            .w = iui_pct(100.0f), .no_shrink = true },
                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f, .radius_rem = 0.50f },
            }) {
                IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .w = iui_pct(100.0f) }) {
                    IUI_TEXT("System RAM", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .overflow = IUI_TEXT_ELLIPSIS });
                    IUI_TEXT("42%", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .monospace = true });
                }
                IUI_TEXT("6.1 / 14.7 GiB", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .monospace = true, .wrap = true });
                rt->bar_ram = ex_mc_mount_bar(ctx);
                IUI_TEXT("Shared with APU", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true });
            }
        }
    }
}

static void ex_mc_mount_apps_col(iui_ctx_t *ctx, site_app_t *app, ex_mc_rt_t *rt, bool keep_min_h) {
    static const char *const k_filters[3] = { "All", "Games", "Cross-GPU" };
    IUI_MOUNT(ctx, iui_builder_parent(ctx)) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.48f), .w = iui_pct(100.0f),
                        .min_h = keep_min_h ? iui_rem(25.5f) : iui_auto() },
        }) {
            IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .w = iui_pct(100.0f) }) {
                IUI_TEXT("OPEN APPS", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY });
                IUI_TEXT_BIND(app->ex_mc_open_lbl, &(iui_text_t){
                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .monospace = true, .fixed_box = true,
                });
            }
            IUI_SEGMENTED(&(iui_segmented_t){
                .labels = k_filters, .count = 3u, .active = app->ex_mc_filter,
                .a11y_label = "Filter open applications",
                .on_change = ex_mc_on_filter_change, .ud = app,
            });
            for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
                ex_mc_app_click_t *cu = (ex_mc_app_click_t *)iui_scope_alloc(ctx, sizeof(ex_mc_app_click_t));
                if (!cu) continue;
                cu->app = app;
                cu->idx = (int32_t)i;
                char a11y[96];
                snprintf(a11y, sizeof(a11y), "Select %s for GPU and CPU routing", k_mc_apps[i].name);

                iui_node_t card = iui_build_box(ctx, &(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.38f),
                                .pad = iui_pad_xy_rem(0.75f, 0.58f), .w = iui_pct(100.0f),
                                .min_h = iui_rem(4.0f), .cursor = IUI_CURSOR_POINTER },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.50f },
                    .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = a11y,
                });
                IUI_INTO(card) {
                    IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                          .gap = iui_rem(0.40f), .w = iui_pct(100.0f) }) {
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.40f), .align_y = IUI_CENTER }) {
                            IUI_ICON(k_mc_apps[i].icon, &(iui_icon_spec_t){ .size_rem = 0.85f, .fg_tok = IUI_TOK_ACCENT_FG });
                            IUI_TEXT(k_mc_apps[i].name, &(iui_text_t){
                                .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY,
                                .overflow = IUI_TEXT_ELLIPSIS, .non_selectable = true,
                            });
                        }
                        IUI_TEXT(k_mc_apps[i].mem_str, &(iui_text_t){
                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY,
                            .monospace = true, .no_shrink = true, .non_selectable = true,
                        });
                    }
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.32f), .wrap = true, .align_y = IUI_CENTER }) {
                        ex_mc_mount_tag_pill(ctx, "Direct Bypass", &rt->app_tag_status[i], &rt->app_tag_status_txt[i]);
                        ex_mc_mount_tag_pill(ctx, "Gaming GPU",    &rt->app_tag_gpu[i],    &rt->app_tag_gpu_txt[i]);
                        ex_mc_mount_tag_pill(ctx, "Group 1",       &rt->app_tag_ccd[i],    &rt->app_tag_ccd_txt[i]);
                    }
                }
                iui_a11y_set_states(ctx, card, IUI_A11Y_STATE_FOCUSABLE, true);
                iui_node_on(ctx, card, IUI_EV_CLICK,    false, ex_mc_on_app_click, cu);
                iui_node_on(ctx, card, IUI_EV_KEY_DOWN, false, ex_mc_on_app_key,   cu);
                rt->app_cards[i] = card;
            }
        }
    }
}

static void ex_mc_mount_gpu_col(iui_ctx_t *ctx, site_app_t *app, ex_mc_rt_t *rt, bool stretch_center) {
    IUI_MOUNT(ctx, iui_builder_parent(ctx)) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.60f), .w = iui_pct(100.0f),
                        .h = stretch_center ? iui_pct(100.0f) : iui_auto(),
                        .align_y = stretch_center ? IUI_CENTER : IUI_START },
        }) {
            IUI_TEXT("GRAPHICS", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY });
            /* RTX 5060 */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.38f), .pad = iui_pad_xy_rem(0.72f, 0.62f),
                            .w = iui_pct(100.0f) },
                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f, .radius_rem = 0.50f },
            }) {
                IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .gap = iui_rem(0.30f), .wrap = true, .w = iui_pct(100.0f) }) {
                    IUI_TEXT("RTX 5060", &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY });
                    IUI_BADGE(&(iui_badge_t){ .text = "Gaming", .tone = IUI_TONE_SUCCESS });
                }
                IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .gap = iui_rem(0.25f), .wrap = true, .w = iui_pct(100.0f) }) {
                    IUI_TEXT("VRAM", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY });
                    IUI_TEXT_BIND(app->ex_mc_rtx_vram, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .monospace = true, .fixed_box = true });
                }
                rt->bar_rtx = ex_mc_mount_bar(ctx);
                IUI_ROW(&(iui_row_t){ .align_x = IUI_END, .w = iui_pct(100.0f) }) {
                    IUI_TEXT_BIND(app->ex_mc_rtx_stats, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .monospace = true, .fixed_box = true });
                }
            }
            /* Radeon 610M */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.38f), .pad = iui_pad_xy_rem(0.72f, 0.62f),
                            .w = iui_pct(100.0f) },
                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f, .radius_rem = 0.50f },
            }) {
                IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .gap = iui_rem(0.30f), .wrap = true, .w = iui_pct(100.0f) }) {
                    IUI_TEXT("Radeon 610M", &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY });
                    IUI_BADGE(&(iui_badge_t){ .text = "Integrated", .tone = IUI_TONE_ACCENT });
                }
                IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .gap = iui_rem(0.25f), .wrap = true, .w = iui_pct(100.0f) }) {
                    IUI_TEXT("VRAM", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY });
                    IUI_TEXT_BIND(app->ex_mc_apu_vram, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .monospace = true, .fixed_box = true });
                }
                rt->bar_apu = ex_mc_mount_bar(ctx);
                IUI_ROW(&(iui_row_t){ .align_x = IUI_END, .w = iui_pct(100.0f) }) {
                    IUI_TEXT_BIND(app->ex_mc_apu_stats, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .monospace = true, .fixed_box = true });
                }
            }
        }
    }
}

static void ex_mc_mount_monitors_col(iui_ctx_t *ctx, ex_mc_rt_t *rt, bool stretch_center) {
    IUI_MOUNT(ctx, iui_builder_parent(ctx)) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.60f), .w = iui_pct(100.0f),
                        .h = stretch_center ? iui_pct(100.0f) : iui_auto(),
                        .align_y = stretch_center ? IUI_CENTER : IUI_START },
        }) {
            IUI_TEXT("MONITORS", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY });
            /* DISP-EXT-1 */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.32f), .pad = iui_pad_xy_rem(0.68f, 0.58f),
                            .w = iui_pct(100.0f) },
                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f, .radius_rem = 0.50f },
            }) {
                IUI_TEXT("DISP-EXT-1", &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY });
                IUI_TEXT("2560x1440  144Hz", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .monospace = true, .wrap = true });
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.30f), .wrap = true, .align_y = IUI_CENTER }) {
                    IUI_BADGE(&(iui_badge_t){ .text = "VRR", .tone = IUI_TONE_SUCCESS });
                    ex_mc_mount_tag_pill(ctx, "Direct Bypass", &rt->mon_bypass_pill, &rt->mon_bypass_txt);
                }
            }
            /* DISP-INT-1 */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.32f), .pad = iui_pad_xy_rem(0.68f, 0.58f),
                            .w = iui_pct(100.0f) },
                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f, .radius_rem = 0.50f },
            }) {
                IUI_TEXT("DISP-INT-1", &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY });
                IUI_TEXT("2560x1600  165Hz", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .monospace = true, .wrap = true });
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.30f), .wrap = true }) {
                    IUI_BADGE(&(iui_badge_t){ .text = "1.25x", .tone = IUI_TONE_ACCENT });
                }
            }
        }
    }
}

static void ex_mc_mount_overview_and_smooth(iui_ctx_t *ctx, site_app_t *app, ex_mc_rt_t *rt, bool docked_rail) {
    static const char *const k_gpu_opts[2] = { "Gaming GPU", "Integrated" };
    static const char *const k_ccd_opts[3] = { "Group 1", "Group 2", "Auto" };
    (void)docked_rail;

    IUI_MOUNT(ctx, iui_builder_parent(ctx)) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .align_y = IUI_START,
                        .gap = iui_rem(0.90f), .w = iui_pct(100.0f) },
        }) {
            /* Top: SYSTEM OVERVIEW + Selected App Routing Inspector */
            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.62f), .w = iui_pct(100.0f) }) {
                IUI_TEXT("SYSTEM OVERVIEW", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY });

                /* Callout 1: Direct Bypass Active */
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.25f), .pad = iui_pad_xy_rem(0.75f, 0.65f),
                                .w = iui_pct(100.0f), .no_shrink = true },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.50f },
                }) {
                    rt->ov_bypass_box = iui_builder_parent(ctx);
                    rt->ov_bypass_title = IUI_TEXT_BIND(app->ex_mc_bypass_title, &(iui_text_t){
                        .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_SUCCESS_FG, .wrap = true,
                    });
                    IUI_TEXT_BIND(app->ex_mc_bypass_desc, &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
                    });
                }

                /* Callout 2: N Apps Saving Gaming GPU */
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.25f), .pad = iui_pad_xy_rem(0.75f, 0.65f),
                                .w = iui_pct(100.0f), .no_shrink = true },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.50f },
                }) {
                    rt->ov_saving_box = iui_builder_parent(ctx);
                    rt->ov_saving_title = IUI_TEXT_BIND(app->ex_mc_saving_title, &(iui_text_t){
                        .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true,
                    });
                    IUI_TEXT_BIND(app->ex_mc_saving_desc, &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
                    });
                }

                /* Live App Routing Inspector */
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.50f), .pad = iui_pad_xy_rem(0.75f, 0.68f),
                                .w = iui_pct(100.0f), .no_shrink = true },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_STRONG,
                                .border_w = 1.0f, .radius_rem = 0.50f },
                    .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Selected app GPU and CPU routing inspector",
                }) {
                    IUI_TEXT("APP ROUTING", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY });
                    IUI_TEXT_BIND(app->ex_mc_insp_name, &(iui_text_t){
                        .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                    });
                    IUI_TEXT_BIND(app->ex_mc_insp_meta, &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .monospace = true, .wrap = true,
                    });

                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.22f), .w = iui_pct(100.0f) }) {
                        IUI_TEXT("GPU Affinity", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY });
                        IUI_SEGMENTED(&(iui_segmented_t){
                            .labels = k_gpu_opts, .count = 2u, .active = app->ex_mc_gpu_sel,
                            .a11y_label = "Assign app GPU affinity",
                            .on_change = ex_mc_on_gpu_change, .ud = app,
                        });
                    }
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.22f), .w = iui_pct(100.0f) }) {
                        IUI_TEXT("CPU Core Group", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY });
                        IUI_SEGMENTED(&(iui_segmented_t){
                            .labels = k_ccd_opts, .count = 3u, .active = app->ex_mc_ccd_sel,
                            .a11y_label = "Assign app CPU core group",
                            .on_change = ex_mc_on_ccd_change, .ud = app,
                        });
                    }
                }
            }

            /* Bottom: FRAME SMOOTHNESS */
            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.32f), .w = iui_pct(100.0f) }) {
                IUI_TEXT("FRAME SMOOTHNESS", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY });
                IUI_TEXT_BIND(app->ex_mc_smooth_stats, &(iui_text_t){
                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .monospace = true, .wrap = true,
                });
                IUI_BOX(&(iui_box_t){
                    .layout = { .w = iui_pct(100.0f), .h = iui_rem(3.6f), .pad = iui_pad_xy_rem(0.30f, 0.25f),
                                .clip_overflow = true },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.45f },
                }) {
                    iui_node_t wave = iui_node_create(ctx, IUI_NODE_VECTOR);
                    iui_node_append(ctx, iui_builder_parent(ctx), wave);
                    iui_layout_in_t wli = iui_layout_in_default();
                    wli.width  = iui_pct(100.0f);
                    wli.height = iui_pct(100.0f);
                    iui_node_set_layout(ctx, wave, &wli);
                    iui_node_set_pointer_events(ctx, wave, IUI_PE_NONE);
                    rt->smooth_wave = wave;
                }
            }
        }
    }
}

static void ex_mc_mount_legend(iui_ctx_t *ctx, ex_mc_rt_t *rt) {
    IUI_MOUNT(ctx, iui_builder_parent(ctx)) {
        IUI_ROW(&(iui_row_t){ .gap = iui_rem(1.10f), .wrap = true, .align_y = IUI_CENTER, .w = iui_pct(100.0f) }) {
            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .align_y = IUI_CENTER }) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .w = iui_rem(0.46f), .h = iui_rem(0.46f), .no_shrink = true },
                    .style  = { .bg_tok = IUI_TOK_DANGER_FG, .radius_rem = 0.25f },
                }) { rt->leg_dot_bypass = iui_builder_parent(ctx); }
                IUI_TEXT("Game / Direct Bypass", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY });
            }
            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .align_y = IUI_CENTER }) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .w = iui_rem(0.46f), .h = iui_rem(0.46f), .no_shrink = true },
                    .style  = { .bg_tok = IUI_TOK_SUCCESS_FG, .radius_rem = 0.25f },
                }) { rt->leg_dot_dgpu = iui_builder_parent(ctx); }
                IUI_TEXT("Gaming GPU", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY });
            }
            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .align_y = IUI_CENTER }) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .w = iui_rem(0.46f), .h = iui_rem(0.46f), .no_shrink = true },
                    .style  = { .bg_tok = IUI_TOK_ACCENT, .radius_rem = 0.25f },
                }) { rt->leg_dot_apu = iui_builder_parent(ctx); }
                IUI_TEXT("Integrated GPU", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY });
            }
            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .align_y = IUI_CENTER }) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .w = iui_rem(0.75f), .h = iui_rem(0.18f), .no_shrink = true },
                    .style  = { .bg_tok = IUI_TOK_WARNING_FG, .radius_rem = 0.10f },
                }) { rt->leg_dot_cross = iui_builder_parent(ctx); }
                IUI_TEXT("Cross-GPU Offload", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY });
            }
        }
    }
}

static iui_node_t ex_mc_add_abs_vec(iui_ctx_t *ctx, iui_node_t parent) {
    iui_node_t v = iui_node_create(ctx, IUI_NODE_VECTOR);
    iui_node_append(ctx, parent, v);
    iui_layout_in_t li = iui_layout_in_default();
    li.pos     = IUI_POS_ABSOLUTE;
    li.inset_x = iui_px(0.0f);
    li.inset_y = iui_px(0.0f);
    li.width   = iui_pct(100.0f);
    li.height  = iui_pct(100.0f);
    iui_node_set_layout(ctx, v, &li);
    iui_node_set_pointer_events(ctx, v, IUI_PE_NONE);
    return v;
}

static void ex_mount_multicast(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ex_cleanup_all_timers(app);
    ex_mc_recompute_signals(ctx, app);

    float win_w = 1280.0f, win_h = 800.0f;
    iui_win_size(ctx, app->win, &win_w, &win_h);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    iui_bp_t bp = iui_breakpoint(tok, win_w);
    float avail_rem = win_w / (tok && tok->rem_px > 1.0f ? tok->rem_px : 16.0f);
    bool wide_desktop = (bp >= IUI_BP_XL && avail_rem >= 68.0f);
    bool compact = (bp <= IUI_BP_SM);

    ex_mc_rt_t *rt = (ex_mc_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(ex_mc_rt_t));
    if (!rt) return;
    rt->app = app;

    IUI_MOUNT(ctx, parent) {
        /* Full-Bleed Multicast Root Shell (zero outer page card wrapper!) */
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .fill = true, .w = iui_pct(100.0f), .h = iui_grow(1.0f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
            .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Hardware Topology Control Center",
        }) {
            /* ── Top Chrome Bar ── */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                            .wrap = true, .gap = iui_rem(0.55f),
                            .pad = compact ? iui_pad_xy_rem(0.65f, 0.45f) : iui_pad_xy_rem(1.05f, 0.52f),
                            .w = iui_pct(100.0f), .no_shrink = true },
                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f },
                .role   = IUI_A11Y_ROLE_TOOLBAR, .a11y_label = "Hardware topology scanout controls",
            }) {
                /* Left: Emblem + HARDWARE TOPOLOGY + hardware telemetry */
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.65f), .align_y = IUI_CENTER }) {
                    IUI_BOX(&(iui_box_t){
                        .layout = { .w = iui_rem(2.05f), .h = iui_rem(2.05f),
                                    .align_x = IUI_CENTER, .align_y = IUI_CENTER, .no_shrink = true },
                        .style  = { .bg_tok = IUI_TOK_SURFACE_TINTED, .border_tok = IUI_TOK_BORDER_STRONG,
                                    .border_w = 1.0f, .radius_rem = 0.45f },
                    }) {
                        IUI_ICON(IUI_ICON_LAYERS, &(iui_icon_spec_t){ .size_rem = 1.05f, .fg_tok = IUI_TOK_ACCENT_FG });
                    }
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.08f) }) {
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_y = IUI_CENTER, .wrap = true }) {
                            iui_node_t h1 = IUI_TEXT("HARDWARE TOPOLOGY", &(iui_text_t){
                                .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                            });
                            iui_a11y_set_role(ctx, h1, IUI_A11Y_ROLE_HEADING);
                            iui_a11y_set_heading_level(ctx, h1, 1u);
                            IUI_BADGE(&(iui_badge_t){ .text = "Live Graph", .tone = IUI_TONE_ACCENT });
                        }
                        IUI_TEXT("AMD Ryzen 9 8940HX  -  32 threads  -  6.1 / 14.7 GiB RAM", &(iui_text_t){
                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .monospace = true, .wrap = true,
                        });
                    }
                }

                /* Right: Clean Hardware Scanout Toggle & Reset */
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.40f), .wrap = true, .align_y = IUI_CENTER }) {
                    rt->pill_bypass = ex_mc_mount_chrome_pill(ctx, app, IUI_ICON_ZAP, NULL,
                                                              app->ex_mc_bypass_pill,
                                                              "Toggle Direct Bypass scanout mode",
                                                              ex_mc_on_toggle_bypass, &rt->pill_bypass_txt);
                    rt->pill_reset  = ex_mc_mount_chrome_pill(ctx, app, IUI_ICON_SLIDERS, "Reset Routing", IUI_SIG_NULL,
                                                              "Reset all GPU and CPU topology assignments",
                                                              ex_mc_on_reset_topology, &rt->pill_reset_txt);
                }
            }

            /* ── Main Full-Bleed Workspace ── */
            if (wide_desktop) {
                float rail_rem = 17.5f;
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_ROW, .w = iui_pct(100.0f), .h = iui_grow(1.0f),
                                .clip_overflow = true },
                }) {
                    /* Left + Center: 4-Column Connected Topology Stage + Bottom Legend */
                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_COL, .align_y = IUI_SPACE_BETWEEN,
                                    .gap = iui_rem(0.55f), .pad = iui_pad_xy_rem(0.90f, 0.78f),
                                    .w = iui_grow(1.0f), .h = iui_pct(100.0f),
                                    .scroll_y = true, .auto_gutter = true },
                    }) {
                        /* 7-Track Connected Topology Grid (4 hardware columns + 3 Bezier ribbon channels) */
                        IUI_GRID(&(iui_grid_t){
                            .cols = "minmax(9.4rem, 0.72fr) 1.55rem minmax(12.8rem, 1.48fr) 2.05rem minmax(11.6rem, 0.98fr) 1.55rem minmax(9.8rem, 0.84fr)",
                            .gap_x = iui_px(0.0f), .gap_y = iui_rem(0.45f),
                        }) {
                            /* Col 1: Processor & Memory */
                            ex_mc_mount_proc_col(ctx, app, rt, true);

                            /* Channel 1: CPU -> Apps Purple Bezier Ribbons */
                            IUI_BOX(&(iui_box_t){ .layout = { .w = iui_pct(100.0f), .h = iui_pct(100.0f) } }) {
                                rt->rib_cpu_purple = ex_mc_add_abs_vec(ctx, iui_builder_parent(ctx));
                            }

                            /* Col 2: Open Apps */
                            ex_mc_mount_apps_col(ctx, app, rt, true);

                            /* Channel 2: Apps -> Graphics Multi-Color Bezier Ribbons */
                            IUI_BOX(&(iui_box_t){ .layout = { .w = iui_pct(100.0f), .h = iui_pct(100.0f) } }) {
                                iui_node_t ch = iui_builder_parent(ctx);
                                rt->rib_gpu_cyan    = ex_mc_add_abs_vec(ctx, ch);
                                rt->rib_gpu_amber   = ex_mc_add_abs_vec(ctx, ch);
                                rt->rib_gpu_green   = ex_mc_add_abs_vec(ctx, ch);
                                rt->rib_gpu_crimson = ex_mc_add_abs_vec(ctx, ch);
                            }

                            /* Col 3: Graphics */
                            ex_mc_mount_gpu_col(ctx, app, rt, true);

                            /* Channel 3: Graphics -> Monitors Solid & Dashed Bezier Ribbons */
                            IUI_BOX(&(iui_box_t){ .layout = { .w = iui_pct(100.0f), .h = iui_pct(100.0f) } }) {
                                iui_node_t ch = iui_builder_parent(ctx);
                                rt->rib_mon_cross = ex_mc_add_abs_vec(ctx, ch);
                                rt->rib_mon_apu   = ex_mc_add_abs_vec(ctx, ch);
                                rt->rib_mon_dgpu  = ex_mc_add_abs_vec(ctx, ch);
                            }

                            /* Col 4: Monitors */
                            ex_mc_mount_monitors_col(ctx, rt, true);
                        }

                        /* Bottom Legend Strip */
                        ex_mc_mount_legend(ctx, rt);
                    }

                    /* Docked Right Column: SYSTEM OVERVIEW + App Routing Inspector + FRAME SMOOTHNESS */
                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_COL, .w = iui_rem(rail_rem), .h = iui_pct(100.0f),
                                    .pad = iui_pad_xy_rem(0.85f, 0.78f),
                                    .no_shrink = true, .scroll_y = true, .auto_gutter = true },
                        .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                    .border_w = 1.0f },
                    }) {
                        ex_mc_mount_overview_and_smooth(ctx, app, rt, true);
                    }
                }
            } else {
                /* Responsive Compact / Half-Screen Stack (310px .. 1040px@20px) */
                IUI_SCROLL(&(iui_scroll_t){
                    .scroll_y = true, .fill = true,
                    .pad = compact ? iui_pad_xy_rem(0.65f, 0.65f) : iui_pad_xy_rem(0.95f, 0.85f),
                }) {
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.95f), .w = iui_pct(100.0f) }) {
                        IUI_GRID(&(iui_grid_t){
                            .cols = compact ? "1fr" : "1.25fr 1fr",
                            .gap  = iui_rem(0.85f),
                        }) {
                            ex_mc_mount_apps_col(ctx, app, rt, false);
                            ex_mc_mount_overview_and_smooth(ctx, app, rt, false);
                        }
                        IUI_GRID(&(iui_grid_t){
                            .cols = compact ? "1fr" : "repeat(auto-fit, minmax(13.5rem, 1fr))",
                            .gap  = iui_rem(0.75f),
                        }) {
                            ex_mc_mount_gpu_col(ctx, app, rt, false);
                            ex_mc_mount_monitors_col(ctx, rt, false);
                            ex_mc_mount_proc_col(ctx, app, rt, false);
                        }
                        ex_mc_mount_legend(ctx, rt);
                    }
                }
            }
        }
    }

    (void)iui_effect_create(ctx, ex_mc_sync_effect, rt);
}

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
        "Midnight Crystal Reverie", "Nocturne Ensemble", "Ignite Sessions Vol. II", "Opus 256k", 268.0f,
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

static iui_rgba_t ex_swamp_track_accent(const iui_theme_t *th, int32_t ti) {
    switch (ti) {
        case 0:  return iui_rgba_mix(th->crimson, th->accent, 0.45f);
        case 1:  return th->amber;
        case 2:  return ex_col_cyan(th);
        case 3:  return th->crimson;
        default: return iui_rgba_mix(th->accent, th->purple, 0.40f);
    }
}

static iui_rgba_t ex_swamp_track_secondary(const iui_theme_t *th, int32_t ti) {
    switch (ti) {
        case 0:  return th->amber;
        case 1:  return th->crimson;
        case 2:  return th->purple;
        case 3:  return th->purple;
        default: return th->amber;
    }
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

static void ex_swamp_compute_cur_time(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t ti = iui_sig_get_i32(ctx, app->ex_swamp_track);
    if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
    float pos = iui_clampf(iui_sig_get_f32(ctx, app->ex_swamp_pos_sec), 0.0f, k_swamp_tracks[ti].dur_sec);
    iui_str_fmt(out, "%d:%02d", (int)pos / 60, (int)pos % 60);
}

static void ex_swamp_compute_dur_time(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t ti = iui_sig_get_i32(ctx, app->ex_swamp_track);
    if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
    float dur = k_swamp_tracks[ti].dur_sec;
    iui_str_fmt(out, "%d:%02d", (int)dur / 60, (int)dur % 60);
}

static void ex_swamp_compute_vol_txt(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int pct = (int)(iui_clampf(iui_sig_get_f32(ctx, app->ex_swamp_vol), 0.0f, 1.0f) * 100.0f + 0.5f);
    iui_str_fmt(out, "%d%%", pct);
}

static void ex_swamp_compute_viz_txt(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t m = iui_sig_get_i32(ctx, app->ex_swamp_viz_mode);
    static const char *const k_vnames[4] = { "Spectrum", "Waveform", "Radial", "Off" };
    iui_str_buf_set_cstr(out, (m >= 0 && m < 4) ? k_vnames[m] : "Spectrum");
}

static void ex_swamp_compute_sleep_txt(iui_ctx_t *ctx, iui_str_buf_t *out, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t si = iui_sig_get_i32(ctx, app->ex_swamp_sleep_idx);
    static const char *const k_smsg[4] = {
        "Sleep timer inactive - playback continues indefinitely.",
        "Playback will fade out and pause in 15 minutes.",
        "Playback will fade out and pause in 30 minutes.",
        "Playback will fade out and pause in 60 minutes.",
    };
    iui_str_buf_set_cstr(out, (si >= 0 && si < 4) ? k_smsg[si] : k_smsg[0]);
}

static void ex_swamp_select_track(iui_ctx_t *ctx, site_app_t *app, int32_t next_idx) {
    if (next_idx < 0) next_idx = (int32_t)EX_SWAMP_TRACK_COUNT - 1;
    if ((uint32_t)next_idx >= EX_SWAMP_TRACK_COUNT) next_idx = 0;
    IUI_BATCH(ctx) {
        iui_sig_set_i32(ctx, app->ex_swamp_track, next_idx);
        iui_sig_set_f32(ctx, app->ex_swamp_pos_sec, (next_idx == 0) ? 114.0f : 32.0f);
    }
}

static void ex_swamp_on_play_toggle(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    bool next = !iui_sig_get_bool(ev->ctx, app->ex_swamp_playing);
    iui_sig_set_bool(ev->ctx, app->ex_swamp_playing, next);
}

static void ex_swamp_on_prev(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ex_swamp_select_track(ev->ctx, app, iui_sig_get_i32(ev->ctx, app->ex_swamp_track) - 1);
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

static void ex_swamp_on_cycle_stage_viz(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t cur = iui_sig_get_i32(ev->ctx, app->ex_swamp_viz_mode);
    iui_sig_set_i32(ev->ctx, app->ex_swamp_viz_mode, (cur >= 3) ? 0 : ((cur + 1) % 3));
}

static void ex_swamp_on_toggle_coverflow(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_sig_set_bool(ev->ctx, app->ex_swamp_coverflow, !iui_sig_get_bool(ev->ctx, app->ex_swamp_coverflow));
}

static void ex_swamp_on_quick_actions(iui_ev_t *ev, void *ud) {
    (void)ev;
    site_app_t *app = (site_app_t *)ud;
    if (app && app->palette) iui_palette_open(app->palette);
}

static void ex_swamp_on_like(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t cur = iui_sig_get_i32(ev->ctx, app->ex_swamp_liked);
    iui_sig_set_i32(ev->ctx, app->ex_swamp_liked, cur == 1 ? 0 : 1);
}

static void ex_swamp_on_dislike(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t cur = iui_sig_get_i32(ev->ctx, app->ex_swamp_liked);
    iui_sig_set_i32(ev->ctx, app->ex_swamp_liked, cur == -1 ? 0 : -1);
}

typedef struct {
    site_app_t *app;
    int32_t     idx;
} ex_swamp_idx_ud_t;

static void ex_swamp_on_disc_click(iui_ev_t *ev, void *ud) {
    ex_swamp_idx_ud_t *du = (ex_swamp_idx_ud_t *)ud;
    if (!du || !du->app) return;
    ex_swamp_select_track(ev->ctx, du->app, du->idx);
}

static void ex_swamp_on_disc_key(iui_ev_t *ev, void *ud) {
    ex_swamp_idx_ud_t *du = (ex_swamp_idx_ud_t *)ud;
    if (!du || !du->app) return;
    if (ev->key == IUI_KEY_ENTER || ev->key == IUI_KEY_SPACE) {
        ex_swamp_select_track(ev->ctx, du->app, du->idx);
        ev->prevent_default = true;
    }
}

static void ex_swamp_on_drawer_toggle(iui_ev_t *ev, void *ud) {
    ex_swamp_idx_ud_t *du = (ex_swamp_idx_ud_t *)ud;
    if (!du || !du->app) return;
    int32_t cur = iui_sig_get_i32(ev->ctx, du->app->ex_swamp_drawer);
    iui_sig_set_i32(ev->ctx, du->app->ex_swamp_drawer, cur == du->idx ? 0 : du->idx);
}

static void ex_swamp_on_drawer_close(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_sig_set_i32(ev->ctx, app->ex_swamp_drawer, 0);
}

static void ex_swamp_on_wheel_slot_click(iui_ev_t *ev, void *ud) {
    ex_swamp_idx_ud_t *du = (ex_swamp_idx_ud_t *)ud;
    if (!du || !du->app) return;
    int32_t cur = iui_sig_get_i32(ev->ctx, du->app->ex_swamp_track);
    int32_t target = (cur + (du->idx - 2) + (int32_t)EX_SWAMP_TRACK_COUNT) % (int32_t)EX_SWAMP_TRACK_COUNT;
    ex_swamp_select_track(ev->ctx, du->app, target);
}

static void ex_swamp_on_wheel_slot_key(iui_ev_t *ev, void *ud) {
    ex_swamp_idx_ud_t *du = (ex_swamp_idx_ud_t *)ud;
    if (!du || !du->app) return;
    if (ev->key == IUI_KEY_ENTER || ev->key == IUI_KEY_SPACE) {
        int32_t cur = iui_sig_get_i32(ev->ctx, du->app->ex_swamp_track);
        int32_t target = (cur + (du->idx - 2) + (int32_t)EX_SWAMP_TRACK_COUNT) % (int32_t)EX_SWAMP_TRACK_COUNT;
        ex_swamp_select_track(ev->ctx, du->app, target);
        ev->prevent_default = true;
    }
}

/* Bespoke multi-layered 2D vector album art generator (5 distinct moods, zero duplicate triangles!) */
static void ex_swamp_draw_art_layers(iui_ctx_t *ctx, int32_t style,
                                     iui_node_t l0, iui_node_t l1, iui_node_t l2,
                                     const iui_theme_t *th) {
    iui_rgba_t acc  = ex_swamp_track_accent(th, style);
    iui_rgba_t sec  = ex_swamp_track_secondary(th, style);
    iui_rgba_t dark = th->is_dark ? th->bg : iui_rgba_mix(th->bg_dark, th->fg, 0.72f);
    iui_rgba_t hi   = th->is_dark ? th->fg_bright : th->bg_card;
    iui_rgba_t none = iui_rgba(0.0f, 0.0f, 0.0f, 0.0f);

    iui_path_t p0, p1, p2;
    iui_path_init(&p0, iui_alloc_default());
    iui_path_init(&p1, iui_alloc_default());
    iui_path_init(&p2, iui_alloc_default());

    if (style == 0) {
        /* Nocturnal Skyline & Reflective Horizon */
        iui_path_circle(&p0, 78.0f, 34.0f, 22.0f);
        iui_path_rounded_rect(&p0, 6.0f, 48.0f, 16.0f, 34.0f, 2.0f);
        iui_path_rounded_rect(&p0, 26.0f, 32.0f, 18.0f, 50.0f, 2.0f);
        iui_path_rounded_rect(&p0, 48.0f, 42.0f, 14.0f, 40.0f, 2.0f);
        iui_path_rounded_rect(&p0, 96.0f, 38.0f, 18.0f, 44.0f, 2.0f);
        /* Twilight water/asphalt horizon plane */
        iui_path_move_to(&p1, 0.0f, 80.0f);  iui_path_line_to(&p1, 120.0f, 80.0f);
        iui_path_line_to(&p1, 120.0f, 120.0f); iui_path_line_to(&p1, 0.0f, 120.0f);
        iui_path_close(&p1);
        /* Crisp shimmering water reflection streaks & skyline beacons */
        iui_path_rounded_rect(&p2, 22.0f, 88.0f, 56.0f, 3.0f, 1.5f);
        iui_path_rounded_rect(&p2, 46.0f, 96.0f, 48.0f, 2.8f, 1.4f);
        iui_path_rounded_rect(&p2, 16.0f, 105.0f, 34.0f, 2.5f, 1.2f);
        iui_path_rounded_rect(&p2, 64.0f, 109.0f, 38.0f, 2.5f, 1.2f);
        iui_path_circle(&p2, 78.0f, 34.0f, 11.0f);
    } else if (style == 1) {
        /* Amber Vinyl Rings */
        iui_path_circle(&p0, 60.0f, 60.0f, 48.0f);
        iui_path_circle(&p1, 60.0f, 60.0f, 36.0f);
        iui_path_circle(&p1, 60.0f, 60.0f, 24.0f);
        iui_path_circle(&p2, 60.0f, 60.0f, 12.0f);
        iui_path_circle(&p2, 60.0f, 60.0f, 3.5f);
    } else if (style == 2) {
        /* Deep Oceanic Rings */
        iui_path_circle(&p0, 60.0f, 68.0f, 44.0f);
        iui_path_circle(&p0, 60.0f, 68.0f, 28.0f);
        for (int w = 0; w < 3; w++) {
            float y = 28.0f + (float)w * 26.0f;
            iui_path_move_to(&p1, 8.0f, y);
            iui_path_cubic_to(&p1, 36.0f, y - 14.0f, 84.0f, y + 14.0f, 112.0f, y);
        }
        iui_path_circle(&p2, 60.0f, 68.0f, 9.0f);
        iui_path_circle(&p2, 34.0f, 38.0f, 5.0f);
    } else if (style == 3) {
        /* Crimson Prism */
        iui_path_move_to(&p0, 60.0f, 16.0f);
        iui_path_line_to(&p0, 104.0f, 96.0f);
        iui_path_line_to(&p0, 16.0f, 96.0f);
        iui_path_close(&p0);
        iui_path_move_to(&p1, 8.0f, 64.0f);   iui_path_line_to(&p1, 44.0f, 58.0f);
        iui_path_move_to(&p1, 76.0f, 54.0f);  iui_path_line_to(&p1, 114.0f, 38.0f);
        iui_path_move_to(&p1, 78.0f, 62.0f);  iui_path_line_to(&p1, 114.0f, 64.0f);
        iui_path_move_to(&p1, 80.0f, 70.0f);  iui_path_line_to(&p1, 114.0f, 88.0f);
        iui_path_circle(&p2, 60.0f, 62.0f, 10.0f);
    } else {
        /* Sunset Synthwave Horizon */
        iui_path_circle(&p0, 60.0f, 48.0f, 30.0f);
        for (int g = 0; g < 4; g++) {
            float y = 76.0f + (float)g * 11.0f;
            iui_path_move_to(&p1, 4.0f, y);
            iui_path_line_to(&p1, 116.0f, y);
        }
        for (int k = -2; k <= 2; k++) {
            iui_path_move_to(&p1, 60.0f + (float)k * 10.0f, 76.0f);
            iui_path_line_to(&p1, 60.0f + (float)k * 28.0f, 116.0f);
        }
        iui_path_rounded_rect(&p2, 28.0f, 50.0f, 64.0f, 4.0f, 2.0f);
        iui_path_rounded_rect(&p2, 34.0f, 60.0f, 52.0f, 4.0f, 2.0f);
    }

    if (iui_node_is_alive(ctx, l0)) {
        iui_node_set_vector(ctx, l0, p0.cmds, p0.count, iui_rgba_a(acc, 0.72f), iui_rgba_a(sec, 0.60f), 1.8f);
        iui_node_set_vector_viewbox(ctx, l0, 120.0f, 120.0f);
    }
    if (iui_node_is_alive(ctx, l1)) {
        bool stroke_only = (style == 1 || style == 2 || style == 3 || style == 4);
        iui_node_set_vector(ctx, l1, p1.cmds, p1.count,
                            stroke_only ? none : iui_rgba_a(dark, 0.85f),
                            iui_rgba_a(sec, 0.88f), 2.2f);
        iui_node_set_vector_viewbox(ctx, l1, 120.0f, 120.0f);
    }
    if (iui_node_is_alive(ctx, l2)) {
        iui_node_set_vector(ctx, l2, p2.cmds, p2.count, iui_rgba_a(hi, 0.90f), iui_rgba_a(acc, 0.92f), 1.5f);
        iui_node_set_vector_viewbox(ctx, l2, 120.0f, 120.0f);
    }

    iui_path_free(&p0);
    iui_path_free(&p1);
    iui_path_free(&p2);
}

/* Tactile Scrubber & Volume Drag Handlers (0 layout passes!) */
typedef struct {
    site_app_t *app;
    iui_node_t  track_node;
    bool        is_volume;
    bool        dragging;
} ex_swamp_scrub_rt_t;

static void ex_swamp_scrub_apply_x(iui_ctx_t *ctx, ex_swamp_scrub_rt_t *sr, float px) {
    iui_rect_t r = iui_node_rect(ctx, sr->track_node);
    if (r.w <= 1.0f) return;
    float frac = iui_clampf((px - r.x) / r.w, 0.0f, 1.0f);
    if (sr->is_volume) {
        iui_sig_set_f32(ctx, sr->app->ex_swamp_vol, frac);
    } else {
        int32_t ti = iui_sig_get_i32(ctx, sr->app->ex_swamp_track);
        if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
        iui_sig_set_f32(ctx, sr->app->ex_swamp_pos_sec, frac * k_swamp_tracks[ti].dur_sec);
    }
}

static void ex_swamp_scrub_down(iui_ev_t *ev, void *ud) {
    ex_swamp_scrub_rt_t *sr = (ex_swamp_scrub_rt_t *)ud;
    sr->dragging = true;
    iui_pointer_capture(ev->ctx, sr->track_node);
    ex_swamp_scrub_apply_x(ev->ctx, sr, ev->x);
}

static void ex_swamp_scrub_move(iui_ev_t *ev, void *ud) {
    ex_swamp_scrub_rt_t *sr = (ex_swamp_scrub_rt_t *)ud;
    if (!sr->dragging) return;
    ex_swamp_scrub_apply_x(ev->ctx, sr, ev->x);
}

static void ex_swamp_scrub_up(iui_ev_t *ev, void *ud) {
    ex_swamp_scrub_rt_t *sr = (ex_swamp_scrub_rt_t *)ud;
    if (!sr->dragging) return;
    sr->dragging = false;
    iui_pointer_release(ev->ctx);
}

static void ex_swamp_scrub_key(iui_ev_t *ev, void *ud) {
    ex_swamp_scrub_rt_t *sr = (ex_swamp_scrub_rt_t *)ud;
    if (sr->is_volume) {
        float v = iui_sig_get_f32(ev->ctx, sr->app->ex_swamp_vol);
        if (ev->key == IUI_KEY_LEFT)       v = iui_clampf(v - 0.05f, 0.0f, 1.0f);
        else if (ev->key == IUI_KEY_RIGHT) v = iui_clampf(v + 0.05f, 0.0f, 1.0f);
        else return;
        iui_sig_set_f32(ev->ctx, sr->app->ex_swamp_vol, v);
        ev->prevent_default = true;
    } else {
        int32_t ti = iui_sig_get_i32(ev->ctx, sr->app->ex_swamp_track);
        if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
        float dur = k_swamp_tracks[ti].dur_sec;
        float pos = iui_sig_get_f32(ev->ctx, sr->app->ex_swamp_pos_sec);
        if (ev->key == IUI_KEY_LEFT)       pos = iui_clampf(pos - 10.0f, 0.0f, dur);
        else if (ev->key == IUI_KEY_RIGHT) pos = iui_clampf(pos + 10.0f, 0.0f, dur);
        else if (ev->key == IUI_KEY_HOME)  pos = 0.0f;
        else if (ev->key == IUI_KEY_END)   pos = dur;
        else return;
        iui_sig_set_f32(ev->ctx, sr->app->ex_swamp_pos_sec, pos);
        ev->prevent_default = true;
    }
}

typedef struct {
    site_app_t     *app;
    iui_node_t      canvas;
    iui_shader_t    viz_shader;
    site_viz_sim_t  sim;
    int32_t         last_sim_track;
    float           play_pos_sec;
    int             last_disp_sec;
    iui_node_t      ambient_shader;
    iui_node_t      cd_stage;
    iui_node_t      showcase_stage;
    iui_node_t      showcase_shader;
    iui_node_t      radial_disc, radial_l0, radial_l1, radial_l2;
    iui_node_t      art_box, art_l0, art_l1, art_l2;
    iui_node_t      disc_btns[EX_SWAMP_TRACK_COUNT];
    iui_node_t      disc_l0[EX_SWAMP_TRACK_COUNT];
    iui_node_t      disc_l1[EX_SWAMP_TRACK_COUNT];
    iui_node_t      disc_l2[EX_SWAMP_TRACK_COUNT];
    iui_node_t      seek_fill, seek_thumb;
    iui_node_t      vol_fill, vol_thumb, speaker_vec;
    iui_node_t      play_btn, play_glyph;
    iui_node_t      shuffle_btn, prev_btn, next_btn, repeat_btn, like_btn, dislike_btn;
    iui_node_t      cf_btn, quick_btn;
    iui_node_t      codec_pill, codec_txt, offline_pill, offline_txt;
    iui_node_t      dock_btns[5];
    iui_node_t      dock_txts[5];
} ex_swamp_rt_t;

static void ex_swamp_push_shader_uniforms(iui_ctx_t *ctx, ex_swamp_rt_t *rt,
                                          int32_t ti, int32_t vmode, int32_t stage_mode) {
    const iui_theme_t *th = iui_ctx_theme(ctx);
    if (!th || !rt) return;
    iui_rgba_t acc = ex_swamp_track_accent(th, ti);
    bool viz_on = (vmode >= 0 && vmode < 3);
    int  mode_eff = viz_on ? vmode : 0;

    if (iui_node_is_alive(ctx, rt->ambient_shader)) {
        float amb_alpha = (stage_mode == 1)
                        ? (th->is_dark ? 0.14f : 0.08f)
                        : (th->is_dark ? 0.36f : 0.24f);
        float p[IUI_SHADER_MAX_PARAMS];
        site_viz_pack_params(&rt->sim, mode_eff, false, 0.42f, 1.0f,
                             true, acc, amb_alpha, 0.20f, p);
        iui_shader_canvas_set_params(ctx, rt->ambient_shader, p, IUI_SHADER_MAX_PARAMS);
        iui_node_set_opacity(ctx, rt->ambient_shader, viz_on ? 1.0f : 0.0f);
    }

    if (iui_node_is_alive(ctx, rt->showcase_shader)) {
        float p[IUI_SHADER_MAX_PARAMS];
        site_viz_pack_params(&rt->sim, mode_eff, true, 0.50f, 1.0f,
                             true, acc, viz_on ? 0.96f : 0.16f, 0.24f, p);
        iui_shader_canvas_set_params(ctx, rt->showcase_shader, p, IUI_SHADER_MAX_PARAMS);
    }

    if (stage_mode == 1 && vmode == 2 && iui_node_is_alive(ctx, rt->radial_disc)) {
        iui_style_t st = *iui_node_get_style(ctx, rt->radial_disc);
        st.has_transform     = true;
        st.transform         = iui_affine_identity();
        st.transform.rot_rad = rt->sim.radial_angle * 0.55f;
        iui_node_set_style(ctx, rt->radial_disc, &st);
    }
}

static void ex_swamp_on_frame(iui_ctx_t *ctx, double now_ms, double dt_sec, void *ud) {
    (void)now_ms;
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    if (!rt || !rt->app) return;
    site_app_t *app = rt->app;
    if (!iui_sig_get_bool(ctx, app->ex_swamp_playing)) return;

    int32_t ti = iui_sig_get_i32(ctx, app->ex_swamp_track);
    if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
    int32_t vmode      = iui_sig_get_i32(ctx, app->ex_swamp_viz_mode);
    int32_t stage_mode = iui_sig_get_i32(ctx, app->ex_swamp_stage_mode);

    /* Advance Swampbox dt-normalized GPU visualizer physics (0 layout passes!) */
    site_viz_step(&rt->sim, dt_sec, ti, 1.0f, 1.0f);
    ex_swamp_push_shader_uniforms(ctx, rt, ti, vmode, stage_mode);

    /* Smooth paint-only playback scrub progression (layout_passes_delta == 0!) */
    float dur = k_swamp_tracks[ti].dur_sec;
    rt->play_pos_sec += (float)dt_sec;
    if (rt->play_pos_sec >= dur) {
        if (iui_sig_get_bool(ctx, app->ex_swamp_repeat)) {
            rt->play_pos_sec = 0.0f;
            rt->last_disp_sec = -1;
            iui_sig_set_f32(ctx, app->ex_swamp_pos_sec, 0.0f);
        } else {
            int32_t nxt = iui_sig_get_bool(ctx, app->ex_swamp_shuffle)
                ? (ti + 2) % (int32_t)EX_SWAMP_TRACK_COUNT
                : (ti + 1) % (int32_t)EX_SWAMP_TRACK_COUNT;
            ex_swamp_select_track(ctx, app, nxt);
            rt->play_pos_sec  = (nxt == 0) ? 114.0f : 32.0f;
            rt->last_disp_sec = (int)rt->play_pos_sec;
        }
        return;
    }

    float sfrac = iui_clampf(dur > 0.0f ? rt->play_pos_sec / dur : 0.0f, 0.0f, 1.0f);
    const iui_theme_t  *th  = iui_ctx_theme(ctx);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    if (th && tok) {
        iui_rgba_t bar_col = iui_wcag_adapt_fg(ex_swamp_track_accent(th, ti), tok->surface_base, th, 3.2f);
        ex_mc_set_bar_paint(ctx, rt->seek_fill, sfrac, bar_col);
        if (iui_node_is_alive(ctx, rt->seek_thumb)) {
            iui_style_t st = *iui_node_get_style(ctx, rt->seek_thumb);
            st.use_paint_slide = true;
            st.paint_slide_x   = sfrac;
            iui_node_set_style(ctx, rt->seek_thumb, &st);
        }
    }
    int disp_sec = (int)rt->play_pos_sec;
    if (disp_sec != rt->last_disp_sec) {
        rt->last_disp_sec = disp_sec;
        iui_sig_set_f32(ctx, app->ex_swamp_pos_sec, rt->play_pos_sec);
    }
}

static void ex_swamp_on_root_key(iui_ev_t *ev, void *ud) {
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    if (!rt || !rt->app) return;
    site_app_t *app = rt->app;
    if (ev->key == IUI_KEY_ESCAPE && !ev->stop_propagation && !ev->prevent_default) {
        int32_t drw = iui_sig_get_i32(ev->ctx, app->ex_swamp_drawer);
        if (drw >= 1 && drw <= 5) {
            iui_sig_set_i32(ev->ctx, app->ex_swamp_drawer, 0);
            if (iui_node_is_alive(ev->ctx, rt->dock_btns[drw - 1])) {
                iui_focus_set(ev->ctx, rt->dock_btns[drw - 1]);
            }
            ev->stop_propagation = true;
            ev->prevent_default  = true;
        }
    }
}

static void ex_swamp_sync_effect(iui_ctx_t *ctx, void *ud) {
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    if (!rt || !rt->app) return;
    site_app_t *app = rt->app;

    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    int32_t ti     = iui_sig_get_i32(ctx, app->ex_swamp_track);
    if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
    bool    play   = iui_sig_get_bool(ctx, app->ex_swamp_playing);
    float   pos    = iui_sig_get_f32(ctx, app->ex_swamp_pos_sec);
    float   vol    = iui_sig_get_f32(ctx, app->ex_swamp_vol);
    bool    shuf   = iui_sig_get_bool(ctx, app->ex_swamp_shuffle);
    bool    rep    = iui_sig_get_bool(ctx, app->ex_swamp_repeat);
    int32_t liked  = iui_sig_get_i32(ctx, app->ex_swamp_liked);
    int32_t vmode  = iui_sig_get_i32(ctx, app->ex_swamp_viz_mode);
    int32_t smode  = iui_sig_get_i32(ctx, app->ex_swamp_stage_mode);
    bool    cf     = iui_sig_get_bool(ctx, app->ex_swamp_coverflow);
    int32_t drw    = iui_sig_get_i32(ctx, app->ex_swamp_drawer);

    if (fabsf(pos - rt->play_pos_sec) > 0.75f || !play) {
        rt->play_pos_sec  = pos;
        rt->last_disp_sec = (int)pos;
    }
    if (!play && ti != rt->last_sim_track) {
        rt->last_sim_track = ti;
        site_viz_init_frozen_pose(&rt->sim, ti, 1.0f);
    }

    const iui_theme_t  *th  = iui_ctx_theme(ctx);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    if (!th || !tok) return;

    iui_rgba_t acc  = ex_swamp_track_accent(th, ti);
    iui_rgba_t sec  = ex_swamp_track_secondary(th, ti);
    iui_rgba_t none = iui_rgba(0.0f, 0.0f, 0.0f, 0.0f);

    /* 1. Full-bleed atmospheric radial backdrop gradient */
    iui_rgba_t eff_canvas_bg = iui_rgba_mix(tok->surface_base, acc, th->is_dark ? 0.30f : 0.14f);
    if (iui_node_is_alive(ctx, rt->canvas)) {
        iui_style_t st = *iui_node_get_style(ctx, rt->canvas);
        st.bg_kind         = IUI_BG_RADIAL_GRAD;
        st.grad_angle_deg  = 160.0f;
        st.grad_stop_count = 3u;
        st.grad_stops[0]   = (iui_grad_stop_t){ eff_canvas_bg, 0.0f };
        st.grad_stops[1]   = (iui_grad_stop_t){
            iui_rgba_mix(tok->surface_base, sec, th->is_dark ? 0.14f : 0.06f), 0.55f
        };
        st.grad_stops[2]   = (iui_grad_stop_t){ tok->surface_base, 1.0f };
        iui_node_set_style(ctx, rt->canvas, &st);
    }

    /* 2. Real Custom GPU Audio Visualizer (Ambient Backdrop + Showcase Stage + Radial Disc) */
    if (iui_node_is_alive(ctx, rt->cd_stage)) {
        iui_layout_in_t li = *iui_node_get_layout(ctx, rt->cd_stage);
        iui_display_t want = (smode == 0) ? IUI_DISPLAY_FLEX : IUI_DISPLAY_NONE;
        if (li.display != want) { li.display = want; iui_node_set_layout(ctx, rt->cd_stage, &li); }
    }
    if (iui_node_is_alive(ctx, rt->showcase_stage)) {
        iui_layout_in_t li = *iui_node_get_layout(ctx, rt->showcase_stage);
        iui_display_t want = (smode == 1) ? IUI_DISPLAY_FLEX : IUI_DISPLAY_NONE;
        if (li.display != want) { li.display = want; iui_node_set_layout(ctx, rt->showcase_stage, &li); }
    }
    if (iui_node_is_alive(ctx, rt->radial_disc)) {
        bool show_rad = (smode == 1 && vmode == 2);
        iui_layout_in_t li = *iui_node_get_layout(ctx, rt->radial_disc);
        iui_display_t want = show_rad ? IUI_DISPLAY_FLEX : IUI_DISPLAY_NONE;
        if (li.display != want) { li.display = want; iui_node_set_layout(ctx, rt->radial_disc, &li); }
        iui_style_t st = *iui_node_get_style(ctx, rt->radial_disc);
        st.bg_kind         = IUI_BG_LINEAR_GRAD;
        st.grad_angle_deg  = 135.0f;
        st.grad_stop_count = 3u;
        st.grad_stops[0]   = (iui_grad_stop_t){ iui_rgba_mix(th->bg_card, acc, 0.58f), 0.0f };
        st.grad_stops[1]   = (iui_grad_stop_t){ iui_rgba_mix(th->bg_dark, sec, 0.36f), 0.58f };
        st.grad_stops[2]   = (iui_grad_stop_t){ th->bg, 1.0f };
        st.border_tok      = IUI_TOK_NONE;
        st.border_color    = iui_rgba_a(tok->fg_primary, th->is_dark ? 0.32f : 0.24f);
        st.border_w        = 1.5f;
        iui_node_set_style(ctx, rt->radial_disc, &st);
        ex_swamp_draw_art_layers(ctx, ti, rt->radial_l0, rt->radial_l1, rt->radial_l2, th);
    }
    ex_swamp_push_shader_uniforms(ctx, rt, ti, vmode, smode);

    /* 3. Main Floating Album Cover Art & 5-Disc CD Wheel / Cover Flow */
    if (iui_node_is_alive(ctx, rt->art_box)) {
        iui_style_t st = *iui_node_get_style(ctx, rt->art_box);
        st.bg_kind         = IUI_BG_LINEAR_GRAD;
        st.grad_angle_deg  = 135.0f;
        st.grad_stop_count = 3u;
        st.grad_stops[0]   = (iui_grad_stop_t){ iui_rgba_mix(th->bg_card, acc, 0.58f), 0.0f };
        st.grad_stops[1]   = (iui_grad_stop_t){ iui_rgba_mix(th->bg_dark, sec, 0.36f), 0.58f };
        st.grad_stops[2]   = (iui_grad_stop_t){ th->bg, 1.0f };
        st.border_tok      = IUI_TOK_NONE;
        st.border_color    = iui_rgba_a(tok->fg_primary, th->is_dark ? 0.24f : 0.20f);
        st.border_w        = 1.0f;
        iui_node_set_style(ctx, rt->art_box, &st);
    }
    ex_swamp_draw_art_layers(ctx, ti, rt->art_l0, rt->art_l1, rt->art_l2, th);

    /* 3b. Rotating 5-Disc CD Wheel / Cover Flow (active track ALWAYS centered at slot 2!) */
    for (uint32_t slot = 0u; slot < EX_SWAMP_TRACK_COUNT; slot++) {
        int32_t d = (ti + ((int32_t)slot - 2) + (int32_t)EX_SWAMP_TRACK_COUNT) % (int32_t)EX_SWAMP_TRACK_COUNT;
        bool active = (slot == 2u);
        if (iui_node_is_alive(ctx, rt->disc_btns[slot])) {
            iui_rgba_t da = ex_swamp_track_accent(th, d);
            iui_style_t st = *iui_node_get_style(ctx, rt->disc_btns[slot]);
            st.bg_kind      = IUI_BG_SOLID;
            st.bg_tok       = IUI_TOK_NONE;
            st.bg_color     = iui_rgba_mix(tok->surface_card, da, 0.35f);
            st.border_tok   = IUI_TOK_NONE;
            st.border_color = active
                ? iui_wcag_adapt_fg(acc, eff_canvas_bg, th, 4.0f)
                : iui_wcag_adapt_fg(tok->border_strong, eff_canvas_bg, th, 3.8f);
            st.border_w     = active ? 2.5f : 1.0f;
            float rpx       = cf ? iui_rem_px(tok, 0.45f) : iui_rem_px(tok, 2.0f);
            st.radius       = iui_radii_all(rpx);
            st.opacity      = 1.0f;
            st.elev         = active ? IUI_ELEV_2 : IUI_ELEV_0;
            iui_node_set_style(ctx, rt->disc_btns[slot], &st);
            iui_a11y_set_states(ctx, rt->disc_btns[slot], IUI_A11Y_STATE_SELECTED, active);
        }
        ex_swamp_draw_art_layers(ctx, d, rt->disc_l0[slot], rt->disc_l1[slot], rt->disc_l2[slot], th);
    }

    /* Speaker vector icon */
    if (iui_node_is_alive(ctx, rt->speaker_vec)) {
        iui_path_t sp;
        iui_path_init(&sp, iui_alloc_default());
        iui_path_move_to(&sp, 3.0f, 9.0f);
        iui_path_line_to(&sp, 7.5f, 9.0f);
        iui_path_line_to(&sp, 13.0f, 4.5f);
        iui_path_line_to(&sp, 13.0f, 19.5f);
        iui_path_line_to(&sp, 7.5f, 15.0f);
        iui_path_line_to(&sp, 3.0f, 15.0f);
        iui_path_close(&sp);
        iui_path_arc(&sp, 13.5f, 12.0f, 4.2f, -0.78f, 0.78f, true);
        iui_path_arc(&sp, 13.5f, 12.0f, 7.2f, -0.82f, 0.82f, true);
        iui_node_set_vector(ctx, rt->speaker_vec, sp.cmds, sp.count,
                            none, tok->fg_secondary, 1.8f);
        iui_node_set_vector_viewbox(ctx, rt->speaker_vec, 24.0f, 24.0f);
        iui_path_free(&sp);
    }

    /* 4. Seek Scrubber & Volume Rail (paint-only!) */
    float dur   = k_swamp_tracks[ti].dur_sec;
    float sfrac = iui_clampf(dur > 0.0f ? pos / dur : 0.0f, 0.0f, 1.0f);
    float vfrac = iui_clampf(vol, 0.0f, 1.0f);
    iui_rgba_t bar_col = iui_wcag_adapt_fg(acc, tok->surface_base, th, 3.2f);
    ex_mc_set_bar_paint(ctx, rt->seek_fill, sfrac, bar_col);
    ex_mc_set_bar_paint(ctx, rt->vol_fill,  vfrac, bar_col);
    if (iui_node_is_alive(ctx, rt->seek_thumb)) {
        iui_style_t st = *iui_node_get_style(ctx, rt->seek_thumb);
        st.use_paint_slide = true;
        st.paint_slide_x   = sfrac;
        st.bg_kind         = IUI_BG_SOLID;
        st.bg_tok          = IUI_TOK_NONE;
        st.bg_color        = tok->fg_primary;
        iui_node_set_style(ctx, rt->seek_thumb, &st);
    }
    if (iui_node_is_alive(ctx, rt->vol_thumb)) {
        iui_style_t st = *iui_node_get_style(ctx, rt->vol_thumb);
        st.use_paint_slide = true;
        st.paint_slide_x   = vfrac;
        st.bg_kind         = IUI_BG_SOLID;
        st.bg_tok          = IUI_TOK_NONE;
        st.bg_color        = tok->fg_primary;
        iui_node_set_style(ctx, rt->vol_thumb, &st);
    }

    /* 5. Codec & OFFLINE Badges */
    ex_mc_style_tag(ctx, rt->codec_pill,   rt->codec_txt,   th, tok, acc, NULL, true);
    ex_mc_style_tag(ctx, rt->offline_pill, rt->offline_txt, th, tok, th->green, NULL, true);

    /* 6. Bold Circular Accent Play/Pause Button & Transport Toggles */
    if (iui_node_is_alive(ctx, rt->play_btn)) {
        iui_rgba_t pbg = iui_wcag_adapt_fg(acc, tok->surface_base, th, 3.2f);
        iui_style_t st = *iui_node_get_style(ctx, rt->play_btn);
        st.bg_kind      = IUI_BG_SOLID;
        st.bg_tok       = IUI_TOK_NONE;
        st.bg_color     = pbg;
        st.border_tok   = IUI_TOK_NONE;
        st.border_color = pbg;
        st.border_w     = 1.0f;
        iui_node_set_style(ctx, rt->play_btn, &st);
        if (iui_node_is_alive(ctx, rt->play_glyph)) {
            iui_rgba_t on_p = iui_wcag_on_color(pbg);
            iui_path_t gp;
            iui_path_init(&gp, iui_alloc_default());
            if (play) {
                iui_path_rounded_rect(&gp, 6.0f, 5.0f, 4.0f, 14.0f, 1.2f);
                iui_path_rounded_rect(&gp, 14.0f, 5.0f, 4.0f, 14.0f, 1.2f);
            } else {
                iui_path_move_to(&gp, 8.0f, 4.5f);
                iui_path_line_to(&gp, 19.5f, 12.0f);
                iui_path_line_to(&gp, 8.0f, 19.5f);
                iui_path_close(&gp);
            }
            iui_node_set_vector(ctx, rt->play_glyph, gp.cmds, gp.count, on_p, none, 0.0f);
            iui_node_set_vector_viewbox(ctx, rt->play_glyph, 24.0f, 24.0f);
            iui_path_free(&gp);
        }
        iui_a11y_set_states(ctx, rt->play_btn, IUI_A11Y_STATE_PRESSED, play);
    }

    ex_mc_style_chrome_pill(ctx, rt->shuffle_btn, IUI_NODE_NULL, th, tok, acc, shuf);
    ex_mc_style_chrome_pill(ctx, rt->prev_btn,    IUI_NODE_NULL, th, tok, acc, false);
    ex_mc_style_chrome_pill(ctx, rt->next_btn,    IUI_NODE_NULL, th, tok, acc, false);
    ex_mc_style_chrome_pill(ctx, rt->repeat_btn,  IUI_NODE_NULL, th, tok, acc, rep);
    ex_mc_style_chrome_pill(ctx, rt->like_btn,    IUI_NODE_NULL, th, tok, acc, liked == 1);
    ex_mc_style_chrome_pill(ctx, rt->dislike_btn, IUI_NODE_NULL, th, tok, th->crimson, liked == -1);
    ex_mc_style_chrome_pill(ctx, rt->cf_btn,      IUI_NODE_NULL, th, tok, acc, cf);
    ex_mc_style_chrome_pill(ctx, rt->quick_btn,   IUI_NODE_NULL, th, tok, acc, false);

    /* 7. Bottom Frosted Utility Dock Buttons */
    for (uint32_t k = 0u; k < 5u; k++) {
        bool open = (drw == (int32_t)(k + 1u));
        ex_mc_style_chrome_pill(ctx, rt->dock_btns[k], rt->dock_txts[k], th, tok, acc, open);
    }
}

/* ---- Swampbox Frosted Utility Drawer Contents (EQ / Sleep / Output / Queue / Lyrics) ---- */

typedef struct {
    site_app_t *app;
    iui_node_t  eq_curve;
} ex_swamp_eq_rt_t;

static void ex_swamp_eq_curve_sync(iui_ctx_t *ctx, void *ud) {
    ex_swamp_eq_rt_t *rt = (ex_swamp_eq_rt_t *)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    float bass = iui_sig_get_f32(ctx, rt->app->ex_swamp_eq_bass);
    float mid  = iui_sig_get_f32(ctx, rt->app->ex_swamp_eq_mid);
    float treb = iui_sig_get_f32(ctx, rt->app->ex_swamp_eq_treble);
    int32_t ti = iui_sig_get_i32(ctx, rt->app->ex_swamp_track);
    if (!iui_node_is_alive(ctx, rt->eq_curve)) return;
    const iui_theme_t *th = iui_ctx_theme(ctx);
    iui_rgba_t acc = ex_swamp_track_accent(th, ti);

    iui_path_t p;
    iui_path_init(&p, iui_alloc_default());
    for (uint32_t i = 0u; i <= 36u; i++) {
        float u = (float)i / 36.0f;
        float x = u * 300.0f;
        float g_b = bass * expf(-((u - 0.14f) * (u - 0.14f)) / 0.032f);
        float g_m = mid  * expf(-((u - 0.50f) * (u - 0.50f)) / 0.048f);
        float g_t = treb * expf(-((u - 0.86f) * (u - 0.86f)) / 0.035f);
        float y   = iui_clampf(36.0f - (g_b + g_m + g_t) * 2.1f, 6.0f, 66.0f);
        if (i == 0u) iui_path_move_to(&p, x, y);
        else         iui_path_line_to(&p, x, y);
    }
    iui_node_set_vector(ctx, rt->eq_curve, p.cmds, p.count,
                        iui_rgba(0.0f, 0.0f, 0.0f, 0.0f),
                        iui_wcag_adapt_fg(acc, iui_ctx_tokens(ctx)->surface_card, th, 3.2f), 2.3f);
    iui_node_set_vector_viewbox(ctx, rt->eq_curve, 300.0f, 72.0f);
    iui_path_free(&p);
}

static void ex_swamp_eq_flat(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IUI_BATCH(ev->ctx) {
        iui_sig_set_f32(ev->ctx, app->ex_swamp_eq_bass, 0.0f);
        iui_sig_set_f32(ev->ctx, app->ex_swamp_eq_mid, 0.0f);
        iui_sig_set_f32(ev->ctx, app->ex_swamp_eq_treble, 0.0f);
    }
}

static void ex_swamp_eq_warm(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IUI_BATCH(ev->ctx) {
        iui_sig_set_f32(ev->ctx, app->ex_swamp_eq_bass, 4.5f);
        iui_sig_set_f32(ev->ctx, app->ex_swamp_eq_mid, 1.5f);
        iui_sig_set_f32(ev->ctx, app->ex_swamp_eq_treble, -2.0f);
    }
}

static void ex_swamp_eq_club(iui_ev_t *ev, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    IUI_BATCH(ev->ctx) {
        iui_sig_set_f32(ev->ctx, app->ex_swamp_eq_bass, 7.0f);
        iui_sig_set_f32(ev->ctx, app->ex_swamp_eq_mid, -2.0f);
        iui_sig_set_f32(ev->ctx, app->ex_swamp_eq_treble, 4.0f);
    }
}

typedef struct {
    site_app_t *app;
    float       seek_sec;
} ex_swamp_lyric_ud_t;

static void ex_swamp_on_lyric_click(iui_ev_t *ev, void *ud) {
    ex_swamp_lyric_ud_t *lu = (ex_swamp_lyric_ud_t *)ud;
    if (!lu || !lu->app) return;
    iui_sig_set_f32(ev->ctx, lu->app->ex_swamp_pos_sec, lu->seek_sec);
}

static void ex_swamp_mount_drawer_slot(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    int32_t drw = iui_sig_get_i32(ctx, app->ex_swamp_drawer);
    if (drw <= 0 || drw > 5) return;

    static const char *const k_titles[5] = {
        "3-Band Parametric EQ", "Sleep Timer", "Audio Output", "Play Queue", "Synced Lyrics"
    };
    static const char *const k_sleep_opts[4] = { "Off", "15m", "30m", "60m" };
    static const char *const k_out_opts[3] = {
        "PipeWire  -  USB DAC 24-bit", "HDMI Audio", "Built-in Speakers"
    };

    IUI_MOUNT(ctx, parent) {
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.55f),
                            .pad = iui_pad_xy_rem(0.95f, 0.72f),
                            .w = iui_pct(100.0f), .max_w = iui_rem(34.0f),
                            .max_h = iui_rem(14.5f), .scroll_y = true, .auto_gutter = true },
                .style  = { .bg_tok = IUI_TOK_SURFACE_POPOVER, .border_tok = IUI_TOK_BORDER_STRONG,
                            .border_w = 1.0f, .radius_rem = 0.72f, .elev = IUI_ELEV_2,
                            .backdrop_blur = 18.0f },
                .role   = IUI_A11Y_ROLE_REGION, .a11y_label = k_titles[drw - 1],
            }) {
            /* Drawer Header */
            IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .w = iui_pct(100.0f) }) {
                IUI_TEXT(k_titles[drw - 1], &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY });
                IUI_ICON_BUTTON(&(iui_icon_btn_t){
                    .icon = IUI_ICON_CLOSE, .a11y_label = "Close music player utility drawer",
                    .variant = IUI_BTN_GHOST, .on_click = ex_swamp_on_drawer_close, .ud = app,
                });
            }

            if (drw == 1) {
                /* EQ Drawer: Presets + Live Frequency Curve + 3-Band Sliders */
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.40f), .wrap = true }) {
                    IUI_BUTTON(&(iui_btn_t){ .label = "Flat", .a11y_label = "Set EQ preset Flat",
                                             .variant = IUI_BTN_SURFACE, .on_click = ex_swamp_eq_flat, .ud = app });
                    IUI_BUTTON(&(iui_btn_t){ .label = "Warm", .a11y_label = "Set EQ preset Warm",
                                             .variant = IUI_BTN_SURFACE, .on_click = ex_swamp_eq_warm, .ud = app });
                    IUI_BUTTON(&(iui_btn_t){ .label = "Club", .a11y_label = "Set EQ preset Club",
                                             .variant = IUI_BTN_SURFACE, .on_click = ex_swamp_eq_club, .ud = app });
                }
                IUI_BOX(&(iui_box_t){
                    .layout = { .w = iui_pct(100.0f), .h = iui_rem(4.2f), .pad = iui_pad_xy_rem(0.35f, 0.25f) },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.45f },
                }) {
                    ex_swamp_eq_rt_t *ert = (ex_swamp_eq_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(ex_swamp_eq_rt_t));
                    if (ert) {
                        ert->app = app;
                        ert->eq_curve = iui_node_create(ctx, IUI_NODE_VECTOR);
                        iui_node_append(ctx, iui_builder_parent(ctx), ert->eq_curve);
                        iui_layout_in_t li = iui_layout_in_default();
                        li.width = iui_pct(100.0f); li.height = iui_pct(100.0f);
                        iui_node_set_layout(ctx, ert->eq_curve, &li);
                        iui_node_set_pointer_events(ctx, ert->eq_curve, IUI_PE_NONE);
                        iui_effect_create(ctx, ex_swamp_eq_curve_sync, ert);
                    }
                }
                IUI_SLIDER(&(iui_slider_t){ .label = "Bass (60 Hz)",    .value = app->ex_swamp_eq_bass,   .min_val = -12.0f, .max_val = 12.0f, .step = 0.5f });
                IUI_SLIDER(&(iui_slider_t){ .label = "Mid (1 kHz)",     .value = app->ex_swamp_eq_mid,    .min_val = -12.0f, .max_val = 12.0f, .step = 0.5f });
                IUI_SLIDER(&(iui_slider_t){ .label = "Treble (12 kHz)", .value = app->ex_swamp_eq_treble, .min_val = -12.0f, .max_val = 12.0f, .step = 0.5f });
            } else if (drw == 2) {
                /* Sleep Timer Drawer */
                IUI_SEGMENTED(&(iui_segmented_t){
                    .labels = k_sleep_opts, .count = 4u, .active = app->ex_swamp_sleep_idx,
                    .a11y_label = "Sleep timer preset",
                });
                IUI_TEXT_BIND(app->ex_swamp_sleep_txt, &(iui_text_t){
                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
                });
            } else if (drw == 3) {
                /* Audio Output Drawer */
                IUI_RADIO_GROUP(&(iui_radio_group_t){
                    .options = k_out_opts, .count = 3u, .selected = app->ex_swamp_output_idx,
                    .a11y_label = "Audio output device",
                });
                IUI_TOGGLE_SWITCH(&(iui_switch_t){
                    .label = "Gapless Crossfade (4s)",
                    .checked = app->ex_swamp_crossfade,
                });
                IUI_TOGGLE_SWITCH(&(iui_switch_t){
                    .label = "ReplayGain Loudness Normalization",
                    .checked = app->ex_swamp_loudness,
                });
            } else if (drw == 4) {
                /* Play Queue Drawer */
                int32_t active_ti = iui_sig_get_i32(ctx, app->ex_swamp_track);
                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.32f), .w = iui_pct(100.0f) }) {
                    for (uint32_t qi = 0u; qi < EX_SWAMP_TRACK_COUNT; qi++) {
                        ex_swamp_idx_ud_t *qu = (ex_swamp_idx_ud_t *)iui_scope_alloc(ctx, sizeof(ex_swamp_idx_ud_t));
                        if (!qu) continue;
                        qu->app = app;
                        qu->idx = (int32_t)qi;
                        bool cur = ((int32_t)qi == active_ti);
                        char qdur[16], qa11y[96];
                        int dm = (int)k_swamp_tracks[qi].dur_sec / 60;
                        int ds = (int)k_swamp_tracks[qi].dur_sec % 60;
                        snprintf(qdur, sizeof(qdur), "%d:%02d", dm, ds);
                        snprintf(qa11y, sizeof(qa11y), "Play queued track %s", k_swamp_tracks[qi].title);

                        iui_node_t row = iui_build_box(ctx, &(iui_box_t){
                            .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                        .gap = iui_rem(0.50f), .pad = iui_pad_xy_rem(0.68f, 0.45f),
                                        .w = iui_pct(100.0f), .min_h = iui_rem(2.35f), .cursor = IUI_CURSOR_POINTER },
                            .style  = { .bg_tok = cur ? IUI_TOK_SURFACE_TINTED : IUI_TOK_SURFACE_CARD,
                                        .border_tok = cur ? IUI_TOK_ACCENT : IUI_TOK_BORDER_SUBTLE,
                                        .border_w = 1.0f, .radius_rem = 0.45f },
                            .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = qa11y,
                        });
                        IUI_INTO(row) {
                            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.06f) }) {
                                IUI_TEXT(k_swamp_tracks[qi].title, &(iui_text_t){
                                    .role = IUI_TYPE_SMALL, .fg_tok = cur ? IUI_TOK_ACCENT_FG : IUI_TOK_FG_PRIMARY,
                                    .overflow = IUI_TEXT_ELLIPSIS, .non_selectable = true,
                                });
                                IUI_TEXT(k_swamp_tracks[qi].artist, &(iui_text_t){
                                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY,
                                    .overflow = IUI_TEXT_ELLIPSIS, .non_selectable = true,
                                });
                            }
                            IUI_TEXT(qdur, &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY,
                                .monospace = true, .no_shrink = true, .non_selectable = true,
                            });
                        }
                        iui_a11y_set_states(ctx, row, IUI_A11Y_STATE_FOCUSABLE, true);
                        iui_node_on(ctx, row, IUI_EV_CLICK,    false, ex_swamp_on_disc_click, qu);
                        iui_node_on(ctx, row, IUI_EV_KEY_DOWN, false, ex_swamp_on_disc_key,   qu);
                    }
                }
            } else if (drw == 5) {
                /* Timed Lyrics Drawer (click any line to seek playback!) */
                int32_t ti = iui_sig_get_i32(ctx, app->ex_swamp_track);
                if (ti < 0 || (uint32_t)ti >= EX_SWAMP_TRACK_COUNT) ti = 0;
                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.30f), .w = iui_pct(100.0f) }) {
                    for (uint32_t li = 0u; li < 5u; li++) {
                        ex_swamp_lyric_ud_t *lu = (ex_swamp_lyric_ud_t *)iui_scope_alloc(ctx, sizeof(ex_swamp_lyric_ud_t));
                        if (!lu) continue;
                        lu->app      = app;
                        lu->seek_sec = k_swamp_tracks[ti].lyric_sec[li];
                        char la11y[96];
                        snprintf(la11y, sizeof(la11y), "Seek to lyric line %u", li + 1u);

                        iui_node_t lbtn = iui_build_box(ctx, &(iui_box_t){
                            .layout = { .pad = iui_pad_xy_rem(0.65f, 0.42f), .w = iui_pct(100.0f),
                                        .min_h = iui_rem(2.15f), .align_y = IUI_CENTER,
                                        .cursor = IUI_CURSOR_POINTER },
                            .style  = { .bg_tok = (li == 2u) ? IUI_TOK_SURFACE_TINTED : IUI_TOK_SURFACE_CARD,
                                        .border_tok = (li == 2u) ? IUI_TOK_ACCENT : IUI_TOK_BORDER_SUBTLE,
                                        .border_w = 1.0f, .radius_rem = 0.42f },
                            .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = la11y,
                        });
                        IUI_INTO(lbtn) {
                            IUI_TEXT(k_swamp_tracks[ti].lyrics[li], &(iui_text_t){
                                .role = IUI_TYPE_SMALL,
                                .fg_tok = (li == 2u) ? IUI_TOK_FG_PRIMARY : IUI_TOK_FG_SECONDARY,
                                .wrap = true, .non_selectable = true,
                            });
                        }
                        iui_a11y_set_states(ctx, lbtn, IUI_A11Y_STATE_FOCUSABLE, true);
                        iui_node_on(ctx, lbtn, IUI_EV_CLICK, false, ex_swamp_on_lyric_click, lu);
                    }
                }
            }
        }
    }
}

static void ex_swamp_mount_scrub_bar(iui_ctx_t *ctx, site_app_t *app, bool is_volume,
                                     const char *a11y_label, iui_node_t *out_fill, iui_node_t *out_thumb) {
    ex_swamp_scrub_rt_t *sr = (ex_swamp_scrub_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(ex_swamp_scrub_rt_t));
    if (!sr) return;
    sr->app       = app;
    sr->is_volume = is_volume;

    IUI_MOUNT(ctx, iui_builder_parent(ctx)) {
        iui_node_t hit = iui_build_box(ctx, &(iui_box_t){
            .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER, .w = is_volume ? iui_grow(1.0f) : iui_pct(100.0f),
                        .h = iui_rem(2.0f), .cursor = IUI_CURSOR_POINTER },
            .role   = IUI_A11Y_ROLE_SLIDER, .a11y_label = a11y_label,
        });
        sr->track_node = hit;
        IUI_INTO(hit) {
            /* Visual rail */
            iui_node_t rail = iui_build_box(ctx, &(iui_box_t){
                .layout = { .w = iui_pct(100.0f), .h = iui_rem(0.28f), .clip_overflow = true },
                .style  = { .bg_tok = IUI_TOK_BORDER_STRONG, .radius_rem = 0.16f },
            });
            iui_node_set_pointer_events(ctx, rail, IUI_PE_NONE);
            IUI_INTO(rail) {
                iui_node_t fl = iui_build_box(ctx, &(iui_box_t){
                    .layout = { .w = iui_pct(100.0f), .h = iui_pct(100.0f) },
                    .style  = { .bg_tok = IUI_TOK_ACCENT, .radius_rem = 0.16f },
                });
                iui_node_set_pointer_events(ctx, fl, IUI_PE_NONE);
                *out_fill = fl;
            }
            /* Paint-only sliding circular thumb */
            iui_node_t thm = iui_build_box(ctx, &(iui_box_t){
                .layout = { .w = iui_rem(0.82f), .h = iui_rem(0.82f) },
                .style  = { .bg_tok = IUI_TOK_FG_PRIMARY, .border_tok = IUI_TOK_BORDER_STRONG,
                            .border_w = 1.0f, .radius_rem = 0.45f, .elev = IUI_ELEV_1 },
            });
            {
                iui_layout_in_t tli = *iui_node_get_layout(ctx, thm);
                tli.pos     = IUI_POS_ABSOLUTE;
                tli.inset_x = iui_px(0.0f);
                tli.inset_y = iui_rem(0.59f);
                iui_node_set_layout(ctx, thm, &tli);
            }
            iui_node_set_pointer_events(ctx, thm, IUI_PE_NONE);
            *out_thumb = thm;
        }
        iui_a11y_set_states(ctx, hit, IUI_A11Y_STATE_FOCUSABLE, true);
        iui_node_on(ctx, hit, IUI_EV_POINTER_DOWN, false, ex_swamp_scrub_down, sr);
        iui_node_on(ctx, hit, IUI_EV_POINTER_MOVE, false, ex_swamp_scrub_move, sr);
        iui_node_on(ctx, hit, IUI_EV_POINTER_UP,   false, ex_swamp_scrub_up,   sr);
        iui_node_on(ctx, hit, IUI_EV_KEY_DOWN,     false, ex_swamp_scrub_key,  sr);
    }
}

static iui_node_t ex_swamp_round_icon_btn(iui_ctx_t *ctx, site_app_t *app, iui_icon_t icon,
                                          const char *a11y_label, iui_ev_fn on_click) {
    iui_node_t b = iui_build_box(ctx, &(iui_box_t){
        .layout = { .w = iui_rem(2.25f), .h = iui_rem(2.25f),
                    .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                    .no_shrink = true, .cursor = IUI_CURSOR_POINTER },
        .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_STRONG,
                    .border_w = 1.0f, .radius_rem = 1.15f },
        .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = a11y_label,
    });
    IUI_MOUNT(ctx, b) {
        IUI_ICON(icon, &(iui_icon_spec_t){ .size_rem = 0.90f, .fg_tok = IUI_TOK_FG_PRIMARY });
    }
    iui_a11y_set_states(ctx, b, IUI_A11Y_STATE_FOCUSABLE, true);
    iui_node_on(ctx, b, IUI_EV_CLICK, false, on_click, app);
    return b;
}

static void ex_mount_swampbox(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ex_cleanup_all_timers(app);

    float win_w = 1280.0f, win_h = 800.0f;
    iui_win_size(ctx, app->win, &win_w, &win_h);
    bool compact = (iui_breakpoint(iui_ctx_tokens(ctx), win_w) <= IUI_BP_SM);

    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(ex_swamp_rt_t));
    if (!rt) return;
    rt->app            = app;
    rt->viz_shader     = site_music_viz_register(ctx);
    rt->last_sim_track = iui_sig_get_i32(ctx, app->ex_swamp_track);
    rt->play_pos_sec   = iui_sig_get_f32(ctx, app->ex_swamp_pos_sec);
    rt->last_disp_sec  = (int)rt->play_pos_sec;
    site_viz_init_frozen_pose(&rt->sim, rt->last_sim_track, 1.0f);

    IUI_MOUNT(ctx, parent) {
        /* Full-Bleed Atmospheric Swampbox Canvas (zero outer Bootstrap card!) */
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .fill = true, .w = iui_pct(100.0f), .h = iui_grow(1.0f),
                        .clip_overflow = true },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
            .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Full-Bleed Desktop Music Player",
        }) {
            rt->canvas = iui_builder_parent(ctx);
            iui_node_on(ctx, iui_win_root(ctx, app->win), IUI_EV_KEY_DOWN, true, ex_swamp_on_root_key, rt);

            /* ── Layer 1: Full-Bleed GPU Ambient Audio Visualizer (IUI_SHADER_CANVAS, 0% idle when paused) ── */
            rt->ambient_shader = IUI_SHADER_CANVAS(&(iui_shader_canvas_spec_t){
                .shader      = rt->viz_shader,
                .position    = IUI_POS_ABSOLUTE,
                .inset_left  = iui_px(0.0f),
                .inset_top   = iui_px(0.0f),
                .w           = iui_pct(100.0f),
                .h           = iui_pct(100.0f),
                .z_index     = 0,
                .animate_sig = app->ex_swamp_playing,
                .on_frame    = ex_swamp_on_frame,
                .on_frame_ud = rt,
                .decorative  = true,
            });

            /* ── Layer 2a: Ultra-Slim Pinned Top Bar (Stage Switcher + GPU Visualizer Mode Selector) ── */
            IUI_ROW(&(iui_row_t){
                .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                .w = iui_pct(100.0f), .wrap = true, .gap = iui_rem(0.45f),
                .pad = compact ? iui_pad_xy_rem(0.65f, 0.45f) : iui_pad_xy_rem(1.25f, 0.62f),
            }) {
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_y = IUI_CENTER }) {
                    IUI_BOX(&(iui_box_t){
                        .layout = { .w = iui_rem(0.50f), .h = iui_rem(0.50f), .no_shrink = true },
                        .style  = { .bg_tok = IUI_TOK_ACCENT, .radius_rem = 0.25f },
                    }) {}
                    iui_node_t h1 = IUI_TEXT("MUSIC PLAYER", &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY,
                    });
                    iui_a11y_set_role(ctx, h1, IUI_A11Y_ROLE_HEADING);
                    iui_a11y_set_heading_level(ctx, h1, 1u);
                    IUI_TEXT_BIND(app->ex_swamp_viz_txt, &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .fixed_box = true,
                    });
                }
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.38f), .align_y = IUI_CENTER }) {
                    rt->cf_btn    = ex_swamp_round_icon_btn(ctx, app, IUI_ICON_LAYERS,
                                                            "Toggle CD Wheel and Cover Flow view",
                                                            ex_swamp_on_toggle_coverflow);
                    rt->quick_btn = ex_swamp_round_icon_btn(ctx, app, IUI_ICON_SPARKLES,
                                                            "Open music player quick actions",
                                                            ex_swamp_on_quick_actions);
                }
            }

            /* ── Layer 2b: Scrollable Centered Hero Stage (Controls, CD Wheel OR GPU Visualizer, Transport) ── */
            IUI_SCROLL(&(iui_scroll_t){
                .scroll_y = true, .fill = true,
                .pad = compact ? iui_pad_xy_rem(0.65f, 0.25f) : iui_pad_xy_rem(1.25f, 0.35f),
            }) {
                IUI_COL(&(iui_col_t){
                    .gap = iui_rem(compact ? 0.60f : 0.78f),
                    .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                    .w = iui_pct(100.0f),
                }) {
                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_COL, .align_x = IUI_CENTER,
                                    .gap = iui_rem(compact ? 0.58f : 0.74f),
                                    .w = iui_pct(100.0f), .max_w = iui_rem(38.0f),
                                    .pad = iui_pad_xy_rem(0.20f, compact ? 0.20f : 0.55f) },
                    }) {
                        /* Stage & GPU Visualizer Mode Controls (compact-safe inside scrollable hero) */
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_x = IUI_CENTER, .align_y = IUI_CENTER, .wrap = true }) {
                            static const char *const k_stage_lbls[2]   = { "CD Wheel", "Visualizer" };
                            static const char *const k_viz_wide[4]     = { "Spectrum", "Waveform", "Radial", "Off" };
                            static const char *const k_viz_compact[4]  = { "Spec", "Wave", "Radial", "Off" };
                            IUI_SEGMENTED(&(iui_segmented_t){
                                .labels = k_stage_lbls, .count = 2u, .active = app->ex_swamp_stage_mode,
                                .a11y_label = "Switch player stage between CD Wheel and GPU Visualizer",
                            });
                            IUI_SEGMENTED(&(iui_segmented_t){
                                .labels = compact ? k_viz_compact : k_viz_wide,
                                .count = 4u, .active = app->ex_swamp_viz_mode,
                                .a11y_label = "Select GPU visualizer mode (Spectrum, Waveform, Radial, Off)",
                            });
                        }
                        /* Stage Option A: Bespoke Album Cover Art + 5-Disc CD Wheel */
                        IUI_BOX(&(iui_box_t){
                            .layout = { .dir = IUI_DIR_COL, .align_x = IUI_CENTER,
                                        .gap = iui_rem(compact ? 0.58f : 0.74f),
                                        .w = iui_pct(100.0f) },
                        }) {
                            rt->cd_stage = iui_builder_parent(ctx);
                            float art_rem = compact ? 8.2f : 10.8f;
                            IUI_BOX(&(iui_box_t){
                                .layout = { .w = iui_rem(art_rem), .h = iui_rem(art_rem), .clip_overflow = true },
                                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_STRONG,
                                            .border_w = 1.0f, .radius_rem = 0.85f, .elev = IUI_ELEV_3 },
                            }) {
                                rt->art_box = iui_builder_parent(ctx);
                                rt->art_l0  = ex_mc_add_abs_vec(ctx, rt->art_box);
                                rt->art_l1  = ex_mc_add_abs_vec(ctx, rt->art_box);
                                rt->art_l2  = ex_mc_add_abs_vec(ctx, rt->art_box);
                            }

                            /* Interactive 5-Disc Rotating CD Wheel / Cover Flow Strip (slot 2 = active center!) */
                            IUI_ROW(&(iui_row_t){ .gap = iui_rem(compact ? 0.42f : 0.62f),
                                                  .align_x = IUI_CENTER, .align_y = IUI_CENTER, .wrap = true }) {
                                static const char *const k_slot_a11y[EX_SWAMP_TRACK_COUNT] = {
                                    "Select previous-2 disc in CD wheel",
                                    "Select previous disc in CD wheel",
                                    "Active center disc in CD wheel",
                                    "Select next disc in CD wheel",
                                    "Select next-2 disc in CD wheel",
                                };
                                for (uint32_t d = 0u; d < EX_SWAMP_TRACK_COUNT; d++) {
                                    ex_swamp_idx_ud_t *du = (ex_swamp_idx_ud_t *)iui_scope_alloc(ctx, sizeof(ex_swamp_idx_ud_t));
                                    if (!du) continue;
                                    du->app = app;
                                    du->idx = (int32_t)d;
                                    float drem = (d == 2u) ? 2.95f : ((d == 1u || d == 3u) ? 2.45f : 2.15f);
                                    iui_node_t db = iui_build_box(ctx, &(iui_box_t){
                                        .layout = { .w = iui_rem(drem), .h = iui_rem(drem),
                                                    .clip_overflow = true, .cursor = IUI_CURSOR_POINTER },
                                        .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_STRONG,
                                                    .border_w = 1.0f, .radius_rem = 1.50f },
                                        .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = k_slot_a11y[d],
                                    });
                                    rt->disc_btns[d] = db;
                                    rt->disc_l0[d]   = ex_mc_add_abs_vec(ctx, db);
                                    rt->disc_l1[d]   = ex_mc_add_abs_vec(ctx, db);
                                    rt->disc_l2[d]   = ex_mc_add_abs_vec(ctx, db);
                                    iui_a11y_set_states(ctx, db, IUI_A11Y_STATE_FOCUSABLE, true);
                                    iui_node_on(ctx, db, IUI_EV_CLICK,    false, ex_swamp_on_wheel_slot_click, du);
                                    iui_node_on(ctx, db, IUI_EV_KEY_DOWN, false, ex_swamp_on_wheel_slot_key,   du);
                                }
                            }
                        }

                        /* Stage Option B: Swampbox Showcase GPU Visualizer Stage (click to cycle modes!) */
                        IUI_BOX(&(iui_box_t){
                            .layout = { .dir = IUI_DIR_COL, .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                                        .w = iui_pct(100.0f), .max_w = iui_rem(34.0f),
                                        .h = iui_rem(compact ? 11.5f : 14.2f),
                                        .clip_overflow = true },
                            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_STRONG,
                                        .border_w = 1.0f, .radius_rem = 0.90f, .elev = IUI_ELEV_2,
                                        .backdrop_blur = 14.0f },
                        }) {
                            rt->showcase_stage = iui_builder_parent(ctx);
                            rt->showcase_shader = IUI_SHADER_CANVAS(&(iui_shader_canvas_spec_t){
                                .shader      = rt->viz_shader,
                                .position    = IUI_POS_ABSOLUTE,
                                .inset_left  = iui_px(0.0f),
                                .inset_top   = iui_px(0.0f),
                                .w           = iui_pct(100.0f),
                                .h           = iui_pct(100.0f),
                                .radius_rem  = 0.85f,
                                .a11y_label  = "Showcase GPU Audio Visualizer (click to cycle Spectrum, Waveform, Radial)",
                                .on_click    = ex_swamp_on_cycle_stage_viz,
                                .on_click_ud = app,
                            });

                            /* Centered spinning circular album art inside Radial Celestial Corona */
                            float disc_rem = compact ? 4.8f : 6.2f;
                            IUI_BOX(&(iui_box_t){
                                .layout = { .w = iui_rem(disc_rem), .h = iui_rem(disc_rem),
                                            .clip_overflow = true },
                                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_STRONG,
                                            .border_w = 1.5f, .radius_rem = disc_rem * 0.5f, .elev = IUI_ELEV_3 },
                            }) {
                                rt->radial_disc = iui_builder_parent(ctx);
                                iui_node_set_pointer_events(ctx, rt->radial_disc, IUI_PE_NONE);
                                rt->radial_l0 = ex_mc_add_abs_vec(ctx, rt->radial_disc);
                                rt->radial_l1 = ex_mc_add_abs_vec(ctx, rt->radial_disc);
                                rt->radial_l2 = ex_mc_add_abs_vec(ctx, rt->radial_disc);
                            }
                        }

                        /* Centered Track Title + Artist / Album */
                        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.18f), .align_x = IUI_CENTER, .w = iui_pct(100.0f) }) {
                            IUI_TEXT_BIND(app->ex_swamp_title_txt, &(iui_text_t){
                                .role = IUI_TYPE_H2, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true, .fixed_box = true,
                            });
                            IUI_TEXT_BIND(app->ex_swamp_artist_txt, &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true, .fixed_box = true,
                            });
                        }

                        /* Sleek Full-Width Interactive Seek Scrubber + Time & Codec/Offline Pills */
                        IUI_BOX(&(iui_box_t){
                            .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.26f),
                                        .w = iui_pct(100.0f), .max_w = iui_rem(34.0f) },
                        }) {
                            ex_swamp_mount_scrub_bar(ctx, app, false, "Playback seek scrubber",
                                                     &rt->seek_fill, &rt->seek_thumb);

                            IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                                  .gap = iui_rem(0.45f), .wrap = true, .w = iui_pct(100.0f) }) {
                                IUI_TEXT_BIND(app->ex_swamp_cur_txt, &(iui_text_t){
                                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY,
                                    .monospace = true, .fixed_box = true,
                                });
                                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .align_y = IUI_CENTER }) {
                                    IUI_BOX(&(iui_box_t){
                                        .layout = { .pad = iui_pad_xy_rem(0.50f, 0.16f), .align_y = IUI_CENTER },
                                        .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                                    .border_w = 1.0f, .radius_rem = 0.35f },
                                    }) {
                                        rt->codec_pill = iui_builder_parent(ctx);
                                        rt->codec_txt  = IUI_TEXT_BIND(app->ex_swamp_codec_txt, &(iui_text_t){
                                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .fixed_box = true,
                                        });
                                    }
                                    IUI_BOX(&(iui_box_t){
                                        .layout = { .pad = iui_pad_xy_rem(0.50f, 0.16f), .align_y = IUI_CENTER },
                                        .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                                    .border_w = 1.0f, .radius_rem = 0.35f },
                                    }) {
                                        rt->offline_pill = iui_builder_parent(ctx);
                                        rt->offline_txt  = IUI_TEXT("OFFLINE", &(iui_text_t){
                                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_SUCCESS_FG,
                                        });
                                    }
                                }
                                IUI_TEXT_BIND(app->ex_swamp_dur_txt, &(iui_text_t){
                                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY,
                                    .monospace = true, .fixed_box = true,
                                });
                            }
                        }

                        /* Centered Transport Controls (Shuffle | Prev | Circular Accent Play/Pause | Next | Repeat) */
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.75f), .align_x = IUI_CENTER, .align_y = IUI_CENTER, .wrap = true }) {
                            rt->shuffle_btn = ex_swamp_round_icon_btn(ctx, app, IUI_ICON_ZAP, "Toggle shuffle playback", ex_swamp_on_shuffle);
                            rt->prev_btn    = ex_swamp_round_icon_btn(ctx, app, IUI_ICON_CHEVRON_LEFT, "Previous track", ex_swamp_on_prev);

                            /* Bold Circular Accent Play / Pause Button */
                            iui_node_t pb = iui_build_box(ctx, &(iui_box_t){
                                .layout = { .w = iui_rem(3.05f), .h = iui_rem(3.05f),
                                            .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                                            .no_shrink = true, .cursor = IUI_CURSOR_POINTER },
                                .style  = { .bg_tok = IUI_TOK_ACCENT, .radius_rem = 1.55f, .elev = IUI_ELEV_2 },
                                .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = "Play or pause music playback",
                            });
                            IUI_INTO(pb) {
                                iui_node_t pg = iui_node_create(ctx, IUI_NODE_VECTOR);
                                iui_node_append(ctx, pb, pg);
                                iui_layout_in_t gli = iui_layout_in_default();
                                gli.width  = iui_rem(1.25f);
                                gli.height = iui_rem(1.25f);
                                iui_node_set_layout(ctx, pg, &gli);
                                iui_node_set_pointer_events(ctx, pg, IUI_PE_NONE);
                                rt->play_glyph = pg;
                            }
                            iui_a11y_set_states(ctx, pb, IUI_A11Y_STATE_FOCUSABLE, true);
                            iui_node_on(ctx, pb, IUI_EV_CLICK, false, ex_swamp_on_play_toggle, app);
                            rt->play_btn = pb;

                            rt->next_btn   = ex_swamp_round_icon_btn(ctx, app, IUI_ICON_CHEVRON_RIGHT, "Next track", ex_swamp_on_next);
                            rt->repeat_btn = ex_swamp_round_icon_btn(ctx, app, IUI_ICON_ARROW_RIGHT, "Toggle repeat track", ex_swamp_on_repeat);
                        }

                        /* Clean Volume & Like / Dislike Row */
                        IUI_BOX(&(iui_box_t){
                            .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER, .gap = iui_rem(0.60f),
                                        .w = iui_pct(100.0f), .max_w = iui_rem(34.0f) },
                        }) {
                            iui_node_t spk = iui_node_create(ctx, IUI_NODE_VECTOR);
                            iui_node_append(ctx, iui_builder_parent(ctx), spk);
                            iui_layout_in_t sli = iui_layout_in_default();
                            sli.width       = iui_rem(1.05f);
                            sli.height      = iui_rem(1.05f);
                            sli.flex_shrink = 0.0f;
                            iui_node_set_layout(ctx, spk, &sli);
                            iui_node_set_pointer_events(ctx, spk, IUI_PE_NONE);
                            rt->speaker_vec = spk;

                            ex_swamp_mount_scrub_bar(ctx, app, true, "Master volume slider",
                                                     &rt->vol_fill, &rt->vol_thumb);
                            IUI_TEXT_BIND(app->ex_swamp_vol_txt, &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY,
                                .monospace = true, .no_shrink = true, .fixed_box = true,
                            });
                            rt->dislike_btn = ex_swamp_round_icon_btn(ctx, app, IUI_ICON_MINUS, "Dislike current track", ex_swamp_on_dislike);
                            rt->like_btn    = ex_swamp_round_icon_btn(ctx, app, IUI_ICON_CHECK, "Like current track",    ex_swamp_on_like);
                        }
                    }
                }
            }

            /* ── Layer 2c: Pinned Frosted Drawer Sheet + Pinned Bottom Utility Dock (NEVER clips or obscures focus!) ── */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .align_x = IUI_CENTER, .gap = iui_rem(0.45f),
                            .w = iui_pct(100.0f), .no_shrink = true,
                            .pad = compact ? iui_pad_xy_rem(0.55f, 0.40f) : iui_pad_xy_rem(1.10f, 0.55f) },
            }) {
                IUI_REACTIVE_SLOT(app->ex_swamp_drawer, ex_swamp_mount_drawer_slot, app);

                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                                .wrap = true, .gap = iui_rem(0.45f),
                                .w = iui_pct(100.0f), .max_w = iui_rem(36.0f) },
                    .role   = IUI_A11Y_ROLE_TOOLBAR, .a11y_label = "Music player utility drawers",
                }) {
                    static const char *const k_dock_lbls[5] = { "EQ", "Sleep", "Output", "Queue", "Lyrics" };
                    static const char *const k_dock_a11y[5] = {
                        "Toggle EQ equalizer drawer", "Toggle Sleep timer drawer",
                        "Toggle Audio Output drawer", "Toggle Play Queue drawer",
                        "Toggle Synced Lyrics drawer"
                    };
                    static const iui_icon_t k_dock_icons[5] = {
                        IUI_ICON_SLIDERS, IUI_ICON_MOON, IUI_ICON_SETTINGS, IUI_ICON_MENU, IUI_ICON_FILE
                    };
                    for (uint32_t k = 0u; k < 5u; k++) {
                        ex_swamp_idx_ud_t *ku = (ex_swamp_idx_ud_t *)iui_scope_alloc(ctx, sizeof(ex_swamp_idx_ud_t));
                        if (!ku) continue;
                        ku->app = app;
                        ku->idx = (int32_t)(k + 1u);

                        iui_node_t db = iui_build_box(ctx, &(iui_box_t){
                            .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                                        .gap = iui_rem(0.38f), .pad = iui_pad_xy_rem(0.95f, 0.44f),
                                        .min_h = iui_rem(2.15f), .cursor = IUI_CURSOR_POINTER },
                            .style  = { .bg_tok = IUI_TOK_SURFACE_POPOVER, .border_tok = IUI_TOK_BORDER_STRONG,
                                        .border_w = 1.0f, .radius_rem = 0.48f, .backdrop_blur = 14.0f },
                            .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = k_dock_a11y[k],
                        });
                        IUI_INTO(db) {
                            IUI_ICON(k_dock_icons[k], &(iui_icon_spec_t){ .size_rem = 0.85f, .fg_tok = IUI_TOK_FG_SECONDARY });
                            rt->dock_txts[k] = IUI_TEXT(k_dock_lbls[k], &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .non_selectable = true,
                            });
                        }
                        iui_a11y_set_states(ctx, db, IUI_A11Y_STATE_FOCUSABLE, true);
                        iui_node_on(ctx, db, IUI_EV_CLICK, false, ex_swamp_on_drawer_toggle, ku);
                        rt->dock_btns[k] = db;
                    }
                }
            }
        }
    }

    (void)iui_effect_create(ctx, ex_swamp_sync_effect, rt);
}

/* ============================================================================================
 * SECTION STATE INITIALIZER & ULTRA-SLIM FULL-BLEED APP SWITCHER SHELL
 * ============================================================================================ */

static void ex_init_state(iui_ctx_t *ctx, site_app_t *app) {
    /* 0. Multicast Hardware Topology */
    app->ex_mc_filter         = iui_sig_i32(ctx, 0);
    app->ex_mc_selected       = iui_sig_i32(ctx, 0);
    app->ex_mc_direct_bypass  = iui_sig_bool(ctx, true);
    app->ex_mc_rev            = iui_sig_i32(ctx, 1);
    app->ex_mc_gpu_sel        = iui_sig_i32(ctx, 0);
    app->ex_mc_ccd_sel        = iui_sig_i32(ctx, 0);
    app->ex_mc_app_gpu[0]     = 0; /* Counter-Strike: Source -> Gaming GPU */
    app->ex_mc_app_gpu[1]     = 1; /* Zen Browser -> Integrated (Cross-GPU) */
    app->ex_mc_app_gpu[2]     = 1; /* Discord -> Integrated (Cross-GPU) */
    app->ex_mc_app_gpu[3]     = 1; /* Terminal -> Integrated */
    app->ex_mc_app_gpu[4]     = 1; /* Steam -> Integrated */
    app->ex_mc_app_ccd[0]     = 0; /* CS:S -> Group 1 */
    app->ex_mc_app_ccd[1]     = 1; /* Zen Browser -> Group 2 */
    app->ex_mc_app_ccd[2]     = 1; /* Discord -> Group 2 */
    app->ex_mc_app_ccd[3]     = 1; /* Terminal -> Group 2 */
    app->ex_mc_app_ccd[4]     = 2; /* Steam -> Auto */
    app->ex_mc_bypass_pill    = iui_sig_str(ctx, "Direct Bypass: On");
    app->ex_mc_open_lbl       = iui_sig_str(ctx, "5 open");
    app->ex_mc_bypass_title   = iui_sig_str(ctx, "Direct Bypass Active");
    app->ex_mc_bypass_desc    = iui_sig_str(ctx, "Your fullscreen game is talking straight to the monitor for lowest lag.");
    app->ex_mc_saving_title   = iui_sig_str(ctx, "2 Apps Saving Gaming GPU");
    app->ex_mc_saving_desc    = iui_sig_str(ctx, "Running on integrated graphics to keep gaming memory free and fans quiet.");
    app->ex_mc_insp_name      = iui_sig_str(ctx, "Counter-Strike: Source");
    app->ex_mc_insp_meta      = iui_sig_str(ctx, "1.8 GiB  -  DISP-EXT-1");
    app->ex_mc_rtx_vram       = iui_sig_str(ctx, "2.4 GiB / 8.0 GiB");
    app->ex_mc_rtx_stats      = iui_sig_str(ctx, "38 W  -  54%");
    app->ex_mc_apu_vram       = iui_sig_str(ctx, "348 MiB / 512 MiB");
    app->ex_mc_apu_stats      = iui_sig_str(ctx, "5 W  -  18%");
    app->ex_mc_ccd1_pct       = iui_sig_str(ctx, "46%");
    app->ex_mc_ccd2_pct       = iui_sig_str(ctx, "14%");
    app->ex_mc_smooth_stats   = iui_sig_str(ctx, "DISP-EXT-1  144 FPS  6.9ms");
    app->ex_mc_rtx_frac       = iui_sig_f32(ctx, 0.30f);
    app->ex_mc_apu_frac       = iui_sig_f32(ctx, 0.68f);
    app->ex_mc_ccd1_frac      = iui_sig_f32(ctx, 0.46f);
    app->ex_mc_ccd2_frac      = iui_sig_f32(ctx, 0.14f);

    /* 1. Swampbox Full-Bleed Mini-Player */
    app->ex_swamp_track      = iui_sig_i32(ctx, 0);
    app->ex_swamp_playing    = iui_sig_bool(ctx, false);
    app->ex_swamp_pos_sec    = iui_sig_f32(ctx, 114.0f); /* 1:54 */
    app->ex_swamp_vol        = iui_sig_f32(ctx, 0.72f);  /* 72% */
    app->ex_swamp_shuffle    = iui_sig_bool(ctx, false);
    app->ex_swamp_repeat     = iui_sig_bool(ctx, false);
    app->ex_swamp_liked      = iui_sig_i32(ctx, 1);
    app->ex_swamp_viz_mode   = iui_sig_i32(ctx, 0);
    app->ex_swamp_stage_mode = iui_sig_i32(ctx, 0);
    app->ex_swamp_coverflow  = iui_sig_bool(ctx, false);
    app->ex_swamp_drawer     = iui_sig_i32(ctx, 0);
    app->ex_swamp_eq_bass    = iui_sig_f32(ctx, 2.0f);
    app->ex_swamp_eq_mid     = iui_sig_f32(ctx, 0.5f);
    app->ex_swamp_eq_treble  = iui_sig_f32(ctx, 1.5f);
    app->ex_swamp_sleep_idx  = iui_sig_i32(ctx, 0);
    app->ex_swamp_output_idx = iui_sig_i32(ctx, 0);
    app->ex_swamp_crossfade  = iui_sig_bool(ctx, true);
    app->ex_swamp_loudness   = iui_sig_bool(ctx, true);
    app->ex_swamp_anim_phase = iui_sig_f32(ctx, 0.0f);
    app->ex_swamp_title_txt  = iui_memo_str(ctx, ex_swamp_compute_title, app);
    app->ex_swamp_artist_txt = iui_memo_str(ctx, ex_swamp_compute_artist, app);
    app->ex_swamp_codec_txt  = iui_memo_str(ctx, ex_swamp_compute_codec, app);
    app->ex_swamp_cur_txt    = iui_memo_str(ctx, ex_swamp_compute_cur_time, app);
    app->ex_swamp_dur_txt    = iui_memo_str(ctx, ex_swamp_compute_dur_time, app);
    app->ex_swamp_vol_txt    = iui_memo_str(ctx, ex_swamp_compute_vol_txt, app);
    app->ex_swamp_viz_txt    = iui_memo_str(ctx, ex_swamp_compute_viz_txt, app);
    app->ex_swamp_sleep_txt  = iui_memo_str(ctx, ex_swamp_compute_sleep_txt, app);
    app->ex_swamp_timer      = IUI_TIMER_NULL;
}

static void ex_on_switch_app(iui_ctx_t *ctx, int32_t idx, void *ud) {
    (void)ctx;
    site_navigate_example((site_app_t *)ud, idx);
}

static void examples_mount_section(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    iui_on_cleanup(ctx, ex_cleanup_all_timers, app);

    float win_w = 1280.0f, win_h = 800.0f;
    iui_win_size(ctx, app->win, &win_w, &win_h);
    bool compact = (iui_breakpoint(iui_ctx_tokens(ctx), win_w) <= IUI_BP_SM);

    static const char *const k_app_labels_wide[SITE_EX_COUNT] = {
        "Hardware Topology",
        "Music Player",
    };
    static const char *const k_app_labels_compact[SITE_EX_COUNT] = {
        "Topology",
        "Music",
    };

    IUI_MOUNT(ctx, parent) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .fill = true, .w = iui_pct(100.0f), .h = iui_grow(1.0f) },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
            .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Real App Examples Showcase",
        }) {
            /* Ultra-Slim App Switcher Bar directly below site navbar (0 wasted vertical space!) */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                            .pad = iui_pad_xy_rem(0.75f, 0.28f),
                            .w = iui_pct(100.0f), .no_shrink = true },
                .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f },
                .role   = IUI_A11Y_ROLE_TOOLBAR, .a11y_label = "Example application switcher",
            }) {
                IUI_SEGMENTED(&(iui_segmented_t){
                    .labels     = compact ? k_app_labels_compact : k_app_labels_wide,
                    .count      = SITE_EX_COUNT,
                    .active     = app->ex_idx_sig,
                    .a11y_label = "Switch between Hardware Topology and Music Player desktop apps",
                    .on_change  = ex_on_switch_app,
                    .ud         = app,
                });
            }

            /* Dedicated Full-Bleed App Viewport (entire remaining viewport height!) */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .fill = true, .w = iui_pct(100.0f), .h = iui_grow(1.0f) },
            }) {
                IUI_SWITCH(app->ex_idx_sig) {
                    IUI_MATCH(0, ex_mount_multicast, app);
                    IUI_MATCH(1, ex_mount_swampbox,  app);
                    IUI_MATCH_DEFAULT(ex_mount_multicast, app);
                }
            }
        }
    }
}

#endif /* IGNITE_FLAGSHIP_SITE_VIEW_EXAMPLES_H */
