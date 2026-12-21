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
        "System \xC2\xB7 Dual-GPU Routing",
        "Dual-GPU & CPU routing graph with live Bezier ribbons, VRAM telemetry, and per-app affinity inspector.",
        "Dual-GPU",
        IUI_ICON_LAYERS
    },
    {
        "music-player",
        "Music Player",
        "Music Player",
        "Audio \xC2\xB7 Desktop Player",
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

static void ex_path_port_dot(iui_path_t *p, float cx, float cy, float r) {
    float k = r * 0.55228475f;
    iui_path_move_to(p, cx + r, cy);
    iui_path_cubic_to(p, cx + r, cy + k, cx + k, cy + r, cx, cy + r);
    iui_path_cubic_to(p, cx - k, cy + r, cx - r, cy + k, cx - r, cy);
    iui_path_cubic_to(p, cx - r, cy - k, cx - k, cy - r, cx, cy - r);
    iui_path_cubic_to(p, cx + k, cy - r, cx + r, cy - k, cx + r, cy);
    iui_path_close(p);
}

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
    int32_t sel_kind = iui_sig_get_i32(ctx, app->ex_mc_sel_kind);
    int32_t hw_idx   = iui_sig_get_i32(ctx, app->ex_mc_sel_hw_idx);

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
    char b_c1[16], b_c2[16], b_sm[48];

    snprintf(b_db, sizeof(b_db), "Direct Bypass: %s", db ? "On" : "Off");
    snprintf(b_open, sizeof(b_open), "%u open", visible_cnt);
    snprintf(b_sav_t, sizeof(b_sav_t), "%u %s Saving Gaming GPU",
             saving_dgpu, saving_dgpu == 1u ? "App" : "Apps");
    snprintf(b_sav_d, sizeof(b_sav_d), "%s",
             saving_dgpu > 0u
                 ? "Running on integrated graphics to keep gaming memory free and fans quiet."
                 : "All external-monitor apps are on the gaming GPU. Move desktop apps to save VRAM.");
    snprintf(b_rtx_v, sizeof(b_rtx_v), "%.1f / 8.0 GiB", (double)rtx_gib);
    snprintf(b_rtx_s, sizeof(b_rtx_s), "%d W \xC2\xB7 %d%%", rtx_w, rtx_u);
    snprintf(b_apu_v, sizeof(b_apu_v), "%.0f / 512 MiB", (double)apu_mib);
    snprintf(b_apu_s, sizeof(b_apu_s), "%d W \xC2\xB7 %d%%", apu_w, apu_u);
    snprintf(b_c1, sizeof(b_c1), "%.0f%%", (double)ccd1_pct);
    snprintf(b_c2, sizeof(b_c2), "%.0f%%", (double)ccd2_pct);
    snprintf(b_sm, sizeof(b_sm), "DISP-EXT-1 \xC2\xB7 144 FPS \xC2\xB7 %s",
             any_bypass ? "6.9ms" : "7.4ms");
    char b_kicker[40], b_iname[64], b_im[96], b_ibody[256];
    if (sel_kind == 1) {
        /* CPU Core Group */
        int ci = (hw_idx == 1) ? 1 : 0;
        snprintf(b_kicker, sizeof(b_kicker), "PROCESSOR CORE GROUP");
        snprintf(b_iname, sizeof(b_iname), "Core Group %d", ci + 1);
        snprintf(b_im, sizeof(b_im), "%s \xC2\xB7 %.0f%% load \xC2\xB7 32 MiB L3",
                 ci == 0 ? "Cores 0-7 / 16-23" : "Cores 8-15 / 24-31",
                 (double)(ci == 0 ? ccd1_pct : ccd2_pct));
        char pinned[160] = "";
        size_t poff = 0u;
        for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
            if (app->ex_mc_app_ccd[i] == ci && poff + 4u < sizeof(pinned)) {
                int w = snprintf(pinned + poff, sizeof(pinned) - poff, "%s%s",
                                 poff > 0u ? ", " : "", k_mc_apps[i].name);
                if (w > 0) poff += (size_t)w < sizeof(pinned) - poff ? (size_t)w : sizeof(pinned) - poff - 1u;
            }
        }
        snprintf(b_ibody, sizeof(b_ibody), "Shared L3 cache domain. Pinned apps: %s.",
                 pinned[0] ? pinned : "None (Auto scheduler)");
    } else if (sel_kind == 2) {
        /* System RAM */
        snprintf(b_kicker, sizeof(b_kicker), "SYSTEM MEMORY");
        snprintf(b_iname, sizeof(b_iname), "System RAM");
        snprintf(b_im, sizeof(b_im), "6.1 / 14.7 GiB (42%%) \xC2\xB7 Swap 0 MiB");
        snprintf(b_ibody, sizeof(b_ibody),
                 "Unified main memory shared with Radeon 610M integrated graphics. Top consumers: Counter-Strike: Source (1.8 GiB), Zen Browser (188 MiB), Steam (142 MiB).");
    } else if (sel_kind == 3) {
        /* Graphics Card */
        int gi = (hw_idx == 1) ? 1 : 0;
        snprintf(b_kicker, sizeof(b_kicker), "GRAPHICS CARD");
        snprintf(b_iname, sizeof(b_iname), "%s", gi == 0 ? "NVIDIA RTX 5060" : "AMD Radeon 610M");
        snprintf(b_im, sizeof(b_im), "VRAM %s \xC2\xB7 %s",
                 gi == 0 ? b_rtx_v : b_apu_v, gi == 0 ? b_rtx_s : b_apu_s);
        char assigned[160] = "";
        size_t aoff = 0u;
        for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
            if (app->ex_mc_app_gpu[i] == gi && aoff + 4u < sizeof(assigned)) {
                int w = snprintf(assigned + aoff, sizeof(assigned) - aoff, "%s%s",
                                 aoff > 0u ? ", " : "", k_mc_apps[i].name);
                if (w > 0) aoff += (size_t)w < sizeof(assigned) - aoff ? (size_t)w : sizeof(assigned) - aoff - 1u;
            }
        }
        snprintf(b_ibody, sizeof(b_ibody), "%s Assigned apps: %s.",
                 gi == 0 ? "Discrete gaming GPU wired to DISP-EXT-1."
                         : "Integrated APU wired to DISP-INT-1; offloads desktop apps to save dGPU VRAM.",
                 assigned[0] ? assigned : "None");
    } else if (sel_kind == 4) {
        /* Monitor */
        int mi = (hw_idx == 1) ? 1 : 0;
        snprintf(b_kicker, sizeof(b_kicker), "DISPLAY OUTPUT");
        snprintf(b_iname, sizeof(b_iname), "%s", mi == 0 ? "DISP-EXT-1" : "DISP-INT-1");
        snprintf(b_im, sizeof(b_im), "%s",
                 mi == 0 ? "2560x1440 \xC2\xB7 144 Hz \xC2\xB7 VRR Enabled"
                         : "2560x1600 \xC2\xB7 165 Hz \xC2\xB7 1.25x HiDPI");
        snprintf(b_ibody, sizeof(b_ibody), "%s",
                 mi == 0
                     ? (any_bypass ? "Wired to RTX 5060. Zero-copy Direct Bypass scanout is active for lowest frame latency."
                                   : "Wired to RTX 5060. Running through linear composited output.")
                     : "Wired to Radeon 610M integrated graphics. Runs desktop apps at 0 MiB discrete GPU VRAM.");
    } else {
        /* Open App */
        snprintf(b_kicker, sizeof(b_kicker), "APP ROUTING");
        snprintf(b_iname, sizeof(b_iname), "%s", k_mc_apps[sel].name);
        snprintf(b_im, sizeof(b_im), "%s \xC2\xB7 %s",
                 k_mc_apps[sel].mem_str,
                 k_mc_apps[sel].on_ext_mon ? "DISP-EXT-1" : "DISP-INT-1");
        snprintf(b_ibody, sizeof(b_ibody), "Choose GPU and CPU core group affinity below.");
    }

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
        iui_sig_set_str(ctx, app->ex_mc_insp_kicker, b_kicker);
        iui_sig_set_str(ctx, app->ex_mc_insp_name, b_iname);
        iui_sig_set_str(ctx, app->ex_mc_insp_meta, b_im);
        iui_sig_set_str(ctx, app->ex_mc_insp_body, b_ibody);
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
        iui_sig_set_i32(ev->ctx, app->ex_mc_sel_kind, 0);
        iui_sig_set_i32(ev->ctx, app->ex_mc_sel_hw_idx, 0);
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
    iui_node_t  root_box;
    iui_sig_t   mode_sig;        /* i32: 0=Wide (>=80rem & h>=29rem), 1=Medium (>=58rem & h>=29rem), 2=Tablet (>=34rem or short), 3=Mobile (<34rem) */
    iui_sig_t   drawer_open_sig; /* bool: Undocked Hardware Inspector floating drawer open */
    iui_node_t  pill_bypass, pill_bypass_txt;
    iui_node_t  pill_inspector, pill_inspector_txt;
    iui_node_t  pill_reset, pill_reset_txt;
} ex_mc_rt_t;

typedef struct {
    ex_mc_rt_t *rt;
    site_app_t *app;
    int32_t     kind; /* 0=App, 1=CPU, 2=RAM, 3=GPU, 4=Monitor */
    int32_t     idx;
} ex_mc_select_ud_t;

static void ex_mc_apply_selection(iui_ctx_t *ctx, ex_mc_select_ud_t *su) {
    if (!su || !su->app) return;
    IUI_BATCH(ctx) {
        iui_sig_set_i32(ctx, su->app->ex_mc_sel_kind, su->kind);
        if (su->kind == 0) iui_sig_set_i32(ctx, su->app->ex_mc_selected, su->idx);
        else               iui_sig_set_i32(ctx, su->app->ex_mc_sel_hw_idx, su->idx);
    }
    ex_mc_recompute_signals(ctx, su->app);
    if (su->rt && iui_sig_get_i32(ctx, su->rt->mode_sig) != 0) {
        iui_sig_set_bool(ctx, su->rt->drawer_open_sig, true);
    }
}

static void ex_mc_on_node_click(iui_ev_t *ev, void *ud) {
    ex_mc_apply_selection(ev->ctx, (ex_mc_select_ud_t *)ud);
}

static void ex_mc_on_node_key(iui_ev_t *ev, void *ud) {
    if (ev->key == IUI_KEY_ENTER || ev->key == IUI_KEY_SPACE) {
        ex_mc_apply_selection(ev->ctx, (ex_mc_select_ud_t *)ud);
        ev->prevent_default = true;
    }
}

typedef struct {
    ex_mc_rt_t *rt;
    site_app_t *app;
    bool        has_ribbons;
    iui_node_t  card_ccd1, card_ccd2, card_ram;
    iui_node_t  card_rtx, card_apu;
    iui_node_t  card_ext, card_int;
    iui_node_t  insp_app_controls;
    iui_node_t  insp_hw_detail;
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
    iui_node_t  chan_cpu, chan_gpu, chan_mon;
    iui_node_t  rib_cpu_purple;
    iui_node_t  rib_gpu_crimson, rib_gpu_green, rib_gpu_cyan, rib_gpu_amber;
    iui_node_t  rib_mon_dgpu, rib_mon_apu, rib_mon_cross;
    iui_node_t  smooth_wave;
    iui_node_t  leg_dot_bypass, leg_dot_dgpu, leg_dot_apu, leg_dot_cross;
    iui_node_t  sum_bypass_dot;
} ex_mc_ws_t;

static void ex_mc_on_toggle_inspector(iui_ev_t *ev, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt) return;
    bool cur = iui_sig_get_bool(ev->ctx, rt->drawer_open_sig);
    iui_sig_set_bool(ev->ctx, rt->drawer_open_sig, !cur);
}

static void ex_mc_on_open_inspector(iui_ev_t *ev, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt) return;
    iui_sig_set_bool(ev->ctx, rt->drawer_open_sig, true);
}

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

static float ex_mc_card_center_y(const iui_ctx_t *ctx, iui_node_t card, iui_rect_t chan, float fallback_frac) {
    if (iui_node_is_alive(ctx, card)) {
        iui_rect_t cr = iui_node_rect(ctx, card);
        if (cr.h > 1.0f) {
            float cy = (cr.y + cr.h * 0.5f) - chan.y;
            float lim = chan.h > 12.0f ? 6.0f : 1.0f;
            return iui_clampf(cy, lim, chan.h - lim);
        }
    }
    return chan.h * fallback_frac;
}

static void ex_mc_sync_ribbons(iui_ctx_t *ctx, ex_mc_ws_t *ws) {
    if (!ctx || !ws || !ws->app || !ws->has_ribbons) return;
    site_app_t *app = ws->app;
    const iui_theme_t  *th  = iui_ctx_theme(ctx);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    if (!th || !tok) return;

    int32_t flt = iui_sig_get_i32(ctx, app->ex_mc_filter);
    iui_rgba_t c_cyan    = ex_col_cyan(th);
    iui_rgba_t c_green   = th->green;
    iui_rgba_t c_crimson = th->crimson;
    iui_rgba_t c_amber   = th->amber;
    iui_rgba_t c_purple  = th->purple;

    bool any_bypass    = false;
    bool any_cross_ext = false;
    bool any_cross_int = false;
    uint32_t vis_slots[EX_MC_APP_COUNT];
    uint32_t vis_count = 0u;
    for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
        bool vis     = ex_mc_app_visible_in_filter(app, flt, i);
        bool on_dgpu = (app->ex_mc_app_gpu[i] == 0);
        if (ex_mc_app_is_direct_bypass(app, ctx, i)) any_bypass = true;
        if (k_mc_apps[i].on_ext_mon && !on_dgpu)     any_cross_ext = true;
        if (!k_mc_apps[i].on_ext_mon && on_dgpu)     any_cross_int = true;
        if (vis) vis_slots[vis_count++] = i;
    }

    float port_r = 2.0f;
    float alpha  = th->is_dark ? 0.80f : 0.86f;
    float dot_a  = th->is_dark ? 0.96f : 0.95f;

    /* Channel 1: Processor & Memory -> Open Apps (exact post-layout card centers!) */
    if (iui_node_is_alive(ctx, ws->chan_cpu) && iui_node_is_alive(ctx, ws->rib_cpu_purple)) {
        iui_rect_t ch = iui_node_rect(ctx, ws->chan_cpu);
        if (ch.w > 4.0f && ch.h > 4.0f) {
            float x0 = 3.5f;
            float x1 = ch.w - 3.5f;
            float y_ccd1 = ex_mc_card_center_y(ctx, ws->card_ccd1, ch, 0.34f);
            float y_ccd2 = ex_mc_card_center_y(ctx, ws->card_ccd2, ch, 0.56f);
            bool used_ccd1 = false, used_ccd2 = false;
            iui_path_t p;
            iui_path_init(&p, iui_alloc_default());
            for (uint32_t s = 0u; s < vis_count; s++) {
                uint32_t idx = vis_slots[s];
                int32_t ccd = app->ex_mc_app_ccd[idx];
                if (ccd == 0 || ccd == 1) {
                    float y0 = (ccd == 0) ? y_ccd1 : y_ccd2;
                    float y1 = ex_mc_card_center_y(ctx, ws->app_cards[idx], ch, 0.50f);
                    ex_path_bezier_ribbon(&p, x0, y0, x1, y1);
                    ex_path_port_dot(&p, x1, y1, port_r);
                    if (ccd == 0) used_ccd1 = true;
                    else          used_ccd2 = true;
                }
            }
            if (used_ccd1) ex_path_port_dot(&p, x0, y_ccd1, port_r);
            if (used_ccd2) ex_path_port_dot(&p, x0, y_ccd2, port_r);
            iui_node_set_vector(ctx, ws->rib_cpu_purple, p.cmds, p.count,
                                iui_rgba_a(c_purple, dot_a),
                                iui_rgba_a(c_purple, th->is_dark ? 0.72f : 0.80f), 1.80f);
            iui_node_set_vector_viewbox(ctx, ws->rib_cpu_purple, ch.w, ch.h);
            iui_path_free(&p);
        }
    }

    /* Channel 2: Open Apps -> Graphics (exact post-layout card centers!) */
    if (iui_node_is_alive(ctx, ws->chan_gpu) && iui_node_is_alive(ctx, ws->rib_gpu_crimson)) {
        iui_rect_t ch = iui_node_rect(ctx, ws->chan_gpu);
        if (ch.w > 4.0f && ch.h > 4.0f) {
            float x0 = 3.5f;
            float x1 = ch.w - 3.5f;
            float y_rtx = ex_mc_card_center_y(ctx, ws->card_rtx, ch, 0.36f);
            float y_apu = ex_mc_card_center_y(ctx, ws->card_apu, ch, 0.64f);
            iui_path_t p_cr, p_gr, p_cy, p_am;
            iui_path_init(&p_cr, iui_alloc_default());
            iui_path_init(&p_gr, iui_alloc_default());
            iui_path_init(&p_cy, iui_alloc_default());
            iui_path_init(&p_am, iui_alloc_default());
            bool rtx_cr = false, rtx_gr = false, rtx_am = false;
            bool apu_cy = false, apu_am = false;

            for (uint32_t s = 0u; s < vis_count; s++) {
                uint32_t idx = vis_slots[s];
                float y0 = ex_mc_card_center_y(ctx, ws->app_cards[idx], ch, 0.50f);
                bool on_dgpu = (app->ex_mc_app_gpu[idx] == 0);
                float y1 = on_dgpu ? y_rtx : y_apu;
                if (ex_mc_app_is_direct_bypass(app, ctx, idx)) {
                    ex_path_bezier_ribbon(&p_cr, x0, y0, x1, y1);
                    ex_path_port_dot(&p_cr, x0, y0, port_r);
                    rtx_cr = true;
                } else if (ex_mc_app_is_cross_gpu(app, idx)) {
                    ex_path_bezier_ribbon(&p_am, x0, y0, x1, y1);
                    ex_path_port_dot(&p_am, x0, y0, port_r);
                    if (on_dgpu) rtx_am = true;
                    else         apu_am = true;
                } else if (on_dgpu) {
                    ex_path_bezier_ribbon(&p_gr, x0, y0, x1, y1);
                    ex_path_port_dot(&p_gr, x0, y0, port_r);
                    rtx_gr = true;
                } else {
                    ex_path_bezier_ribbon(&p_cy, x0, y0, x1, y1);
                    ex_path_port_dot(&p_cy, x0, y0, port_r);
                    apu_cy = true;
                }
            }
            if (rtx_cr) ex_path_port_dot(&p_cr, x1, y_rtx, port_r);
            if (rtx_gr) ex_path_port_dot(&p_gr, x1, y_rtx, port_r);
            if (rtx_am) ex_path_port_dot(&p_am, x1, y_rtx, port_r);
            if (apu_cy) ex_path_port_dot(&p_cy, x1, y_apu, port_r);
            if (apu_am) ex_path_port_dot(&p_am, x1, y_apu, port_r);

            iui_node_set_vector(ctx, ws->rib_gpu_crimson, p_cr.cmds, p_cr.count, iui_rgba_a(c_crimson, dot_a), iui_rgba_a(c_crimson, alpha), 2.15f);
            iui_node_set_vector_viewbox(ctx, ws->rib_gpu_crimson, ch.w, ch.h);
            iui_node_set_vector(ctx, ws->rib_gpu_green,   p_gr.cmds, p_gr.count, iui_rgba_a(c_green, dot_a),   iui_rgba_a(c_green, alpha),   1.95f);
            iui_node_set_vector_viewbox(ctx, ws->rib_gpu_green, ch.w, ch.h);
            iui_node_set_vector(ctx, ws->rib_gpu_cyan,    p_cy.cmds, p_cy.count, iui_rgba_a(c_cyan, dot_a),    iui_rgba_a(c_cyan, alpha),    1.90f);
            iui_node_set_vector_viewbox(ctx, ws->rib_gpu_cyan, ch.w, ch.h);
            iui_node_set_vector(ctx, ws->rib_gpu_amber,   p_am.cmds, p_am.count, iui_rgba_a(c_amber, dot_a),   iui_rgba_a(c_amber, alpha),   1.90f);
            iui_node_set_vector_viewbox(ctx, ws->rib_gpu_amber, ch.w, ch.h);
            iui_path_free(&p_cr); iui_path_free(&p_gr); iui_path_free(&p_cy); iui_path_free(&p_am);
        }
    }

    /* Channel 3: Graphics -> Monitors (solid native scanout + dashed cross-GPU offload!) */
    if (iui_node_is_alive(ctx, ws->chan_mon) && iui_node_is_alive(ctx, ws->rib_mon_dgpu)) {
        iui_rect_t ch = iui_node_rect(ctx, ws->chan_mon);
        if (ch.w > 4.0f && ch.h > 4.0f) {
            float x0 = 3.5f;
            float x1 = ch.w - 3.5f;
            float y_rtx = ex_mc_card_center_y(ctx, ws->card_rtx, ch, 0.36f);
            float y_apu = ex_mc_card_center_y(ctx, ws->card_apu, ch, 0.64f);
            float y_ext = ex_mc_card_center_y(ctx, ws->card_ext, ch, 0.36f);
            float y_int = ex_mc_card_center_y(ctx, ws->card_int, ch, 0.64f);

            iui_path_t p_d, p_a, p_x;
            iui_path_init(&p_d, iui_alloc_default());
            iui_path_init(&p_a, iui_alloc_default());
            iui_path_init(&p_x, iui_alloc_default());

            ex_path_bezier_ribbon(&p_d, x0, y_rtx, x1, y_ext);
            ex_path_port_dot(&p_d, x0, y_rtx, port_r);
            ex_path_port_dot(&p_d, x1, y_ext, port_r);

            ex_path_bezier_ribbon(&p_a, x0, y_apu, x1, y_int);
            ex_path_port_dot(&p_a, x0, y_apu, port_r);
            ex_path_port_dot(&p_a, x1, y_int, port_r);

            if (any_cross_ext) {
                float cy0 = iui_clampf(y_apu - 9.0f, 6.0f, ch.h - 6.0f);
                float cy1 = iui_clampf(y_ext + 10.0f, 6.0f, ch.h - 6.0f);
                ex_path_dashed_bezier(&p_x, x0, cy0, x1, cy1, 14u);
                ex_path_port_dot(&p_x, x0, cy0, port_r * 0.90f);
                ex_path_port_dot(&p_x, x1, cy1, port_r * 0.90f);
            }
            if (any_cross_int) {
                float cy0 = iui_clampf(y_rtx + 9.0f, 6.0f, ch.h - 6.0f);
                float cy1 = iui_clampf(y_int - 10.0f, 6.0f, ch.h - 6.0f);
                ex_path_dashed_bezier(&p_x, x0, cy0, x1, cy1, 14u);
                ex_path_port_dot(&p_x, x0, cy0, port_r * 0.90f);
                ex_path_port_dot(&p_x, x1, cy1, port_r * 0.90f);
            }

            iui_rgba_t dgpu_col = any_bypass ? c_crimson : c_green;
            iui_node_set_vector(ctx, ws->rib_mon_dgpu,  p_d.cmds, p_d.count, iui_rgba_a(dgpu_col, dot_a), iui_rgba_a(dgpu_col, 0.86f), 2.25f);
            iui_node_set_vector_viewbox(ctx, ws->rib_mon_dgpu, ch.w, ch.h);
            iui_node_set_vector(ctx, ws->rib_mon_apu,   p_a.cmds, p_a.count, iui_rgba_a(c_cyan, dot_a),   iui_rgba_a(c_cyan, 0.86f),   2.05f);
            iui_node_set_vector_viewbox(ctx, ws->rib_mon_apu, ch.w, ch.h);
            iui_node_set_vector(ctx, ws->rib_mon_cross, p_x.cmds, p_x.count, iui_rgba_a(c_amber, dot_a),  iui_rgba_a(c_amber, 0.86f),  1.85f);
            iui_node_set_vector_viewbox(ctx, ws->rib_mon_cross, ch.w, ch.h);
            iui_path_free(&p_d); iui_path_free(&p_a); iui_path_free(&p_x);
        }
    }
}

static void ex_mc_on_topo_layout(iui_ctx_t *ctx, iui_node_t node, iui_rect_t rect, void *ud) {
    (void)node;
    (void)rect;
    ex_mc_ws_t *ws = (ex_mc_ws_t *)ud;
    if (!ctx || !ws) return;
    ex_mc_sync_ribbons(ctx, ws);
}

static void ex_mc_chrome_sync_effect(iui_ctx_t *ctx, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app) return;
    site_app_t *app = rt->app;

    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    bool    db       = iui_sig_get_bool(ctx, app->ex_mc_direct_bypass);
    int32_t mode     = iui_sig_get_i32(ctx, rt->mode_sig);
    bool    insp_on  = iui_sig_get_bool(ctx, rt->drawer_open_sig);

    const iui_theme_t  *th  = iui_ctx_theme(ctx);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    if (!th || !tok) return;

    ex_mc_style_chrome_pill(ctx, rt->pill_bypass, rt->pill_bypass_txt, th, tok, th->crimson, db);
    ex_mc_style_chrome_pill(ctx, rt->pill_reset,  rt->pill_reset_txt,  th, tok, tok->fg_secondary, false);
    if (iui_node_is_alive(ctx, rt->pill_inspector)) {
        iui_node_set_display(ctx, rt->pill_inspector, (mode != 0) ? IUI_DISPLAY_FLEX : IUI_DISPLAY_NONE);
        ex_mc_style_chrome_pill(ctx, rt->pill_inspector, rt->pill_inspector_txt, th, tok, tok->accent, insp_on);
    }
}

static void ex_mc_ws_sync_effect(iui_ctx_t *ctx, void *ud) {
    ex_mc_ws_t *ws = (ex_mc_ws_t *)ud;
    if (!ws || !ws->app) return;
    site_app_t *app = ws->app;

    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    (void)iui_sig_get_i32(ctx, app->ex_mc_rev);
    int32_t sel      = iui_sig_get_i32(ctx, app->ex_mc_selected);
    int32_t sel_kind = iui_sig_get_i32(ctx, app->ex_mc_sel_kind);
    int32_t hw_idx   = iui_sig_get_i32(ctx, app->ex_mc_sel_hw_idx);
    int32_t flt      = iui_sig_get_i32(ctx, app->ex_mc_filter);
    (void)iui_sig_get_bool(ctx, app->ex_mc_direct_bypass);
    float f_rtx  = iui_sig_get_f32(ctx, app->ex_mc_rtx_frac);
    float f_apu  = iui_sig_get_f32(ctx, app->ex_mc_apu_frac);
    float f_ccd1 = iui_sig_get_f32(ctx, app->ex_mc_ccd1_frac);
    float f_ccd2 = iui_sig_get_f32(ctx, app->ex_mc_ccd2_frac);

    const iui_theme_t  *th  = iui_ctx_theme(ctx);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    if (!th || !tok) return;

    iui_rgba_t c_cyan    = ex_col_cyan(th);
    iui_rgba_t c_green   = th->green;
    iui_rgba_t c_crimson = th->crimson;
    iui_rgba_t c_amber   = th->amber;
    iui_rgba_t c_purple  = th->purple;

    /* 1. Progress bars (paint-only!) */
    ex_mc_set_bar_paint(ctx, ws->bar_ccd1, f_ccd1, c_purple);
    ex_mc_set_bar_paint(ctx, ws->bar_ccd2, f_ccd2, c_purple);
    ex_mc_set_bar_paint(ctx, ws->bar_ram,  0.42f,  c_cyan);
    ex_mc_set_bar_paint(ctx, ws->bar_rtx,  f_rtx,  c_green);
    ex_mc_set_bar_paint(ctx, ws->bar_apu,  f_apu,  c_cyan);

    /* 1b. Hardware Card Active Selection Styling & Inspector Detail Switch */
    {
        iui_node_t hw_cards[7] = {
            ws->card_ccd1, ws->card_ccd2, ws->card_ram,
            ws->card_rtx,  ws->card_apu,  ws->card_ext, ws->card_int
        };
        int32_t hw_kinds[7] = { 1, 1, 2, 3, 3, 4, 4 };
        int32_t hw_idxs[7]  = { 0, 1, 0, 0, 1, 0, 1 };
        iui_rgba_t hw_cols[7] = { c_purple, c_purple, c_cyan, c_green, c_cyan, c_green, c_cyan };
        for (int hi = 0; hi < 7; hi++) {
            if (!iui_node_is_alive(ctx, hw_cards[hi])) continue;
            bool hsel = (sel_kind == hw_kinds[hi] && hw_idx == hw_idxs[hi]);
            iui_style_t st = *iui_node_get_style(ctx, hw_cards[hi]);
            st.bg_kind      = IUI_BG_SOLID;
            st.bg_tok       = IUI_TOK_NONE;
            st.bg_color     = hsel
                ? iui_rgba_mix(tok->surface_card, hw_cols[hi], tok->is_dark ? 0.16f : 0.10f)
                : tok->surface_card;
            st.border_tok   = IUI_TOK_NONE;
            st.border_color = hsel
                ? iui_wcag_adapt_fg(hw_cols[hi], tok->surface_base, th, 4.5f)
                : iui_wcag_adapt_fg(tok->border_strong, tok->surface_base, th, 3.6f);
            st.border_w     = hsel ? 2.0f : 1.0f;
            iui_node_set_style(ctx, hw_cards[hi], &st);
            iui_a11y_set_states(ctx, hw_cards[hi], IUI_A11Y_STATE_SELECTED, hsel);
        }
        if (iui_node_is_alive(ctx, ws->insp_app_controls)) {
            iui_node_set_display(ctx, ws->insp_app_controls, (sel_kind == 0) ? IUI_DISPLAY_FLEX : IUI_DISPLAY_NONE);
        }
        if (iui_node_is_alive(ctx, ws->insp_hw_detail)) {
            iui_node_set_display(ctx, ws->insp_hw_detail, (sel_kind != 0) ? IUI_DISPLAY_FLEX : IUI_DISPLAY_NONE);
        }
    }

    /* 2. App cards, visibility filter & paint-only status/GPU/CCD tags */
    bool any_bypass = false;
    for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
        bool vis     = ex_mc_app_visible_in_filter(app, flt, i);
        bool is_sel  = (sel_kind == 0 && (int32_t)i == sel);
        bool bypass  = ex_mc_app_is_direct_bypass(app, ctx, i);
        bool cross   = ex_mc_app_is_cross_gpu(app, i);
        bool on_dgpu = (app->ex_mc_app_gpu[i] == 0);
        int32_t ccd  = app->ex_mc_app_ccd[i];

        if (bypass) any_bypass = true;

        if (iui_node_is_alive(ctx, ws->app_cards[i])) {
            iui_layout_in_t li = *iui_node_get_layout(ctx, ws->app_cards[i]);
            iui_display_t want_disp = vis ? IUI_DISPLAY_FLEX : IUI_DISPLAY_NONE;
            if (li.display != want_disp) {
                li.display = want_disp;
                iui_node_set_layout(ctx, ws->app_cards[i], &li);
            }
            iui_style_t st = *iui_node_get_style(ctx, ws->app_cards[i]);
            st.bg_kind      = IUI_BG_SOLID;
            st.bg_tok       = IUI_TOK_NONE;
            st.bg_color     = is_sel
                ? iui_rgba_mix(tok->surface_card, tok->accent, tok->is_dark ? 0.14f : 0.08f)
                : tok->surface_card;
            st.border_tok   = IUI_TOK_NONE;
            st.border_color = is_sel
                ? iui_wcag_adapt_fg(tok->accent, tok->surface_base, th, 4.5f)
                : iui_wcag_adapt_fg(tok->border_strong, tok->surface_base, th, 3.6f);
            st.border_w     = is_sel ? 2.0f : 1.0f;
            iui_node_set_style(ctx, ws->app_cards[i], &st);
            iui_a11y_set_states(ctx, ws->app_cards[i], IUI_A11Y_STATE_SELECTED, is_sel);
        }

        if (bypass) {
            ex_mc_style_tag(ctx, ws->app_tag_status[i], ws->app_tag_status_txt[i],
                            th, tok, c_crimson, "Direct Bypass", true);
        } else if (cross) {
            ex_mc_style_tag(ctx, ws->app_tag_status[i], ws->app_tag_status_txt[i],
                            th, tok, c_amber, "Cross-GPU", true);
        } else {
            ex_mc_style_tag(ctx, ws->app_tag_status[i], ws->app_tag_status_txt[i],
                            th, tok, tok->fg_tertiary, "Native", true);
        }

        ex_mc_style_tag(ctx, ws->app_tag_gpu[i], ws->app_tag_gpu_txt[i],
                        th, tok, on_dgpu ? c_green : c_cyan,
                        on_dgpu ? "Gaming GPU" : "Integrated", true);

        ex_mc_style_tag(ctx, ws->app_tag_ccd[i], ws->app_tag_ccd_txt[i],
                        th, tok, ccd < 2 ? c_purple : tok->fg_tertiary,
                        ccd == 0 ? "Group 1" : (ccd == 1 ? "Group 2" : "Auto"), true);
    }

    /* 3. Monitor Direct Bypass badge & Right Overview Callouts */
    ex_mc_style_tag(ctx, ws->mon_bypass_pill, ws->mon_bypass_txt,
                    th, tok, any_bypass ? c_crimson : tok->fg_tertiary,
                    any_bypass ? "Direct Bypass" : "Composited", true);

    if (iui_node_is_alive(ctx, ws->ov_bypass_box)) {
        iui_rgba_t tint = any_bypass ? c_green : c_amber;
        iui_rgba_t bg   = iui_rgba_mix(tok->surface_card, tint, tok->is_dark ? 0.10f : 0.08f);
        iui_style_t st  = *iui_node_get_style(ctx, ws->ov_bypass_box);
        st.bg_kind      = IUI_BG_SOLID;
        st.bg_tok       = IUI_TOK_NONE;
        st.bg_color     = bg;
        st.border_tok   = IUI_TOK_NONE;
        st.border_color = iui_wcag_adapt_fg(tint, tok->surface_base, th, 3.0f);
        st.border_w     = 1.0f;
        iui_node_set_style(ctx, ws->ov_bypass_box, &st);
        if (iui_node_is_alive(ctx, ws->ov_bypass_title)) {
            iui_node_set_fg_color(ctx, ws->ov_bypass_title, iui_wcag_adapt_fg(tint, bg, th, 4.8f));
        }
    }
    if (iui_node_is_alive(ctx, ws->ov_saving_box)) {
        iui_rgba_t bg   = iui_rgba_mix(tok->surface_card, c_cyan, tok->is_dark ? 0.10f : 0.08f);
        iui_style_t st  = *iui_node_get_style(ctx, ws->ov_saving_box);
        st.bg_kind      = IUI_BG_SOLID;
        st.bg_tok       = IUI_TOK_NONE;
        st.bg_color     = bg;
        st.border_tok   = IUI_TOK_NONE;
        st.border_color = iui_wcag_adapt_fg(c_cyan, tok->surface_base, th, 3.0f);
        st.border_w     = 1.0f;
        iui_node_set_style(ctx, ws->ov_saving_box, &st);
        if (iui_node_is_alive(ctx, ws->ov_saving_title)) {
            iui_node_set_fg_color(ctx, ws->ov_saving_title, iui_wcag_adapt_fg(c_cyan, bg, th, 4.8f));
        }
    }
    if (iui_node_is_alive(ctx, ws->sum_bypass_dot)) {
        iui_node_set_bg_color(ctx, ws->sum_bypass_dot, any_bypass ? c_green : c_amber);
    }

    /* 4. Legend indicator dots */
    if (iui_node_is_alive(ctx, ws->leg_dot_bypass)) iui_node_set_bg_color(ctx, ws->leg_dot_bypass, c_crimson);
    if (iui_node_is_alive(ctx, ws->leg_dot_dgpu))   iui_node_set_bg_color(ctx, ws->leg_dot_dgpu,   c_green);
    if (iui_node_is_alive(ctx, ws->leg_dot_apu))    iui_node_set_bg_color(ctx, ws->leg_dot_apu,    c_cyan);
    if (iui_node_is_alive(ctx, ws->leg_dot_cross))  iui_node_set_bg_color(ctx, ws->leg_dot_cross,  c_amber);

    /* 5. Geometry-anchored Bezier Ribbons (Wide & Medium connected 4-column graph) */
    ex_mc_sync_ribbons(ctx, ws);

    /* 6. Bottom-right FRAME SMOOTHNESS smooth cosine wave */
    if (iui_node_is_alive(ctx, ws->smooth_wave)) {
        iui_rgba_t none_col = iui_rgba(0.0f, 0.0f, 0.0f, 0.0f);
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
        iui_node_set_vector(ctx, ws->smooth_wave, p.cmds, p.count,
                            none_col, iui_rgba_a(any_bypass ? c_crimson : c_amber, 0.90f), 2.0f);
        iui_node_set_vector_viewbox(ctx, ws->smooth_wave, 240.0f, 60.0f);
        iui_path_free(&p);
    }
}

static iui_node_t ex_mc_mount_chrome_pill(iui_ctx_t *ctx, void *cb_ud, iui_icon_t icon,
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
    iui_node_on(ctx, btn, IUI_EV_CLICK, false, on_click, cb_ud);
    return btn;
}

static iui_node_t ex_mc_mount_bar(iui_ctx_t *ctx) {
    iui_node_t fill = IUI_NODE_NULL;
    IUI_MOUNT(ctx, iui_builder_parent(ctx)) {
        IUI_BOX(&(iui_box_t){
            .layout = { .w = iui_pct(100.0f), .h = iui_rem(0.38f), .clip_overflow = true },
            .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.22f },
        }) {
            IUI_BOX(&(iui_box_t){
                .layout = { .w = iui_pct(100.0f), .h = iui_pct(100.0f) },
                .style  = { .bg_tok = IUI_TOK_ACCENT, .radius_rem = 0.18f },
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

static void ex_mc_wire_card(iui_ctx_t *ctx, ex_mc_ws_t *ws, iui_node_t card, int32_t kind, int32_t idx) {
    if (iui_node_is_null(card) || !ws) return;
    ex_mc_select_ud_t *su = (ex_mc_select_ud_t *)iui_scope_alloc(ctx, sizeof(ex_mc_select_ud_t));
    if (!su) return;
    su->rt   = ws->rt;
    su->app  = ws->app;
    su->kind = kind;
    su->idx  = idx;
    iui_a11y_set_states(ctx, card, IUI_A11Y_STATE_FOCUSABLE, true);
    iui_node_on(ctx, card, IUI_EV_CLICK,    false, ex_mc_on_node_click, su);
    iui_node_on(ctx, card, IUI_EV_KEY_DOWN, false, ex_mc_on_node_key,   su);
}

static void ex_mc_mount_proc_cards(iui_ctx_t *ctx, site_app_t *app, ex_mc_ws_t *ws) {
    IUI_MOUNT(ctx, iui_builder_parent(ctx)) {
        /* Core Group 1 */
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.36f), .pad = iui_pad_xy_rem(0.72f, 0.62f),
                        .w = iui_pct(100.0f), .no_shrink = true, .cursor = IUI_CURSOR_POINTER },
            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.50f },
            .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = "Inspect Core Group 1 CPU domain",
        }) {
            ws->card_ccd1 = iui_builder_parent(ctx);
            IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .gap = iui_rem(0.30f), .w = iui_pct(100.0f) }) {
                IUI_TEXT("Core Group 1", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .overflow = IUI_TEXT_ELLIPSIS, .non_selectable = true });
                IUI_TEXT_BIND(app->ex_mc_ccd1_pct, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG, .monospace = true, .fixed_box = true, .no_shrink = true, .non_selectable = true });
            }
            ws->bar_ccd1 = ex_mc_mount_bar(ctx);
            IUI_TEXT("Cores 0-7 \xC2\xB7 16-23", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true, .non_selectable = true });
        }
        ex_mc_wire_card(ctx, ws, ws->card_ccd1, 1, 0);

        /* Core Group 2 */
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.36f), .pad = iui_pad_xy_rem(0.72f, 0.62f),
                        .w = iui_pct(100.0f), .no_shrink = true, .cursor = IUI_CURSOR_POINTER },
            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.50f },
            .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = "Inspect Core Group 2 CPU domain",
        }) {
            ws->card_ccd2 = iui_builder_parent(ctx);
            IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .gap = iui_rem(0.30f), .w = iui_pct(100.0f) }) {
                IUI_TEXT("Core Group 2", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .overflow = IUI_TEXT_ELLIPSIS, .non_selectable = true });
                IUI_TEXT_BIND(app->ex_mc_ccd2_pct, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG, .monospace = true, .fixed_box = true, .no_shrink = true, .non_selectable = true });
            }
            ws->bar_ccd2 = ex_mc_mount_bar(ctx);
            IUI_TEXT("Cores 8-15 \xC2\xB7 24-31", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true, .non_selectable = true });
        }
        ex_mc_wire_card(ctx, ws, ws->card_ccd2, 1, 1);

        /* System RAM */
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.36f), .pad = iui_pad_xy_rem(0.72f, 0.62f),
                        .w = iui_pct(100.0f), .no_shrink = true, .cursor = IUI_CURSOR_POINTER },
            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.50f },
            .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = "Inspect System RAM usage",
        }) {
            ws->card_ram = iui_builder_parent(ctx);
            IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .gap = iui_rem(0.30f), .w = iui_pct(100.0f) }) {
                IUI_TEXT("System RAM", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .overflow = IUI_TEXT_ELLIPSIS, .non_selectable = true });
                IUI_TEXT("42%", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .monospace = true, .no_shrink = true, .non_selectable = true });
            }
            ws->bar_ram = ex_mc_mount_bar(ctx);
            IUI_TEXT("6.1 / 14.7 GiB \xC2\xB7 Shared APU", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .monospace = true, .wrap = true, .non_selectable = true });
        }
        ex_mc_wire_card(ctx, ws, ws->card_ram, 2, 0);
    }
}

static void ex_mc_mount_proc_col(iui_ctx_t *ctx, site_app_t *app, ex_mc_ws_t *ws, bool stretch_center, bool horizontal_cards) {
    IUI_MOUNT(ctx, iui_builder_parent(ctx)) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.55f), .w = iui_pct(100.0f),
                        .h = stretch_center ? iui_pct(100.0f) : iui_auto(),
                        .align_y = stretch_center ? IUI_CENTER : IUI_START },
        }) {
            IUI_TEXT("PROCESSOR & MEMORY", &(iui_text_t){
                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true, .no_shrink = true,
            });
            if (horizontal_cards) {
                IUI_GRID(&(iui_grid_t){ .cols = "repeat(auto-fit, minmax(11.0rem, 1fr))", .gap = iui_rem(0.65f) }) {
                    ex_mc_mount_proc_cards(ctx, app, ws);
                }
            } else {
                ex_mc_mount_proc_cards(ctx, app, ws);
            }
        }
    }
}

static void ex_mc_mount_apps_col(iui_ctx_t *ctx, site_app_t *app, ex_mc_ws_t *ws, bool keep_min_h) {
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
                        IUI_BOX(&(iui_box_t){
                            .layout = { .dir = IUI_DIR_ROW, .gap = iui_rem(0.40f), .align_y = IUI_CENTER,
                                        .w = iui_grow(1.0f), .min_w = iui_px(0.0f) },
                        }) {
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
                        ex_mc_mount_tag_pill(ctx, "Direct Bypass", &ws->app_tag_status[i], &ws->app_tag_status_txt[i]);
                        ex_mc_mount_tag_pill(ctx, "Gaming GPU",    &ws->app_tag_gpu[i],    &ws->app_tag_gpu_txt[i]);
                        ex_mc_mount_tag_pill(ctx, "Group 1",       &ws->app_tag_ccd[i],    &ws->app_tag_ccd_txt[i]);
                    }
                }
                ex_mc_wire_card(ctx, ws, card, 0, (int32_t)i);
                ws->app_cards[i] = card;
            }
        }
    }
}

static void ex_mc_mount_gpu_cards(iui_ctx_t *ctx, site_app_t *app, ex_mc_ws_t *ws) {
    IUI_MOUNT(ctx, iui_builder_parent(ctx)) {
        /* RTX 5060 */
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.42f), .pad = iui_pad_xy_rem(0.76f, 0.68f),
                        .w = iui_pct(100.0f), .cursor = IUI_CURSOR_POINTER },
            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.50f },
            .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = "Inspect RTX 5060 Gaming GPU",
        }) {
            ws->card_rtx = iui_builder_parent(ctx);
            IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .gap = iui_rem(0.30f), .wrap = true, .w = iui_pct(100.0f) }) {
                IUI_TEXT("RTX 5060", &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY, .non_selectable = true });
                IUI_BADGE(&(iui_badge_t){ .text = "Gaming", .tone = IUI_TONE_SUCCESS });
            }
            IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .gap = iui_rem(0.25f), .wrap = true, .w = iui_pct(100.0f) }) {
                IUI_TEXT("VRAM", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .non_selectable = true });
                IUI_TEXT_BIND(app->ex_mc_rtx_vram, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .monospace = true, .fixed_box = true, .no_shrink = true, .non_selectable = true });
            }
            ws->bar_rtx = ex_mc_mount_bar(ctx);
            IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .gap = iui_rem(0.25f), .wrap = true, .w = iui_pct(100.0f) }) {
                IUI_TEXT("Power \xC2\xB7 Load", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .non_selectable = true });
                IUI_TEXT_BIND(app->ex_mc_rtx_stats, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .monospace = true, .fixed_box = true, .no_shrink = true, .non_selectable = true });
            }
        }
        ex_mc_wire_card(ctx, ws, ws->card_rtx, 3, 0);

        /* Radeon 610M */
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.42f), .pad = iui_pad_xy_rem(0.76f, 0.68f),
                        .w = iui_pct(100.0f), .cursor = IUI_CURSOR_POINTER },
            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.50f },
            .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = "Inspect Radeon 610M Integrated GPU",
        }) {
            ws->card_apu = iui_builder_parent(ctx);
            IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .gap = iui_rem(0.30f), .wrap = true, .w = iui_pct(100.0f) }) {
                IUI_TEXT("Radeon 610M", &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY, .non_selectable = true });
                IUI_BADGE(&(iui_badge_t){ .text = "Integrated", .tone = IUI_TONE_ACCENT });
            }
            IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .gap = iui_rem(0.25f), .wrap = true, .w = iui_pct(100.0f) }) {
                IUI_TEXT("VRAM", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .non_selectable = true });
                IUI_TEXT_BIND(app->ex_mc_apu_vram, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .monospace = true, .fixed_box = true, .no_shrink = true, .non_selectable = true });
            }
            ws->bar_apu = ex_mc_mount_bar(ctx);
            IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER, .gap = iui_rem(0.25f), .wrap = true, .w = iui_pct(100.0f) }) {
                IUI_TEXT("Power \xC2\xB7 Load", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .non_selectable = true });
                IUI_TEXT_BIND(app->ex_mc_apu_stats, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .monospace = true, .fixed_box = true, .no_shrink = true, .non_selectable = true });
            }
        }
        ex_mc_wire_card(ctx, ws, ws->card_apu, 3, 1);
    }
}

static void ex_mc_mount_gpu_col(iui_ctx_t *ctx, site_app_t *app, ex_mc_ws_t *ws, bool stretch_center, bool horizontal_cards) {
    IUI_MOUNT(ctx, iui_builder_parent(ctx)) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.62f), .w = iui_pct(100.0f),
                        .h = stretch_center ? iui_pct(100.0f) : iui_auto(),
                        .align_y = stretch_center ? IUI_CENTER : IUI_START },
        }) {
            IUI_TEXT("GRAPHICS", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY });
            if (horizontal_cards) {
                IUI_GRID(&(iui_grid_t){ .cols = "1fr 1fr", .gap = iui_rem(0.65f) }) {
                    ex_mc_mount_gpu_cards(ctx, app, ws);
                }
            } else {
                ex_mc_mount_gpu_cards(ctx, app, ws);
            }
        }
    }
}

static void ex_mc_mount_monitor_cards(iui_ctx_t *ctx, ex_mc_ws_t *ws) {
    IUI_MOUNT(ctx, iui_builder_parent(ctx)) {
        /* DISP-EXT-1 */
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.34f), .pad = iui_pad_xy_rem(0.72f, 0.62f),
                        .w = iui_pct(100.0f), .cursor = IUI_CURSOR_POINTER },
            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.50f },
            .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = "Inspect DISP-EXT-1 External Monitor",
        }) {
            ws->card_ext = iui_builder_parent(ctx);
            IUI_TEXT("DISP-EXT-1", &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY, .non_selectable = true });
            IUI_TEXT("2560\xC3\x97" "1440 \xC2\xB7 144 Hz", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .monospace = true, .wrap = true, .non_selectable = true });
            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.30f), .wrap = true, .align_y = IUI_CENTER }) {
                IUI_BADGE(&(iui_badge_t){ .text = "VRR", .tone = IUI_TONE_SUCCESS });
                ex_mc_mount_tag_pill(ctx, "Direct Bypass", &ws->mon_bypass_pill, &ws->mon_bypass_txt);
            }
        }
        ex_mc_wire_card(ctx, ws, ws->card_ext, 4, 0);

        /* DISP-INT-1 */
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.34f), .pad = iui_pad_xy_rem(0.72f, 0.62f),
                        .w = iui_pct(100.0f), .cursor = IUI_CURSOR_POINTER },
            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.50f },
            .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = "Inspect DISP-INT-1 Internal Display",
        }) {
            ws->card_int = iui_builder_parent(ctx);
            IUI_TEXT("DISP-INT-1", &(iui_text_t){ .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_FG_PRIMARY, .non_selectable = true });
            IUI_TEXT("2560\xC3\x97" "1600 \xC2\xB7 165 Hz", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .monospace = true, .wrap = true, .non_selectable = true });
            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.30f), .wrap = true }) {
                IUI_BADGE(&(iui_badge_t){ .text = "1.25x", .tone = IUI_TONE_ACCENT });
            }
        }
        ex_mc_wire_card(ctx, ws, ws->card_int, 4, 1);
    }
}

static void ex_mc_mount_monitors_col(iui_ctx_t *ctx, ex_mc_ws_t *ws, bool stretch_center, bool horizontal_cards) {
    IUI_MOUNT(ctx, iui_builder_parent(ctx)) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.62f), .w = iui_pct(100.0f),
                        .h = stretch_center ? iui_pct(100.0f) : iui_auto(),
                        .align_y = stretch_center ? IUI_CENTER : IUI_START },
        }) {
            IUI_TEXT("MONITORS", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY });
            if (horizontal_cards) {
                IUI_GRID(&(iui_grid_t){ .cols = "1fr 1fr", .gap = iui_rem(0.65f) }) {
                    ex_mc_mount_monitor_cards(ctx, ws);
                }
            } else {
                ex_mc_mount_monitor_cards(ctx, ws);
            }
        }
    }
}

static void ex_mc_mount_overview_and_smooth(iui_ctx_t *ctx, site_app_t *app, ex_mc_ws_t *ws, bool docked_rail) {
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
                IUI_TEXT("SYSTEM OVERVIEW", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true });

                /* Callout 1: Direct Bypass Active */
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.25f), .pad = iui_pad_xy_rem(0.75f, 0.65f),
                                .w = iui_pct(100.0f), .no_shrink = true },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.50f },
                }) {
                    ws->ov_bypass_box = iui_builder_parent(ctx);
                    ws->ov_bypass_title = IUI_TEXT_BIND(app->ex_mc_bypass_title, &(iui_text_t){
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
                    ws->ov_saving_box = iui_builder_parent(ctx);
                    ws->ov_saving_title = IUI_TEXT_BIND(app->ex_mc_saving_title, &(iui_text_t){
                        .role = IUI_TYPE_BODY, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true,
                    });
                    IUI_TEXT_BIND(app->ex_mc_saving_desc, &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
                    });
                }

                /* Live Hardware & App Routing Inspector */
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.50f), .pad = iui_pad_xy_rem(0.75f, 0.68f),
                                .w = iui_pct(100.0f), .no_shrink = true },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_STRONG,
                                .border_w = 1.0f, .radius_rem = 0.50f },
                    .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Selected hardware and app routing inspector",
                }) {
                    IUI_TEXT_BIND(app->ex_mc_insp_kicker, &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true,
                    });
                    IUI_TEXT_BIND(app->ex_mc_insp_name, &(iui_text_t){
                        .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                    });
                    IUI_TEXT_BIND(app->ex_mc_insp_meta, &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .monospace = true, .wrap = true,
                    });

                    /* Hardware node details (shown when inspecting CPU / RAM / GPU / Monitor) */
                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.35f), .w = iui_pct(100.0f) },
                    }) {
                        ws->insp_hw_detail = iui_builder_parent(ctx);
                        IUI_TEXT_BIND(app->ex_mc_insp_body, &(iui_text_t){
                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
                        });
                    }

                    /* App routing controls (shown when inspecting an Open App) */
                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.45f), .w = iui_pct(100.0f) },
                    }) {
                        ws->insp_app_controls = iui_builder_parent(ctx);
                        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.22f), .w = iui_pct(100.0f) }) {
                            IUI_TEXT("GPU Affinity", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                            IUI_SEGMENTED(&(iui_segmented_t){
                                .labels = k_gpu_opts, .count = 2u, .active = app->ex_mc_gpu_sel,
                                .a11y_label = "Assign app GPU affinity",
                                .on_change = ex_mc_on_gpu_change, .ud = app,
                            });
                        }
                        IUI_COL(&(iui_col_t){ .gap = iui_rem(0.22f), .w = iui_pct(100.0f) }) {
                            IUI_TEXT("CPU Core Group", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                            IUI_SEGMENTED(&(iui_segmented_t){
                                .labels = k_ccd_opts, .count = 3u, .active = app->ex_mc_ccd_sel,
                                .a11y_label = "Assign app CPU core group",
                                .on_change = ex_mc_on_ccd_change, .ud = app,
                            });
                        }
                    }
                }
            }

            /* Bottom: FRAME SMOOTHNESS */
            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.32f), .w = iui_pct(100.0f) }) {
                IUI_TEXT("FRAME SMOOTHNESS", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true });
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
                    ws->smooth_wave = wave;
                }
            }
        }
    }
}

static void ex_mc_mount_legend(iui_ctx_t *ctx, ex_mc_ws_t *ws) {
    IUI_MOUNT(ctx, iui_builder_parent(ctx)) {
        IUI_ROW(&(iui_row_t){ .gap = iui_rem(1.10f), .wrap = true, .align_y = IUI_CENTER, .w = iui_pct(100.0f) }) {
            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .align_y = IUI_CENTER }) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .w = iui_rem(0.46f), .h = iui_rem(0.46f), .no_shrink = true },
                    .style  = { .bg_tok = IUI_TOK_DANGER_FG, .radius_rem = 0.25f },
                }) { ws->leg_dot_bypass = iui_builder_parent(ctx); }
                IUI_TEXT("Game / Direct Bypass", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY });
            }
            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .align_y = IUI_CENTER }) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .w = iui_rem(0.46f), .h = iui_rem(0.46f), .no_shrink = true },
                    .style  = { .bg_tok = IUI_TOK_SUCCESS_FG, .radius_rem = 0.25f },
                }) { ws->leg_dot_dgpu = iui_builder_parent(ctx); }
                IUI_TEXT("Gaming GPU", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY });
            }
            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .align_y = IUI_CENTER }) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .w = iui_rem(0.46f), .h = iui_rem(0.46f), .no_shrink = true },
                    .style  = { .bg_tok = IUI_TOK_ACCENT, .radius_rem = 0.25f },
                }) { ws->leg_dot_apu = iui_builder_parent(ctx); }
                IUI_TEXT("Integrated GPU", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY });
            }
            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .align_y = IUI_CENTER }) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .w = iui_rem(0.75f), .h = iui_rem(0.18f), .no_shrink = true },
                    .style  = { .bg_tok = IUI_TOK_WARNING_FG, .radius_rem = 0.10f },
                }) { ws->leg_dot_cross = iui_builder_parent(ctx); }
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

static void ex_mc_mount_4col_graph(iui_ctx_t *ctx, site_app_t *app, ex_mc_ws_t *ws, bool medium_tracks) {
    ws->has_ribbons = true;
    const char *cols = medium_tracks
        ? "minmax(8.5rem, 0.76fr) 1.30rem minmax(12.0rem, 1.44fr) 1.55rem minmax(10.8rem, 1.06fr) 1.30rem minmax(8.5rem, 0.80fr)"
        : "minmax(8.8rem, 0.76fr) 1.50rem minmax(12.6rem, 1.48fr) 1.85rem minmax(10.8rem, 1.00fr) 1.50rem minmax(9.0rem, 0.84fr)";

    IUI_MOUNT(ctx, iui_builder_parent(ctx)) {
        /* 7-Track Connected Topology Grid (4 hardware columns + 3 geometry-anchored Bezier channels) */
        IUI_GRID(&(iui_grid_t){
            .cols = cols,
            .gap_x = iui_px(0.0f), .gap_y = iui_rem(0.45f),
        }) {
            /* Col 1: Processor & Memory */
            ex_mc_mount_proc_col(ctx, app, ws, true, false);

            /* Channel 1: CPU -> Apps Purple Bezier Ribbons */
            IUI_BOX(&(iui_box_t){ .layout = { .w = iui_pct(100.0f), .h = iui_pct(100.0f) } }) {
                ws->chan_cpu       = iui_builder_parent(ctx);
                ws->rib_cpu_purple = ex_mc_add_abs_vec(ctx, ws->chan_cpu);
            }

            /* Col 2: Open Apps */
            ex_mc_mount_apps_col(ctx, app, ws, true);

            /* Channel 2: Apps -> Graphics Multi-Color Bezier Ribbons */
            IUI_BOX(&(iui_box_t){ .layout = { .w = iui_pct(100.0f), .h = iui_pct(100.0f) } }) {
                ws->chan_gpu        = iui_builder_parent(ctx);
                ws->rib_gpu_cyan    = ex_mc_add_abs_vec(ctx, ws->chan_gpu);
                ws->rib_gpu_amber   = ex_mc_add_abs_vec(ctx, ws->chan_gpu);
                ws->rib_gpu_green   = ex_mc_add_abs_vec(ctx, ws->chan_gpu);
                ws->rib_gpu_crimson = ex_mc_add_abs_vec(ctx, ws->chan_gpu);
            }

            /* Col 3: Graphics */
            ex_mc_mount_gpu_col(ctx, app, ws, true, false);

            /* Channel 3: Graphics -> Monitors Solid & Dashed Bezier Ribbons */
            IUI_BOX(&(iui_box_t){ .layout = { .w = iui_pct(100.0f), .h = iui_pct(100.0f) } }) {
                ws->chan_mon      = iui_builder_parent(ctx);
                ws->rib_mon_cross = ex_mc_add_abs_vec(ctx, ws->chan_mon);
                ws->rib_mon_apu   = ex_mc_add_abs_vec(ctx, ws->chan_mon);
                ws->rib_mon_dgpu  = ex_mc_add_abs_vec(ctx, ws->chan_mon);
            }

            /* Col 4: Monitors */
            ex_mc_mount_monitors_col(ctx, ws, true, false);
        }
    }

    /* Wire post-layout observers so ribbons lock 100% to live card geometry across any height, font, or filter */
    iui_node_on_layout(ctx, ws->chan_cpu,  ex_mc_on_topo_layout, ws);
    iui_node_on_layout(ctx, ws->chan_gpu,  ex_mc_on_topo_layout, ws);
    iui_node_on_layout(ctx, ws->chan_mon,  ex_mc_on_topo_layout, ws);
    iui_node_on_layout(ctx, ws->card_ccd1, ex_mc_on_topo_layout, ws);
    iui_node_on_layout(ctx, ws->card_ccd2, ex_mc_on_topo_layout, ws);
    iui_node_on_layout(ctx, ws->card_rtx,  ex_mc_on_topo_layout, ws);
    iui_node_on_layout(ctx, ws->card_apu,  ex_mc_on_topo_layout, ws);
    iui_node_on_layout(ctx, ws->card_ext,  ex_mc_on_topo_layout, ws);
    iui_node_on_layout(ctx, ws->card_int,  ex_mc_on_topo_layout, ws);
    for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
        iui_node_on_layout(ctx, ws->app_cards[i], ex_mc_on_topo_layout, ws);
    }
}

static void ex_mc_mount_ws_wide(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    site_app_t *app = rt->app;
    ex_mc_ws_t *ws = (ex_mc_ws_t *)iui_scope_calloc(ctx, 1u, sizeof(ex_mc_ws_t));
    if (!ws) return;
    ws->rt  = rt;
    ws->app = app;

    IUI_MOUNT(ctx, parent) {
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
                ex_mc_mount_4col_graph(ctx, app, ws, false);
                ex_mc_mount_legend(ctx, ws);
            }

            /* Docked Right Rail: SYSTEM OVERVIEW + App Routing Inspector + FRAME SMOOTHNESS */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .w = iui_rem(17.5f), .h = iui_pct(100.0f),
                            .pad = iui_pad_xy_rem(0.85f, 0.78f),
                            .no_shrink = true, .scroll_y = true, .auto_gutter = true },
                .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f },
            }) {
                ex_mc_mount_overview_and_smooth(ctx, app, ws, true);
            }
        }
    }
    (void)iui_effect_create(ctx, ex_mc_ws_sync_effect, ws);
}

static void ex_mc_mount_ws_medium(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    site_app_t *app = rt->app;
    ex_mc_ws_t *ws = (ex_mc_ws_t *)iui_scope_calloc(ctx, 1u, sizeof(ex_mc_ws_t));
    if (!ws) return;
    ws->rt  = rt;
    ws->app = app;

    IUI_MOUNT(ctx, parent) {
        /* Full-Width 4-Column Connected Bezier Graph + Legend + 1-Line Summary Bar */
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .align_y = IUI_SPACE_BETWEEN,
                        .gap = iui_rem(0.65f), .pad = iui_pad_xy_rem(0.75f, 0.72f),
                        .w = iui_pct(100.0f), .h = iui_grow(1.0f),
                        .scroll_y = true, .auto_gutter = true },
        }) {
            ex_mc_mount_4col_graph(ctx, app, ws, true);

            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.55f), .w = iui_pct(100.0f), .no_shrink = true },
            }) {
                ex_mc_mount_legend(ctx, ws);

                /* Sleek 1-Line Summary Metrics Bar + Quick Inspector Action */
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                .wrap = true, .gap = iui_rem(0.65f),
                                .pad = iui_pad_xy_rem(0.78f, 0.48f), .w = iui_pct(100.0f) },
                    .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                .border_w = 1.0f, .radius_rem = 0.50f },
                }) {
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.50f), .align_y = IUI_CENTER, .wrap = true }) {
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.35f), .align_y = IUI_CENTER }) {
                            IUI_BOX(&(iui_box_t){
                                .layout = { .w = iui_rem(0.45f), .h = iui_rem(0.45f), .no_shrink = true },
                                .style  = { .bg_tok = IUI_TOK_SUCCESS_FG, .radius_rem = 0.25f },
                            }) { ws->sum_bypass_dot = iui_builder_parent(ctx); }
                            IUI_TEXT_BIND(app->ex_mc_bypass_title, &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY,
                            });
                        }
                        IUI_TEXT("\xC2\xB7", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .non_selectable = true });
                        IUI_TEXT_BIND(app->ex_mc_saving_title, &(iui_text_t){
                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY,
                        });
                        IUI_TEXT("\xC2\xB7", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .non_selectable = true });
                        IUI_TEXT_BIND(app->ex_mc_smooth_stats, &(iui_text_t){
                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .monospace = true,
                        });
                    }

                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.55f), .align_y = IUI_CENTER, .wrap = true }) {
                        IUI_TEXT_BIND(app->ex_mc_insp_name, &(iui_text_t){
                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY,
                        });
                        IUI_BUTTON(&(iui_btn_t){
                            .label = "Edit Routing",
                            .a11y_label = "Open Hardware Inspector to edit app routing",
                            .icon = IUI_ICON_SLIDERS,
                            .variant = IUI_BTN_TINTED,
                            .on_click = ex_mc_on_open_inspector,
                            .ud = rt,
                        });
                    }
                }
            }
        }

        /* Toggleable Frosted Hardware Inspector Drawer (Esc or scrim dismisses) */
        IUI_DRAWER(&(iui_drawer_t){
            .title = "Hardware Inspector",
            .open  = rt->drawer_open_sig,
            .width = iui_rem(20.0f),
        }) {
            ex_mc_mount_overview_and_smooth(ctx, app, ws, true);
        }
    }
    (void)iui_effect_create(ctx, ex_mc_ws_sync_effect, ws);
}

static void ex_mc_mount_ws_tablet(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    site_app_t *app = rt->app;
    ex_mc_ws_t *ws = (ex_mc_ws_t *)iui_scope_calloc(ctx, 1u, sizeof(ex_mc_ws_t));
    if (!ws) return;
    ws->rt          = rt;
    ws->app         = app;
    ws->has_ribbons = false;

    IUI_MOUNT(ctx, parent) {
        IUI_SCROLL(&(iui_scroll_t){
            .scroll_y = true, .fill = true,
            .pad = iui_pad_xy_rem(0.80f, 0.72f),
        }) {
            /* Real Multicast Tablet / Short Layout: side-by-side hardware rows + vertical scroll, legend hidden */
            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.90f), .w = iui_pct(100.0f) }) {
                ex_mc_mount_proc_col(ctx, app, ws, false, true);
                ex_mc_mount_apps_col(ctx, app, ws, false);
                ex_mc_mount_gpu_col(ctx, app, ws, false, true);
                ex_mc_mount_monitors_col(ctx, ws, false, true);
            }
        }
        IUI_DRAWER(&(iui_drawer_t){
            .title = "Hardware Inspector",
            .open  = rt->drawer_open_sig,
            .width = iui_rem(20.5f),
        }) {
            ex_mc_mount_overview_and_smooth(ctx, app, ws, true);
        }
    }
    (void)iui_effect_create(ctx, ex_mc_ws_sync_effect, ws);
}

static void ex_mc_mount_ws_mobile(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    site_app_t *app = rt->app;
    ex_mc_ws_t *ws = (ex_mc_ws_t *)iui_scope_calloc(ctx, 1u, sizeof(ex_mc_ws_t));
    if (!ws) return;
    ws->rt          = rt;
    ws->app         = app;
    ws->has_ribbons = false;

    IUI_MOUNT(ctx, parent) {
        IUI_SCROLL(&(iui_scroll_t){
            .scroll_y = true, .fill = true,
            .pad = iui_pad_xy_rem(0.65f, 0.65f),
        }) {
            /* Real Multicast Phone Layout: clean 1-column stack + floating sticky-header Inspector drawer */
            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.85f), .w = iui_pct(100.0f) }) {
                ex_mc_mount_proc_col(ctx, app, ws, false, false);
                ex_mc_mount_apps_col(ctx, app, ws, false);
                ex_mc_mount_gpu_col(ctx, app, ws, false, false);
                ex_mc_mount_monitors_col(ctx, ws, false, false);
            }
        }
        IUI_DRAWER(&(iui_drawer_t){
            .title = "Hardware Inspector",
            .open  = rt->drawer_open_sig,
            .width = iui_rem(20.0f),
        }) {
            ex_mc_mount_overview_and_smooth(ctx, app, ws, true);
        }
    }
    (void)iui_effect_create(ctx, ex_mc_ws_sync_effect, ws);
}

static int32_t ex_mc_compute_mode(iui_ctx_t *ctx, site_app_t *app, iui_node_t host) {
    float bp_w_rem = iui_node_is_alive(ctx, host)
        ? iui_node_bp_width_rem(ctx, host)
        : iui_win_width_rem(ctx, app->win);
    float win_w = 1280.0f, win_h = 800.0f;
    iui_win_size(ctx, app->win, &win_w, &win_h);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    float rem_px = (tok && tok->rem_px > 1.0f) ? tok->rem_px : 15.0f;

    float w_rem = bp_w_rem;
    /* Before first layout, reserve ~6.5rem for site navbar + switcher chrome; once laid out, use real workspace rect */
    float h_rem = fmaxf(1.0f, (win_h - 6.5f * rem_px) / rem_px);
    if (iui_node_is_alive(ctx, host)) {
        iui_rect_t hr = iui_node_rect(ctx, host);
        if (hr.w > 1.0f) {
            float host_w_rem = hr.w / rem_px;
            if (host_w_rem < w_rem) w_rem = host_w_rem;
        }
        if (hr.h > 1.0f) {
            h_rem = hr.h / rem_px;
        }
    }

    /* Proven Multicast dual width+height thresholds:
     * 4-column Bezier schematic requires w >= 58rem AND h >= 29rem; docked rail requires w >= 80rem */
    if (w_rem >= 80.0f && h_rem >= 29.0f) return 0; /* Wide Desktop: 4-col Bezier graph + docked rail */
    if (w_rem >= 58.0f && h_rem >= 29.0f) return 1; /* Medium: full-width 4-col Bezier graph + floating drawer */
    if (w_rem >= 34.0f)                   return 2; /* Tablet / Short: vertical scroll + side-by-side hardware cards */
    return 3;                                       /* Phone: 1-column stack + floating drawer */
}

static void ex_mc_sync_mode_now(iui_ctx_t *ctx, ex_mc_rt_t *rt) {
    if (!ctx || !rt || !rt->app) return;
    int32_t want = ex_mc_compute_mode(ctx, rt->app, rt->root_box);
    if (want != iui_sig_get_i32(ctx, rt->mode_sig)) {
        IUI_BATCH(ctx) {
            if (want == 0) iui_sig_set_bool(ctx, rt->drawer_open_sig, false);
            iui_sig_set_i32(ctx, rt->mode_sig, want);
        }
    }
}

static void ex_mc_on_root_layout(iui_ctx_t *ctx, iui_node_t node, iui_rect_t rect, void *ud) {
    (void)node;
    (void)rect;
    ex_mc_sync_mode_now(ctx, (ex_mc_rt_t *)ud);
}

static void ex_mc_bp_watch_effect(iui_ctx_t *ctx, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app) return;
    (void)iui_sig_get_i32(ctx, iui_win_size_signal(ctx, rt->app->win));
    (void)iui_sig_get_i32(ctx, iui_win_bp_signal(ctx, rt->app->win));
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    ex_mc_sync_mode_now(ctx, rt);
}

static void ex_mount_multicast(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ex_cleanup_all_timers(app);
    ex_mc_recompute_signals(ctx, app);

    ex_mc_rt_t *rt = (ex_mc_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(ex_mc_rt_t));
    if (!rt) return;
    rt->app             = app;
    rt->drawer_open_sig = iui_sig_bool(ctx, false);

    int32_t init_mode = ex_mc_compute_mode(ctx, app, parent);
    rt->mode_sig = iui_sig_i32(ctx, init_mode);

    IUI_MOUNT(ctx, parent) {
        /* Full-Bleed Multicast Root Shell (portal root contains Inspector drawer strictly inside Topology!) */
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .fill = true, .w = iui_pct(100.0f), .h = iui_grow(1.0f),
                        .clip_overflow = true, .portal_root = true },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
            .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Hardware Topology Control Center",
        }) {
            rt->root_box = iui_builder_parent(ctx);
            iui_node_set_portal_root(ctx, rt->root_box, true);

            /* ── Compact Top Chrome Bar ── */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                            .wrap = true, .gap = iui_rem(0.45f),
                            .pad = iui_pad_xy_rem(0.75f, 0.42f),
                            .w = iui_pct(100.0f), .no_shrink = true },
                .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f },
                .role   = IUI_A11Y_ROLE_TOOLBAR, .a11y_label = "Hardware topology scanout controls",
            }) {
                /* Left: Emblem + HARDWARE TOPOLOGY + responsive hardware telemetry */
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.55f), .align_y = IUI_CENTER }) {
                    IUI_BOX(&(iui_box_t){
                        .layout = { .w = iui_rem(1.85f), .h = iui_rem(1.85f),
                                    .align_x = IUI_CENTER, .align_y = IUI_CENTER, .no_shrink = true,
                                    .show_from_bp = IUI_FROM_BP(IUI_BP_SM) },
                        .style  = { .bg_tok = IUI_TOK_SURFACE_TINTED, .border_tok = IUI_TOK_BORDER_STRONG,
                                    .border_w = 1.0f, .radius_rem = 0.45f },
                    }) {
                        IUI_ICON(IUI_ICON_LAYERS, &(iui_icon_spec_t){ .size_rem = 0.95f, .fg_tok = IUI_TOK_ACCENT_FG });
                    }
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.06f) }) {
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.40f), .align_y = IUI_CENTER, .wrap = true }) {
                            iui_node_t h1 = IUI_TEXT("HARDWARE TOPOLOGY", &(iui_text_t){
                                .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_FG_PRIMARY, .wrap = true,
                            });
                            iui_a11y_set_role(ctx, h1, IUI_A11Y_ROLE_HEADING);
                            iui_a11y_set_heading_level(ctx, h1, 1u);
                            IUI_BADGE(&(iui_badge_t){
                                .text = "Live Graph", .tone = IUI_TONE_ACCENT,
                                .show_from_bp = IUI_FROM_BP(IUI_BP_MD),
                            });
                        }
                        IUI_TEXT("AMD Ryzen 9 8940HX \xC2\xB7 32 threads \xC2\xB7 6.1 / 14.7 GiB RAM", &(iui_text_t){
                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .monospace = true, .wrap = true,
                            .show_from_bp = IUI_FROM_BP(IUI_BP_LG),
                        });
                    }
                }

                /* Right: Hardware Scanout Toggle, Medium-Mode Inspector Drawer Toggle & Reset */
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.40f), .wrap = true, .align_y = IUI_CENTER }) {
                    rt->pill_bypass = ex_mc_mount_chrome_pill(ctx, app, IUI_ICON_ZAP, NULL,
                                                              app->ex_mc_bypass_pill,
                                                              "Toggle Direct Bypass scanout mode",
                                                              ex_mc_on_toggle_bypass, &rt->pill_bypass_txt);
                    rt->pill_inspector = ex_mc_mount_chrome_pill(ctx, rt, IUI_ICON_INFO, "Inspector", IUI_SIG_NULL,
                                                                 "Toggle Hardware Inspector drawer",
                                                                 ex_mc_on_toggle_inspector, &rt->pill_inspector_txt);
                    rt->pill_reset  = ex_mc_mount_chrome_pill(ctx, app, IUI_ICON_SLIDERS, "Reset Routing", IUI_SIG_NULL,
                                                              "Reset all GPU and CPU topology assignments",
                                                              ex_mc_on_reset_topology, &rt->pill_reset_txt);
                }
            }

            /* ── Live Responsive Main Workspace (re-mounts cleanly on OS resize & Workbench XS/SM/MD/LG toggles!) ── */
            IUI_SWITCH(rt->mode_sig) {
                IUI_MATCH(0, ex_mc_mount_ws_wide,   rt);
                IUI_MATCH(1, ex_mc_mount_ws_medium, rt);
                IUI_MATCH(2, ex_mc_mount_ws_tablet, rt);
                IUI_MATCH(3, ex_mc_mount_ws_mobile, rt);
            }
        }
    }

    iui_node_on_layout(ctx, rt->root_box, ex_mc_on_root_layout, rt);
    (void)iui_effect_create(ctx, ex_mc_bp_watch_effect, rt);
    (void)iui_effect_create(ctx, ex_mc_chrome_sync_effect, rt);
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
    iui_sig_t   open_sig;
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
    int32_t cur  = iui_sig_get_i32(ev->ctx, du->app->ex_swamp_drawer);
    int32_t next = (cur == du->idx) ? 0 : du->idx;
    IUI_BATCH(ev->ctx) {
        iui_sig_set_i32(ev->ctx, du->app->ex_swamp_drawer, next);
        if (!iui_sig_is_null(du->open_sig)) {
            iui_sig_set_bool(ev->ctx, du->open_sig, next != 0);
        }
    }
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
    iui_node_t      shuffle_vec, prev_vec, next_vec, repeat_vec, like_vec, dislike_vec;
    iui_node_t      cf_btn, quick_btn;
    iui_node_t      codec_pill, codec_txt, offline_pill, offline_txt;
    iui_node_t      dock_btns[5];
    iui_node_t      dock_txts[5];
    iui_sig_t       drawer_open_sig;
    iui_node_t      drawer_dlg;
    bool            syncing_drawer;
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

static void ex_swamp_draw_media_glyphs(iui_ctx_t *ctx, ex_swamp_rt_t *rt,
                                       const iui_theme_t *th, const iui_tokens_t *tok,
                                       iui_rgba_t acc, bool shuf, bool rep, int32_t liked) {
    iui_rgba_t none = iui_rgba(0.0f, 0.0f, 0.0f, 0.0f);
    iui_rgba_t c_norm = tok->fg_primary;
    iui_rgba_t c_shuf = shuf ? ex_col_pill_fg(th, acc, ex_col_pill_bg(tok, acc, true)) : c_norm;
    iui_rgba_t c_rep  = rep  ? ex_col_pill_fg(th, acc, ex_col_pill_bg(tok, acc, true)) : c_norm;
    iui_rgba_t c_like = (liked == 1)  ? ex_col_pill_fg(th, acc, ex_col_pill_bg(tok, acc, true)) : c_norm;
    iui_rgba_t c_dis  = (liked == -1) ? ex_col_pill_fg(th, th->crimson, ex_col_pill_bg(tok, th->crimson, true)) : c_norm;

    /* Shuffle: crossed arrows */
    if (iui_node_is_alive(ctx, rt->shuffle_vec)) {
        iui_path_t p; iui_path_init(&p, iui_alloc_default());
        iui_path_move_to(&p, 3.5f, 7.0f);  iui_path_line_to(&p, 8.0f, 7.0f);
        iui_path_line_to(&p, 14.5f, 17.0f); iui_path_line_to(&p, 20.0f, 17.0f);
        iui_path_move_to(&p, 17.5f, 14.5f); iui_path_line_to(&p, 20.5f, 17.0f); iui_path_line_to(&p, 17.5f, 19.5f);
        iui_path_move_to(&p, 3.5f, 17.0f); iui_path_line_to(&p, 8.0f, 17.0f);
        iui_path_line_to(&p, 14.5f, 7.0f);  iui_path_line_to(&p, 20.0f, 7.0f);
        iui_path_move_to(&p, 17.5f, 4.5f);  iui_path_line_to(&p, 20.5f, 7.0f);  iui_path_line_to(&p, 17.5f, 9.5f);
        iui_node_set_vector(ctx, rt->shuffle_vec, p.cmds, p.count, none, c_shuf, 1.9f);
        iui_node_set_vector_viewbox(ctx, rt->shuffle_vec, 24.0f, 24.0f);
        iui_path_free(&p);
    }
    /* Previous Track: vertical bar + left-pointing triangle */
    if (iui_node_is_alive(ctx, rt->prev_vec)) {
        iui_path_t p; iui_path_init(&p, iui_alloc_default());
        iui_path_rounded_rect(&p, 4.5f, 5.5f, 2.6f, 13.0f, 0.8f);
        iui_path_move_to(&p, 19.0f, 5.5f);
        iui_path_line_to(&p, 9.2f, 12.0f);
        iui_path_line_to(&p, 19.0f, 18.5f);
        iui_path_close(&p);
        iui_node_set_vector(ctx, rt->prev_vec, p.cmds, p.count, c_norm, none, 0.0f);
        iui_node_set_vector_viewbox(ctx, rt->prev_vec, 24.0f, 24.0f);
        iui_path_free(&p);
    }
    /* Next Track: right-pointing triangle + vertical bar */
    if (iui_node_is_alive(ctx, rt->next_vec)) {
        iui_path_t p; iui_path_init(&p, iui_alloc_default());
        iui_path_move_to(&p, 5.0f, 5.5f);
        iui_path_line_to(&p, 14.8f, 12.0f);
        iui_path_line_to(&p, 5.0f, 18.5f);
        iui_path_close(&p);
        iui_path_rounded_rect(&p, 16.9f, 5.5f, 2.6f, 13.0f, 0.8f);
        iui_node_set_vector(ctx, rt->next_vec, p.cmds, p.count, c_norm, none, 0.0f);
        iui_node_set_vector_viewbox(ctx, rt->next_vec, 24.0f, 24.0f);
        iui_path_free(&p);
    }
    /* Repeat: looping arrows */
    if (iui_node_is_alive(ctx, rt->repeat_vec)) {
        iui_path_t p; iui_path_init(&p, iui_alloc_default());
        iui_path_move_to(&p, 4.5f, 11.0f); iui_path_line_to(&p, 4.5f, 8.5f);
        iui_path_quad_to(&p, 4.5f, 6.5f, 7.0f, 6.5f);
        iui_path_line_to(&p, 19.0f, 6.5f);
        iui_path_move_to(&p, 16.2f, 4.0f); iui_path_line_to(&p, 19.5f, 6.5f); iui_path_line_to(&p, 16.2f, 9.0f);
        iui_path_move_to(&p, 19.5f, 13.0f); iui_path_line_to(&p, 19.5f, 15.5f);
        iui_path_quad_to(&p, 19.5f, 17.5f, 17.0f, 17.5f);
        iui_path_line_to(&p, 5.0f, 17.5f);
        iui_path_move_to(&p, 7.8f, 15.0f); iui_path_line_to(&p, 4.5f, 17.5f); iui_path_line_to(&p, 7.8f, 20.0f);
        iui_node_set_vector(ctx, rt->repeat_vec, p.cmds, p.count, none, c_rep, 1.9f);
        iui_node_set_vector_viewbox(ctx, rt->repeat_vec, 24.0f, 24.0f);
        iui_path_free(&p);
    }
    /* Like: Heart */
    if (iui_node_is_alive(ctx, rt->like_vec)) {
        iui_path_t p; iui_path_init(&p, iui_alloc_default());
        iui_path_move_to(&p, 12.0f, 19.5f);
        iui_path_cubic_to(&p, 5.0f, 14.5f, 3.8f, 9.5f, 6.8f, 6.6f);
        iui_path_cubic_to(&p, 8.8f, 4.8f, 11.2f, 5.8f, 12.0f, 7.8f);
        iui_path_cubic_to(&p, 12.8f, 5.8f, 15.2f, 4.8f, 17.2f, 6.6f);
        iui_path_cubic_to(&p, 20.2f, 9.5f, 19.0f, 14.5f, 12.0f, 19.5f);
        iui_path_close(&p);
        iui_node_set_vector(ctx, rt->like_vec, p.cmds, p.count,
                            (liked == 1) ? c_like : none, c_like, 1.9f);
        iui_node_set_vector_viewbox(ctx, rt->like_vec, 24.0f, 24.0f);
        iui_path_free(&p);
    }
    /* Dislike: Thumbs-down chevron + slash */
    if (iui_node_is_alive(ctx, rt->dislike_vec)) {
        iui_path_t p; iui_path_init(&p, iui_alloc_default());
        iui_path_move_to(&p, 6.0f, 6.5f);  iui_path_line_to(&p, 16.5f, 6.5f);
        iui_path_line_to(&p, 18.5f, 12.5f); iui_path_line_to(&p, 13.0f, 12.5f);
        iui_path_line_to(&p, 12.2f, 18.5f); iui_path_line_to(&p, 10.2f, 18.5f);
        iui_path_line_to(&p, 9.5f, 12.5f);  iui_path_line_to(&p, 6.0f, 12.5f);
        iui_path_close(&p);
        iui_node_set_vector(ctx, rt->dislike_vec, p.cmds, p.count,
                            (liked == -1) ? c_dis : none, c_dis, 1.8f);
        iui_node_set_vector_viewbox(ctx, rt->dislike_vec, 24.0f, 24.0f);
        iui_path_free(&p);
    }
}

static void ex_swamp_drawer_close_watch(iui_ctx_t *ctx, void *ud) {
    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)ud;
    if (!rt || !rt->app) return;
    /* Always read drawer_open_sig FIRST so syncing_drawer never drops the reactive subscription! */
    bool is_open = iui_sig_get_bool(ctx, rt->drawer_open_sig);
    if (rt->syncing_drawer) return;
    if (!is_open && iui_sig_get_i32(ctx, rt->app->ex_swamp_drawer) != 0) {
        IUI_UNTRACK(ctx) {
            iui_sig_set_i32(ctx, rt->app->ex_swamp_drawer, 0);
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
    ex_swamp_draw_media_glyphs(ctx, rt, th, tok, acc, shuf, rep, liked);

    /* 7. Bottom Frosted Utility Dock Buttons + Frosted Kawase Glass Drawer Style */
    for (uint32_t k = 0u; k < 5u; k++) {
        bool open = (drw == (int32_t)(k + 1u));
        ex_mc_style_chrome_pill(ctx, rt->dock_btns[k], rt->dock_txts[k], th, tok, acc, open);
    }
    if (iui_node_is_alive(ctx, rt->drawer_dlg)) {
        iui_style_t dst = *iui_node_get_style(ctx, rt->drawer_dlg);
        dst.bg_kind       = IUI_BG_SOLID;
        dst.bg_tok        = IUI_TOK_NONE;
        dst.bg_color      = iui_rgba_a(tok->surface_card, th->is_dark ? 0.86f : 0.92f);
        dst.backdrop_blur_px = 20.0f;
        iui_node_set_style(ctx, rt->drawer_dlg, &dst);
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
            .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.65f),
                        .w = iui_pct(100.0f) },
            .role   = IUI_A11Y_ROLE_REGION, .a11y_label = k_titles[drw - 1],
        }) {
            IUI_TEXT(k_titles[drw - 1], &(iui_text_t){ .role = IUI_TYPE_H3, .fg_tok = IUI_TOK_ACCENT_FG, .wrap = true });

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
                                          const char *a11y_label, const char *tooltip, iui_ev_fn on_click) {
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
    if (tooltip && app && app->tooltips) iui_tooltip_attach(app->tooltips, b, tooltip);
    return b;
}

static iui_node_t ex_swamp_round_vec_btn(iui_ctx_t *ctx, site_app_t *app,
                                         const char *a11y_label, const char *tooltip,
                                         iui_ev_fn on_click, iui_node_t *out_vec) {
    iui_node_t b = iui_build_box(ctx, &(iui_box_t){
        .layout = { .w = iui_rem(2.25f), .h = iui_rem(2.25f),
                    .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                    .no_shrink = true, .cursor = IUI_CURSOR_POINTER },
        .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_STRONG,
                    .border_w = 1.0f, .radius_rem = 1.15f },
        .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = a11y_label,
    });
    iui_node_t v = iui_node_create(ctx, IUI_NODE_VECTOR);
    iui_node_append(ctx, b, v);
    iui_layout_in_t vli = iui_layout_in_default();
    vli.width  = iui_rem(1.05f);
    vli.height = iui_rem(1.05f);
    iui_node_set_layout(ctx, v, &vli);
    iui_node_set_pointer_events(ctx, v, IUI_PE_NONE);
    if (out_vec) *out_vec = v;
    iui_a11y_set_states(ctx, b, IUI_A11Y_STATE_FOCUSABLE, true);
    iui_node_on(ctx, b, IUI_EV_CLICK, false, on_click, app);
    if (tooltip && app && app->tooltips) iui_tooltip_attach(app->tooltips, b, tooltip);
    return b;
}

static void ex_mount_swampbox(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    ex_cleanup_all_timers(app);

    ex_swamp_rt_t *rt = (ex_swamp_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(ex_swamp_rt_t));
    if (!rt) return;
    rt->app             = app;
    rt->viz_shader      = site_music_viz_register(ctx);
    rt->last_sim_track  = iui_sig_get_i32(ctx, app->ex_swamp_track);
    rt->play_pos_sec    = iui_sig_get_f32(ctx, app->ex_swamp_pos_sec);
    rt->last_disp_sec   = (int)rt->play_pos_sec;
    int32_t init_drw    = iui_sig_get_i32(ctx, app->ex_swamp_drawer);
    rt->drawer_open_sig = iui_sig_bool(ctx, init_drw >= 1 && init_drw <= 5);
    site_viz_init_frozen_pose(&rt->sim, rt->last_sim_track, 1.0f);

    IUI_MOUNT(ctx, parent) {
        /* Clean 3-Band Flex Column (Top Bar | Scrollable Center Stage | Bottom Utility Dock) — ZERO overlap! */
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .fill = true, .w = iui_pct(100.0f), .h = iui_grow(1.0f),
                        .clip_overflow = true, .portal_root = true },
            .style  = { .bg_tok = IUI_TOK_SURFACE_BASE },
            .role   = IUI_A11Y_ROLE_REGION, .a11y_label = "Full-Bleed Desktop Music Player",
        }) {
            rt->canvas = iui_builder_parent(ctx);
            iui_node_set_portal_root(ctx, rt->canvas, true);

            /* ── Background Layer: Full-Bleed GPU Ambient Audio Visualizer (0% idle when paused) ── */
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

            /* ── Band 1: Pinned Top Bar (.no_shrink = true) ── */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                            .w = iui_pct(100.0f), .wrap = true, .gap = iui_rem(0.45f),
                            .pad = iui_pad_xy_rem(0.85f, 0.48f), .no_shrink = true },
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
                        .show_from_bp = IUI_FROM_BP(IUI_BP_SM),
                    });
                }
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.38f), .align_y = IUI_CENTER }) {
                    rt->cf_btn    = ex_swamp_round_icon_btn(ctx, app, IUI_ICON_LAYERS,
                                                            "Toggle CD Wheel and Cover Flow view",
                                                            "Switch CD Wheel / Cover Flow",
                                                            ex_swamp_on_toggle_coverflow);
                    rt->quick_btn = ex_swamp_round_icon_btn(ctx, app, IUI_ICON_SPARKLES,
                                                            "Open music player quick actions",
                                                            "Cycle Ambient GPU Visualizer",
                                                            ex_swamp_on_quick_actions);
                }
            }

            /* ── Band 2: Scrollable Center Stage (.h = iui_grow(1.0f), .min_h = 0, scrolls cleanly ABOVE bottom dock!) ── */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .align_x = IUI_CENTER,
                            .w = iui_pct(100.0f), .h = iui_grow(1.0f), .min_h = iui_px(0.0f),
                            .pad = iui_pad_xy_rem(0.75f, 0.35f),
                            .scroll_y = true, .clip_overflow = true, .auto_gutter = true },
            }) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .align_x = IUI_CENTER,
                                .gap = iui_rem(0.62f),
                                .w = iui_pct(100.0f), .max_w = iui_rem(38.0f),
                                .pad = iui_pad_xy_rem(0.20f, 0.30f) },
                }) {
                    /* Stage & GPU Visualizer Mode Controls */
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.45f), .align_x = IUI_CENTER, .align_y = IUI_CENTER, .wrap = true }) {
                        static const char *const k_stage_lbls[2]   = { "CD Wheel", "Visualizer" };
                        static const char *const k_viz_wide[4]     = { "Spectrum", "Waveform", "Radial", "Off" };
                        static const char *const k_viz_compact[4]  = { "Spec", "Wave", "Radial", "Off" };
                        IUI_SEGMENTED(&(iui_segmented_t){
                            .labels = k_stage_lbls, .count = 2u, .active = app->ex_swamp_stage_mode,
                            .a11y_label = "Switch player stage between CD Wheel and GPU Visualizer",
                        });
                        IUI_BOX(&(iui_box_t){ .layout = { .show_from_bp = IUI_FROM_BP(IUI_BP_MD) } }) {
                            IUI_SEGMENTED(&(iui_segmented_t){
                                .labels = k_viz_wide, .count = 4u, .active = app->ex_swamp_viz_mode,
                                .a11y_label = "Select GPU visualizer mode (Spectrum, Waveform, Radial, Off)",
                            });
                        }
                        IUI_BOX(&(iui_box_t){ .layout = { .show_until_bp = IUI_UNTIL_BP(IUI_BP_SM) } }) {
                            IUI_SEGMENTED(&(iui_segmented_t){
                                .labels = k_viz_compact, .count = 4u, .active = app->ex_swamp_viz_mode,
                                .a11y_label = "Select GPU visualizer mode compact",
                            });
                        }
                    }

                    /* Stage Option A: Bespoke Album Cover Art + 5-Disc CD Wheel */
                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_COL, .align_x = IUI_CENTER,
                                    .gap = iui_rem(0.62f), .w = iui_pct(100.0f) },
                    }) {
                        rt->cd_stage = iui_builder_parent(ctx);
                        IUI_BOX(&(iui_box_t){
                            .layout = { .w = iui_rem(9.4f), .h = iui_rem(9.4f), .clip_overflow = true },
                            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_STRONG,
                                        .border_w = 1.0f, .radius_rem = 0.85f, .elev = IUI_ELEV_3 },
                        }) {
                            rt->art_box = iui_builder_parent(ctx);
                            rt->art_l0  = ex_mc_add_abs_vec(ctx, rt->art_box);
                            rt->art_l1  = ex_mc_add_abs_vec(ctx, rt->art_box);
                            rt->art_l2  = ex_mc_add_abs_vec(ctx, rt->art_box);
                        }

                        /* Interactive 5-Disc Rotating CD Wheel / Cover Flow Strip (slot 2 = active center!) */
                        IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.50f),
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
                                float drem = (d == 2u) ? 2.85f : ((d == 1u || d == 3u) ? 2.35f : 2.05f);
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
                                    .h = iui_rem(12.5f), .clip_overflow = true },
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
                        IUI_BOX(&(iui_box_t){
                            .layout = { .w = iui_rem(5.4f), .h = iui_rem(5.4f),
                                        .clip_overflow = true },
                            .style  = { .bg_tok = IUI_TOK_SURFACE_CARD, .border_tok = IUI_TOK_BORDER_STRONG,
                                        .border_w = 1.5f, .radius_rem = 2.7f, .elev = IUI_ELEV_3 },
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
                        .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.24f),
                                    .w = iui_pct(100.0f), .max_w = iui_rem(34.0f) },
                    }) {
                        ex_swamp_mount_scrub_bar(ctx, app, false, "Playback seek scrubber",
                                                 &rt->seek_fill, &rt->seek_thumb);

                        IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                              .gap = iui_rem(0.40f), .wrap = true, .w = iui_pct(100.0f) }) {
                            IUI_TEXT_BIND(app->ex_swamp_cur_txt, &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY,
                                .monospace = true, .fixed_box = true,
                            });
                            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.32f), .align_y = IUI_CENTER }) {
                                IUI_BOX(&(iui_box_t){
                                    .layout = { .pad = iui_pad_xy_rem(0.46f, 0.14f), .align_y = IUI_CENTER },
                                    .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                                .border_w = 1.0f, .radius_rem = 0.35f },
                                }) {
                                    rt->codec_pill = iui_builder_parent(ctx);
                                    rt->codec_txt  = IUI_TEXT_BIND(app->ex_swamp_codec_txt, &(iui_text_t){
                                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .fixed_box = true,
                                    });
                                }
                                IUI_BOX(&(iui_box_t){
                                    .layout = { .pad = iui_pad_xy_rem(0.46f, 0.14f), .align_y = IUI_CENTER },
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

                    /* Centered Transport Controls with Legible Vector Glyphs + Desktop Hover Tooltips */
                    IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.65f), .align_x = IUI_CENTER, .align_y = IUI_CENTER, .wrap = true }) {
                        rt->shuffle_btn = ex_swamp_round_vec_btn(ctx, app, "Toggle shuffle playback", "Shuffle", ex_swamp_on_shuffle, &rt->shuffle_vec);
                        rt->prev_btn    = ex_swamp_round_vec_btn(ctx, app, "Previous track",          "Previous Track", ex_swamp_on_prev, &rt->prev_vec);

                        /* Bold Circular Accent Play / Pause Button */
                        iui_node_t pb = iui_build_box(ctx, &(iui_box_t){
                            .layout = { .w = iui_rem(3.0f), .h = iui_rem(3.0f),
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
                        if (app->tooltips) iui_tooltip_attach(app->tooltips, pb, "Play / Pause (Space)");
                        rt->play_btn = pb;

                        rt->next_btn   = ex_swamp_round_vec_btn(ctx, app, "Next track",          "Next Track", ex_swamp_on_next, &rt->next_vec);
                        rt->repeat_btn = ex_swamp_round_vec_btn(ctx, app, "Toggle repeat track", "Repeat Track", ex_swamp_on_repeat, &rt->repeat_vec);
                    }

                    /* Clean Volume & Like / Dislike Row */
                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_ROW, .align_y = IUI_CENTER, .gap = iui_rem(0.55f),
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
                        rt->dislike_btn = ex_swamp_round_vec_btn(ctx, app, "Dislike current track", "Dislike Track", ex_swamp_on_dislike, &rt->dislike_vec);
                        rt->like_btn    = ex_swamp_round_vec_btn(ctx, app, "Like current track",    "Like Track",    ex_swamp_on_like,    &rt->like_vec);
                    }
                }
            }

            /* ── Band 3: Pinned Bottom Utility Dock (.no_shrink = true, balanced grid — zero orphan on mobile!) ── */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .align_x = IUI_CENTER,
                            .w = iui_pct(100.0f), .no_shrink = true,
                            .pad = iui_pad_xy_rem(0.65f, 0.45f) },
                .style  = { .border_tok = IUI_TOK_BORDER_SUBTLE, .border_w = 1.0f },
                .role   = IUI_A11Y_ROLE_TOOLBAR, .a11y_label = "Music player utility drawers",
            }) {
                IUI_BOX(&(iui_box_t){
                    .layout = { .w = iui_pct(100.0f), .max_w = iui_rem(35.0f) },
                }) {
                    IUI_GRID(&(iui_grid_t){
                        .cols = "repeat(auto-fit, minmax(4.8rem, 1fr))",
                        .gap  = iui_rem(0.38f),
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
                            ex_swamp_idx_ud_t *ku = (ex_swamp_idx_ud_t *)iui_scope_calloc(ctx, 1u, sizeof(ex_swamp_idx_ud_t));
                            if (!ku) continue;
                            ku->app      = app;
                            ku->idx      = (int32_t)(k + 1u);
                            ku->open_sig = rt->drawer_open_sig;

                            iui_node_t db = iui_build_box(ctx, &(iui_box_t){
                                .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                                            .gap = iui_rem(0.32f), .pad = iui_pad_xy_rem(0.50f, 0.40f),
                                            .w = iui_pct(100.0f), .min_h = iui_rem(2.15f), .cursor = IUI_CURSOR_POINTER },
                                .style  = { .bg_tok = IUI_TOK_SURFACE_POPOVER, .border_tok = IUI_TOK_BORDER_STRONG,
                                            .border_w = 1.0f, .radius_rem = 0.48f, .backdrop_blur = 14.0f },
                                .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = k_dock_a11y[k],
                            });
                            IUI_INTO(db) {
                                IUI_BOX(&(iui_box_t){
                                    .layout = { .align_x = IUI_CENTER, .align_y = IUI_CENTER, .no_shrink = true,
                                                .show_from_bp = IUI_FROM_BP(IUI_BP_SM) },
                                }) {
                                    IUI_ICON(k_dock_icons[k], &(iui_icon_spec_t){ .size_rem = 0.82f, .fg_tok = IUI_TOK_FG_SECONDARY });
                                }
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

            /* ── Bounded Frosted Kawase Glass Utility Drawer (never chops album art or transport!) ── */
            IUI_DRAWER(&(iui_drawer_t){
                .title = "Audio Controls",
                .open  = rt->drawer_open_sig,
                .width = iui_rem(22.0f),
            }) {
                iui_node_t body_n = iui_builder_parent(ctx);
                rt->drawer_dlg = iui_node_parent(ctx, body_n);
                IUI_REACTIVE_SLOT(app->ex_swamp_drawer, ex_swamp_mount_drawer_slot, app);
            }
        }
    }

    (void)iui_effect_create(ctx, ex_swamp_drawer_close_watch, rt);
    (void)iui_effect_create(ctx, ex_swamp_sync_effect, rt);
}

/* ============================================================================================
 * SECTION STATE INITIALIZER & ULTRA-SLIM FULL-BLEED APP SWITCHER SHELL
 * ============================================================================================ */

static void ex_init_state(iui_ctx_t *ctx, site_app_t *app) {
    /* 0. Multicast Hardware Topology */
    app->ex_mc_filter         = iui_sig_i32(ctx, 0);
    app->ex_mc_selected       = iui_sig_i32(ctx, 0);
    app->ex_mc_sel_kind       = iui_sig_i32(ctx, 0);
    app->ex_mc_sel_hw_idx     = iui_sig_i32(ctx, 0);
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
    app->ex_mc_insp_kicker    = iui_sig_str(ctx, "APP ROUTING");
    app->ex_mc_insp_name      = iui_sig_str(ctx, "Counter-Strike: Source");
    app->ex_mc_insp_meta      = iui_sig_str(ctx, "1.8 GiB  -  DISP-EXT-1");
    app->ex_mc_insp_body      = iui_sig_str(ctx, "Choose GPU and CPU core group affinity below.");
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
            /* Ultra-Slim App Switcher Bar directly below site navbar (live breakpoint labels, 0 mount-only checks!) */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_ROW, .align_x = IUI_CENTER, .align_y = IUI_CENTER,
                            .pad = iui_pad_xy_rem(0.75f, 0.28f),
                            .w = iui_pct(100.0f), .no_shrink = true },
                .style  = { .bg_tok = IUI_TOK_SURFACE_BASE, .border_tok = IUI_TOK_BORDER_SUBTLE,
                            .border_w = 1.0f },
                .role   = IUI_A11Y_ROLE_TOOLBAR, .a11y_label = "Example application switcher",
            }) {
                IUI_BOX(&(iui_box_t){ .layout = { .show_from_bp = IUI_FROM_BP(IUI_BP_MD) } }) {
                    IUI_SEGMENTED(&(iui_segmented_t){
                        .labels     = k_app_labels_wide,
                        .count      = SITE_EX_COUNT,
                        .active     = app->ex_idx_sig,
                        .a11y_label = "Switch between Hardware Topology and Music Player desktop apps",
                        .on_change  = ex_on_switch_app,
                        .ud         = app,
                    });
                }
                IUI_BOX(&(iui_box_t){ .layout = { .show_until_bp = IUI_UNTIL_BP(IUI_BP_SM) } }) {
                    IUI_SEGMENTED(&(iui_segmented_t){
                        .labels     = k_app_labels_compact,
                        .count      = SITE_EX_COUNT,
                        .active     = app->ex_idx_sig,
                        .a11y_label = "Switch example app compact",
                        .on_change  = ex_on_switch_app,
                        .ud         = app,
                    });
                }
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
