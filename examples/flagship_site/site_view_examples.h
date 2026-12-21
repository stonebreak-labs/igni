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

#define EX_MC_DRAG_APP_TYPE 0x4D434150ULL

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

typedef struct ex_mc_ws ex_mc_ws_t;

typedef struct {
    site_app_t *app;
    iui_node_t  root_box;
    iui_sig_t   mode_sig;        /* i32: 0=Wide (>=80rem & h>=29rem), 1=Medium (>=58rem & h>=29rem), 2=Tablet (>=34rem or short), 3=Mobile (<34rem) */
    iui_sig_t   drawer_open_sig; /* bool: Undocked Hardware Inspector floating drawer open */
    iui_node_t  pill_bypass, pill_bypass_txt;
    iui_node_t  pill_inspector, pill_inspector_txt;
    iui_node_t  pill_reset, pill_reset_txt;

    /* Floating zero-layout Drag Pill (z_index = 900, IUI_PE_NONE, transform + opacity only) */
    iui_node_t  drag_pill;
    iui_node_t  drag_pill_title;
    iui_node_t  drag_pill_hint;

    /* Multicast Per-Node Interactive State (scope-owned, zero globals) */
    bool        app_game_mode[EX_MC_APP_COUNT];
    bool        app_post_fx[EX_MC_APP_COUNT];
    bool        app_remember_rule[EX_MC_APP_COUNT];
    iui_sig_t   app_game_mode_sig; /* bool: mirrors selected app's Game Mode */
    iui_sig_t   app_post_fx_sig;   /* bool: mirrors selected app's Post-FX */
    iui_sig_t   app_remember_sig;  /* bool: mirrors selected app's Remember Rule */

    /* GPU Inspector controls */
    iui_sig_t   gpu_policy_sig;    /* i32: 0=Balanced, 1=dGPU Only, 2=APU Eco */
    iui_sig_t   mem_saver_sig;     /* f32: 50..95 threshold % */
    iui_sig_t   mem_saver_txt;     /* str: live numeric readout */
    iui_sig_t   mem_warn_lbl;      /* str: Headroom OK / VRAM Over Limit */
    iui_sig_t   mem_warn_tone;     /* i32: IUI_TONE_SUCCESS / IUI_TONE_WARNING */

    /* Monitor Inspector controls (0=DISP-EXT-1, 1=DISP-INT-1) */
    int32_t     mon_scale[2];      /* 0=100%, 1=125%, 2=150% */
    bool        mon_vrr[2];        /* true=VRR On, false=VRR Off */
    iui_sig_t   mon_scale_sig;     /* i32: mirrors selected monitor's scale */
    iui_sig_t   mon_vrr_sig;       /* bool: mirrors selected monitor's VRR */

    /* System RAM live telemetry */
    iui_sig_t   ram_pct_txt;       /* str: e.g. "37%" */
    iui_sig_t   ram_sub_txt;       /* str: e.g. "11.8 / 32.0 GB DDR5" */
    iui_sig_t   ram_frac;          /* f32: 0..1 */

    /* Inspector panel reactive slot key (changes only on node kind/hw switch or CCD/RAM list change) */
    iui_sig_t   insp_slot_sig;     /* i32 */
    int32_t     insp_last_kind;
    int32_t     insp_last_hw;
    int32_t     insp_list_ver;

    /* Live pointer to currently mounted workspace (cleared automatically on workspace scope cleanup) */
    ex_mc_ws_t *active_ws;
} ex_mc_rt_t;

typedef struct {
    ex_mc_rt_t *rt;
    site_app_t *app;
    int32_t     kind; /* 0=App, 1=CPU, 2=RAM, 3=GPU, 4=Monitor */
    int32_t     idx;
} ex_mc_select_ud_t;

typedef struct {
    ex_mc_ws_t *ws;
    uint32_t    app_idx;
} ex_mc_app_dnd_ud_t;

typedef struct {
    ex_mc_ws_t *ws;
    int32_t     drop_kind;  /* 1=GPU (0=RTX, 1=Radeon), 2=CCD (0=CCD 0, 1=CCD 1) */
    int32_t     target_idx; /* 0 or 1 */
} ex_mc_drop_ud_t;

typedef struct {
    ex_mc_rt_t *rt;
    uint32_t    app_idx;
    int32_t     dst_ccd;
} ex_mc_migrate_ud_t;

struct ex_mc_ws {
    ex_mc_rt_t *rt;
    site_app_t *app;
    bool        has_ribbons;

    /* Live paint-only hover & drag interaction state (0 layout passes!) */
    int32_t     hover_kind;       /* -1=none, 0=App, 1=CPU, 2=RAM, 3=GPU, 4=Monitor */
    int32_t     hover_idx;
    int32_t     drag_app_idx;     /* -1=not dragging, 0..4=dragging app */
    int32_t     drag_over_target; /* -1=none, 0=RTX, 1=Radeon, 2=CCD 0, 3=CCD 1 */

    iui_node_t  card_ccd1, card_ccd2, card_ram;
    iui_node_t  card_rtx, card_apu;
    iui_node_t  card_ext, card_int;
    iui_node_t  app_cards[EX_MC_APP_COUNT];
    iui_node_t  app_tag_status[EX_MC_APP_COUNT];
    iui_node_t  app_tag_status_txt[EX_MC_APP_COUNT];
    iui_node_t  app_tag_gpu[EX_MC_APP_COUNT];
    iui_node_t  app_tag_gpu_txt[EX_MC_APP_COUNT];
    iui_node_t  app_tag_ccd[EX_MC_APP_COUNT];
    iui_node_t  app_tag_ccd_txt[EX_MC_APP_COUNT];
    iui_node_t  app_tag_flags[EX_MC_APP_COUNT];
    iui_node_t  app_tag_flags_txt[EX_MC_APP_COUNT];
    iui_node_t  bar_ccd1, bar_ccd2, bar_ram, bar_rtx, bar_apu;
    iui_node_t  mon_bypass_pill, mon_bypass_txt;
    iui_node_t  mon_ext_vrr_pill, mon_ext_vrr_txt;
    iui_node_t  mon_ext_scale_pill, mon_ext_scale_txt;
    iui_node_t  mon_int_scale_pill, mon_int_scale_txt;
    iui_node_t  mon_int_vrr_pill, mon_int_vrr_txt;
    iui_node_t  ov_bypass_box, ov_bypass_title;
    iui_node_t  ov_saving_box, ov_saving_title;
    iui_node_t  chan_cpu, chan_gpu, chan_mon;
    /* Dim + Spotlighted Bezier ribbon layers (paint-only hover focus!) */
    iui_node_t  rib_cpu_dim, rib_cpu_hi;
    iui_node_t  rib_gpu_cr_dim, rib_gpu_gr_dim, rib_gpu_cy_dim, rib_gpu_am_dim;
    iui_node_t  rib_gpu_cr_hi,  rib_gpu_gr_hi,  rib_gpu_cy_hi,  rib_gpu_am_hi;
    iui_node_t  rib_mon_dgpu_dim, rib_mon_apu_dim, rib_mon_cross_dim;
    iui_node_t  rib_mon_dgpu_hi,  rib_mon_apu_hi,  rib_mon_cross_hi;
    iui_node_t  smooth_wave;
    iui_node_t  leg_dot_bypass, leg_dot_dgpu, leg_dot_apu, leg_dot_cross;
    iui_node_t  sum_bypass_dot;
};

static bool ex_mc_app_is_game(const ex_mc_rt_t *rt, uint32_t i) {
    if (i >= EX_MC_APP_COUNT) return false;
    return rt ? rt->app_game_mode[i] : k_mc_apps[i].is_game;
}

static bool ex_mc_app_is_direct_bypass(const ex_mc_rt_t *rt, const site_app_t *app, iui_ctx_t *ctx, uint32_t i) {
    if (i >= EX_MC_APP_COUNT) return false;
    return ex_mc_app_is_game(rt, i) &&
           app->ex_mc_app_gpu[i] == 0 &&
           iui_sig_get_bool(ctx, app->ex_mc_direct_bypass);
}

static bool ex_mc_app_is_cross_gpu(const site_app_t *app, uint32_t i) {
    if (i >= EX_MC_APP_COUNT) return false;
    /* Integrated app rendering onto external dGPU monitor, or dGPU app rendering onto internal panel */
    return (k_mc_apps[i].on_ext_mon && app->ex_mc_app_gpu[i] == 1) ||
           (!k_mc_apps[i].on_ext_mon && app->ex_mc_app_gpu[i] == 0);
}

static bool ex_mc_app_visible_in_filter(const ex_mc_rt_t *rt, const site_app_t *app, int32_t filter, uint32_t i) {
    if (filter == 1) return ex_mc_app_is_game(rt, i);
    if (filter == 2) return ex_mc_app_is_cross_gpu(app, i);
    return true;
}

static float ex_mc_app_live_vram_mib(const ex_mc_rt_t *rt, uint32_t i) {
    if (i >= EX_MC_APP_COUNT) return 0.0f;
    float mib = k_mc_apps[i].vram_mib;
    if (rt && rt->app_post_fx[i]) mib += 48.0f;
    if (rt && rt->app_game_mode[i] && !k_mc_apps[i].is_game) mib += 128.0f;
    return mib;
}

static float ex_mc_app_live_ram_mib(const ex_mc_rt_t *rt, uint32_t i) {
    if (i >= EX_MC_APP_COUNT) return 0.0f;
    float base = k_mc_apps[i].vram_mib * (k_mc_apps[i].is_game ? 1.65f : 4.20f);
    if (rt && rt->app_post_fx[i]) base += 96.0f;
    if (rt && rt->app_game_mode[i] && !k_mc_apps[i].is_game) base += 180.0f;
    return base;
}

static const char *ex_mc_scale_str(int32_t sidx) {
    if (sidx == 1) return "125%";
    if (sidx == 2) return "150%";
    return "100%";
}

static void ex_mc_sync_mem_saver(iui_ctx_t *ctx, ex_mc_rt_t *rt) {
    if (!ctx || !rt || !rt->app) return;
    site_app_t *app = rt->app;
    float thresh = iui_clampf(iui_sig_get_f32(ctx, rt->mem_saver_sig), 50.0f, 95.0f);
    int32_t sel_kind = iui_sig_get_i32(ctx, app->ex_mc_sel_kind);
    int32_t hw_idx   = iui_sig_get_i32(ctx, app->ex_mc_sel_hw_idx);
    bool is_apu = (sel_kind == 3 && hw_idx == 1);
    float frac  = is_apu ? iui_sig_get_f32(ctx, app->ex_mc_apu_frac)
                         : iui_sig_get_f32(ctx, app->ex_mc_rtx_frac);
    float vram_pct = frac * 100.0f;
    bool over = (vram_pct >= thresh);

    char b_txt[64];
    snprintf(b_txt, sizeof(b_txt), "Limit %.0f%% \xC2\xB7 VRAM %.0f%%",
             (double)thresh, (double)vram_pct);
    IUI_BATCH(ctx) {
        iui_sig_set_str(ctx, rt->mem_saver_txt, b_txt);
        iui_sig_set_str(ctx, rt->mem_warn_lbl, over ? "VRAM Over Limit" : "Headroom OK");
        iui_sig_set_i32(ctx, rt->mem_warn_tone, over ? (int32_t)IUI_TONE_WARNING : (int32_t)IUI_TONE_SUCCESS);
    }
}

static void ex_mc_bump_insp_slot_if_needed(iui_ctx_t *ctx, ex_mc_rt_t *rt, bool force_list) {
    if (!ctx || !rt || !rt->app) return;
    int32_t sel_kind = iui_sig_get_i32(ctx, rt->app->ex_mc_sel_kind);
    int32_t hw_idx   = (sel_kind == 0) ? 0 : iui_sig_get_i32(ctx, rt->app->ex_mc_sel_hw_idx);
    if (force_list) rt->insp_list_ver++;
    if (sel_kind != rt->insp_last_kind || hw_idx != rt->insp_last_hw || force_list) {
        rt->insp_last_kind = sel_kind;
        rt->insp_last_hw   = hw_idx;
        int32_t key = (rt->insp_list_ver << 6) | ((sel_kind & 0x7) << 3) | (hw_idx & 0x7);
        iui_sig_set_i32(ctx, rt->insp_slot_sig, key);
    }
}

static void ex_mc_recompute_signals(iui_ctx_t *ctx, ex_mc_rt_t *rt, bool force_insp_list) {
    if (!ctx || !rt || !rt->app) return;
    site_app_t *app = rt->app;

    bool    db  = iui_sig_get_bool(ctx, app->ex_mc_direct_bypass);
    int32_t flt = iui_sig_get_i32(ctx, app->ex_mc_filter);
    int32_t sel = iui_sig_get_i32(ctx, app->ex_mc_selected);
    if (sel < 0 || (uint32_t)sel >= EX_MC_APP_COUNT) sel = 0;
    int32_t sel_kind = iui_sig_get_i32(ctx, app->ex_mc_sel_kind);
    int32_t hw_idx   = iui_sig_get_i32(ctx, app->ex_mc_sel_hw_idx);
    int32_t policy   = iui_sig_get_i32(ctx, rt->gpu_policy_sig);

    float rtx_mib = (policy == 1) ? 2180.0f : 615.0f;
    float apu_mib = 104.0f;
    float ram_mib = 6840.0f;
    float ccd1_pct = 12.0f;
    float ccd2_pct = 1.0f;
    uint32_t rtx_apps = 0u, apu_apps = 0u;
    uint32_t saving_dgpu = 0u;
    uint32_t visible_cnt = 0u;
    bool any_bypass = false;

    for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
        float app_vram = ex_mc_app_live_vram_mib(rt, i);
        ram_mib += ex_mc_app_live_ram_mib(rt, i);
        if (ex_mc_app_visible_in_filter(rt, app, flt, i)) visible_cnt++;
        if (app->ex_mc_app_gpu[i] == 0) {
            rtx_mib += app_vram;
            rtx_apps++;
        } else {
            apu_mib += app_vram * 0.55f;
            apu_apps++;
            if (k_mc_apps[i].on_ext_mon) saving_dgpu++;
        }
        if (app->ex_mc_app_ccd[i] == 0) ccd1_pct += k_mc_apps[i].cpu_load_pct;
        else if (app->ex_mc_app_ccd[i] == 1) ccd2_pct += k_mc_apps[i].cpu_load_pct;
        else { ccd1_pct += k_mc_apps[i].cpu_load_pct * 0.4f; ccd2_pct += k_mc_apps[i].cpu_load_pct * 0.6f; }
        if (ex_mc_app_is_direct_bypass(rt, app, ctx, i)) any_bypass = true;
    }

    if (rtx_mib > 7980.0f) rtx_mib = 7980.0f;
    if (apu_mib > 504.0f)  apu_mib = 504.0f;
    ccd1_pct = iui_clampf(ccd1_pct, 4.0f, 98.0f);
    ccd2_pct = iui_clampf(ccd2_pct, 4.0f, 98.0f);

    float rtx_gib = rtx_mib / 1024.0f;
    float ram_gb  = iui_clampf(ram_mib / 1024.0f, 4.0f, 31.2f);
    float ram_f   = iui_clampf(ram_gb / 32.0f, 0.10f, 0.98f);
    int   rtx_w   = (int)(12.0f + (rtx_mib / 8192.0f) * 86.0f + (db ? 0.0f : 4.0f));
    int   rtx_u   = (int)iui_clampf((rtx_mib / 8192.0f) * 165.0f, 8.0f, 99.0f);
    int   apu_w   = (int)(3.0f + (apu_mib / 512.0f) * 4.0f);
    int   apu_u   = (int)iui_clampf((apu_mib / 512.0f) * 26.0f, 4.0f, 88.0f);

    char b_db[40], b_open[24], b_sav_t[48], b_sav_d[96];
    char b_rtx_v[40], b_rtx_s[48], b_apu_v[40], b_apu_s[48];
    char b_c1[16], b_c2[16], b_sm[64], b_ram_p[16], b_ram_s[40];

    snprintf(b_db, sizeof(b_db), "Direct Bypass: %s", db ? "On" : "Off");
    snprintf(b_open, sizeof(b_open), "%u open", visible_cnt);
    snprintf(b_sav_t, sizeof(b_sav_t), "%u %s Saving Gaming GPU",
             saving_dgpu, saving_dgpu == 1u ? "App" : "Apps");
    snprintf(b_sav_d, sizeof(b_sav_d), "%s",
             saving_dgpu > 0u
                 ? "Running on integrated graphics to keep gaming memory free and fans quiet."
                 : "All external-monitor apps are on the gaming GPU. Move desktop apps to save VRAM.");
    snprintf(b_rtx_v, sizeof(b_rtx_v), "%.1f / 8.0 GiB", (double)rtx_gib);
    snprintf(b_rtx_s, sizeof(b_rtx_s), "%u %s \xC2\xB7 %d W \xC2\xB7 %d%%",
             rtx_apps, rtx_apps == 1u ? "app" : "apps", rtx_w, rtx_u);
    snprintf(b_apu_v, sizeof(b_apu_v), "%.0f / 512 MiB", (double)apu_mib);
    snprintf(b_apu_s, sizeof(b_apu_s), "%u %s \xC2\xB7 %d W \xC2\xB7 %d%%",
             apu_apps, apu_apps == 1u ? "app" : "apps", apu_w, apu_u);
    snprintf(b_c1, sizeof(b_c1), "%.0f%%", (double)ccd1_pct);
    snprintf(b_c2, sizeof(b_c2), "%.0f%%", (double)ccd2_pct);
    snprintf(b_ram_p, sizeof(b_ram_p), "%.0f%%", (double)(ram_f * 100.0f));
    snprintf(b_ram_s, sizeof(b_ram_s), "%.1f / 32.0 GB DDR5", (double)ram_gb);
    snprintf(b_sm, sizeof(b_sm), "DISP-EXT-1 \xC2\xB7 144 FPS \xC2\xB7 %s",
             any_bypass ? "6.9ms" : "7.4ms");

    char b_kicker[40], b_iname[64], b_im[96], b_ibody[256];
    if (sel_kind == 1) {
        int ci = (hw_idx == 1) ? 1 : 0;
        snprintf(b_kicker, sizeof(b_kicker), "PROCESSOR CORE GROUP");
        snprintf(b_iname, sizeof(b_iname), "Core Group %d (CCD %d)", ci + 1, ci);
        snprintf(b_im, sizeof(b_im), "%s \xC2\xB7 %.0f%% load \xC2\xB7 32 MiB L3",
                 ci == 0 ? "Cores 0-7 / 16-23" : "Cores 8-15 / 24-31",
                 (double)(ci == 0 ? ccd1_pct : ccd2_pct));
        snprintf(b_ibody, sizeof(b_ibody),
                 "Shared 32 MiB L3 cache domain. Drag any app onto CCD %d or migrate pinned workloads below.",
                 ci);
    } else if (sel_kind == 2) {
        snprintf(b_kicker, sizeof(b_kicker), "SYSTEM MEMORY");
        snprintf(b_iname, sizeof(b_iname), "32 GB DDR5");
        snprintf(b_im, sizeof(b_im), "%.1f / 32.0 GB (%.0f%%) \xC2\xB7 Swap 0 MiB",
                 (double)ram_gb, (double)(ram_f * 100.0f));
        snprintf(b_ibody, sizeof(b_ibody),
                 "Unified main memory shared with Radeon 610M integrated graphics. Click any app below to inspect routing.");
    } else if (sel_kind == 3) {
        int gi = (hw_idx == 1) ? 1 : 0;
        snprintf(b_kicker, sizeof(b_kicker), "GRAPHICS CARD");
        snprintf(b_iname, sizeof(b_iname), "%s", gi == 0 ? "NVIDIA RTX 5060" : "AMD Radeon 610M");
        snprintf(b_im, sizeof(b_im), "VRAM %s \xC2\xB7 %s",
                 gi == 0 ? b_rtx_v : b_apu_v, gi == 0 ? b_rtx_s : b_apu_s);
        snprintf(b_ibody, sizeof(b_ibody), "%s",
                 gi == 0 ? "Discrete gaming GPU wired to DISP-EXT-1. Drop apps on this card or tune policy below."
                         : "Integrated APU wired to DISP-INT-1; offloads desktop apps to keep RTX 5060 VRAM free.");
    } else if (sel_kind == 4) {
        int mi = (hw_idx == 1) ? 1 : 0;
        snprintf(b_kicker, sizeof(b_kicker), "DISPLAY OUTPUT");
        snprintf(b_iname, sizeof(b_iname), "%s", mi == 0 ? "DISP-EXT-1" : "DISP-INT-1");
        snprintf(b_im, sizeof(b_im), "%s \xC2\xB7 %s \xC2\xB7 %s",
                 mi == 0 ? "2560x1440 \xC2\xB7 144 Hz" : "2560x1600 \xC2\xB7 165 Hz",
                 ex_mc_scale_str(rt->mon_scale[mi]),
                 rt->mon_vrr[mi] ? "VRR On" : "VRR Off");
        snprintf(b_ibody, sizeof(b_ibody), "%s",
                 mi == 0
                     ? (any_bypass ? "Wired to RTX 5060. Zero-copy Direct Bypass scanout is active for lowest frame latency."
                                   : "Wired to RTX 5060. Running through linear composited output.")
                     : "Wired to Radeon 610M integrated graphics. Runs desktop apps at 0 MiB discrete GPU VRAM.");
    } else {
        snprintf(b_kicker, sizeof(b_kicker), "APP ROUTING");
        snprintf(b_iname, sizeof(b_iname), "%s", k_mc_apps[sel].name);
        snprintf(b_im, sizeof(b_im), "%s \xC2\xB7 %s",
                 k_mc_apps[sel].mem_str,
                 k_mc_apps[sel].on_ext_mon ? "DISP-EXT-1" : "DISP-INT-1");
        snprintf(b_ibody, sizeof(b_ibody), "Drag cards onto any GPU or CCD, or adjust affinity and switches below.");
    }

    int32_t mon_i = (sel_kind == 4 && hw_idx == 1) ? 1 : 0;

    app->ex_mc_syncing = true;
    IUI_BATCH(ctx) {
        iui_sig_set_str(ctx, app->ex_mc_bypass_pill, b_db);
        iui_sig_set_str(ctx, app->ex_mc_open_lbl, b_open);
        iui_sig_set_str(ctx, app->ex_mc_bypass_title,
                        any_bypass ? "Direct Bypass Active" : "Composited Output");
        iui_sig_set_str(ctx, app->ex_mc_bypass_desc,
                        any_bypass
                            ? "Your fullscreen game is talking straight to the monitor for lowest lag."
                            : "Enable Direct Bypass and assign a Game Mode app to RTX 5060 for zero-copy scanout.");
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
        iui_sig_set_str(ctx, rt->ram_pct_txt, b_ram_p);
        iui_sig_set_str(ctx, rt->ram_sub_txt, b_ram_s);
        iui_sig_set_f32(ctx, rt->ram_frac, ram_f);
        iui_sig_set_str(ctx, app->ex_mc_smooth_stats, b_sm);
        iui_sig_set_f32(ctx, app->ex_mc_rtx_frac, iui_clampf(rtx_mib / 8192.0f, 0.04f, 1.0f));
        iui_sig_set_f32(ctx, app->ex_mc_apu_frac, iui_clampf(apu_mib / 512.0f, 0.08f, 1.0f));
        iui_sig_set_f32(ctx, app->ex_mc_ccd1_frac, ccd1_pct / 100.0f);
        iui_sig_set_f32(ctx, app->ex_mc_ccd2_frac, ccd2_pct / 100.0f);
        iui_sig_set_i32(ctx, app->ex_mc_gpu_sel, app->ex_mc_app_gpu[sel]);
        iui_sig_set_i32(ctx, app->ex_mc_ccd_sel, app->ex_mc_app_ccd[sel]);
        iui_sig_set_bool(ctx, rt->app_game_mode_sig, rt->app_game_mode[sel]);
        iui_sig_set_bool(ctx, rt->app_post_fx_sig, rt->app_post_fx[sel]);
        iui_sig_set_bool(ctx, rt->app_remember_sig, rt->app_remember_rule[sel]);
        iui_sig_set_i32(ctx, rt->mon_scale_sig, rt->mon_scale[mon_i]);
        iui_sig_set_bool(ctx, rt->mon_vrr_sig, rt->mon_vrr[mon_i]);
        iui_sig_set_i32(ctx, app->ex_mc_rev, iui_sig_get_i32(ctx, app->ex_mc_rev) + 1);
    }
    app->ex_mc_syncing = false;
    ex_mc_sync_mem_saver(ctx, rt);
    ex_mc_bump_insp_slot_if_needed(ctx, rt, force_insp_list);
}

static void ex_mc_push_toast(iui_ctx_t *ctx, site_app_t *app, const char *msg, iui_tone_t tone) {
    if (!ctx || !app || !msg) return;
    iui_toast_mgr_t *tm = iui_win_toasts(ctx, app->win);
    if (tm) iui_toast_push(tm, msg, tone, 2200u);
}

static void ex_mc_on_toggle_bypass(iui_ev_t *ev, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app) return;
    bool cur = iui_sig_get_bool(ev->ctx, rt->app->ex_mc_direct_bypass);
    iui_sig_set_bool(ev->ctx, rt->app->ex_mc_direct_bypass, !cur);
    ex_mc_recompute_signals(ev->ctx, rt, false);
}

static void ex_mc_on_bypass_switch(iui_ctx_t *ctx, bool checked, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app || rt->app->ex_mc_syncing) return;
    iui_sig_set_bool(ctx, rt->app->ex_mc_direct_bypass, checked);
    ex_mc_recompute_signals(ctx, rt, false);
}

static void ex_mc_on_reset_topology(iui_ev_t *ev, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app) return;
    site_app_t *app = rt->app;
    app->ex_mc_app_gpu[0] = 0; app->ex_mc_app_ccd[0] = 0;
    app->ex_mc_app_gpu[1] = 1; app->ex_mc_app_ccd[1] = 1;
    app->ex_mc_app_gpu[2] = 1; app->ex_mc_app_ccd[2] = 1;
    app->ex_mc_app_gpu[3] = 1; app->ex_mc_app_ccd[3] = 1;
    app->ex_mc_app_gpu[4] = 1; app->ex_mc_app_ccd[4] = 2;
    for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
        rt->app_game_mode[i]     = k_mc_apps[i].is_game;
        rt->app_post_fx[i]       = (i == 0u || i == 1u);
        rt->app_remember_rule[i] = (i == 0u || i == 1u);
    }
    rt->mon_scale[0] = 0; rt->mon_vrr[0] = true;
    rt->mon_scale[1] = 1; rt->mon_vrr[1] = false;
    IUI_BATCH(ev->ctx) {
        iui_sig_set_bool(ev->ctx, app->ex_mc_direct_bypass, true);
        iui_sig_set_i32(ev->ctx, app->ex_mc_filter, 0);
        iui_sig_set_i32(ev->ctx, app->ex_mc_selected, 0);
        iui_sig_set_i32(ev->ctx, app->ex_mc_sel_kind, 0);
        iui_sig_set_i32(ev->ctx, app->ex_mc_sel_hw_idx, 0);
        iui_sig_set_i32(ev->ctx, rt->gpu_policy_sig, 0);
        iui_sig_set_f32(ev->ctx, rt->mem_saver_sig, 75.0f);
    }
    ex_mc_recompute_signals(ev->ctx, rt, true);
    ex_mc_push_toast(ev->ctx, app, "Topology routing reset to defaults", IUI_TONE_ACCENT);
}

static void ex_mc_on_filter_change(iui_ctx_t *ctx, int32_t idx, void *ud) {
    (void)idx;
    ex_mc_recompute_signals(ctx, (ex_mc_rt_t *)ud, false);
}

static void ex_mc_on_gpu_change(iui_ctx_t *ctx, int32_t idx, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app || rt->app->ex_mc_syncing) return;
    int32_t sel = iui_sig_get_i32(ctx, rt->app->ex_mc_selected);
    if (sel < 0 || (uint32_t)sel >= EX_MC_APP_COUNT) return;
    rt->app->ex_mc_app_gpu[sel] = (idx == 0) ? 0 : 1;
    ex_mc_recompute_signals(ctx, rt, false);
}

static void ex_mc_on_ccd_change(iui_ctx_t *ctx, int32_t idx, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app || rt->app->ex_mc_syncing) return;
    int32_t sel = iui_sig_get_i32(ctx, rt->app->ex_mc_selected);
    if (sel < 0 || (uint32_t)sel >= EX_MC_APP_COUNT) return;
    if (idx < 0 || idx > 2) idx = 2;
    rt->app->ex_mc_app_ccd[sel] = idx;
    ex_mc_recompute_signals(ctx, rt, false);
}

static void ex_mc_on_app_game_mode(iui_ctx_t *ctx, bool checked, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app || rt->app->ex_mc_syncing) return;
    int32_t sel = iui_sig_get_i32(ctx, rt->app->ex_mc_selected);
    if (sel < 0 || (uint32_t)sel >= EX_MC_APP_COUNT) return;
    rt->app_game_mode[sel] = checked;
    ex_mc_recompute_signals(ctx, rt, false);
}

static void ex_mc_on_app_post_fx(iui_ctx_t *ctx, bool checked, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app || rt->app->ex_mc_syncing) return;
    int32_t sel = iui_sig_get_i32(ctx, rt->app->ex_mc_selected);
    if (sel < 0 || (uint32_t)sel >= EX_MC_APP_COUNT) return;
    rt->app_post_fx[sel] = checked;
    ex_mc_recompute_signals(ctx, rt, false);
}

static void ex_mc_on_app_remember(iui_ctx_t *ctx, bool checked, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app || rt->app->ex_mc_syncing) return;
    int32_t sel = iui_sig_get_i32(ctx, rt->app->ex_mc_selected);
    if (sel < 0 || (uint32_t)sel >= EX_MC_APP_COUNT) return;
    rt->app_remember_rule[sel] = checked;
    ex_mc_recompute_signals(ctx, rt, false);
}

static void ex_mc_on_gpu_policy(iui_ctx_t *ctx, int32_t idx, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app || rt->app->ex_mc_syncing) return;
    site_app_t *app = rt->app;
    for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
        if (idx == 0) {
            /* Balanced: Game Mode apps on RTX 5060, desktop apps on Radeon 610M */
            app->ex_mc_app_gpu[i] = ex_mc_app_is_game(rt, i) ? 0 : 1;
        } else if (idx == 1) {
            /* dGPU Only: all eligible apps onto RTX 5060 */
            app->ex_mc_app_gpu[i] = 0;
        } else {
            /* APU Eco: offload all apps onto Radeon 610M to keep dGPU idle */
            app->ex_mc_app_gpu[i] = 1;
        }
    }
    ex_mc_recompute_signals(ctx, rt, false);
    const char *pname = (idx == 1) ? "dGPU Only (RTX 5060)"
                                   : (idx == 2 ? "APU Eco (Radeon 610M)" : "Balanced");
    char msg[96];
    snprintf(msg, sizeof(msg), "Desktop policy -> %s", pname);
    ex_mc_push_toast(ctx, app, msg, idx == 1 ? IUI_TONE_WARNING : IUI_TONE_SUCCESS);
}

static void ex_mc_on_mon_scale(iui_ctx_t *ctx, int32_t idx, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app || rt->app->ex_mc_syncing) return;
    int32_t mi = (iui_sig_get_i32(ctx, rt->app->ex_mc_sel_hw_idx) == 1) ? 1 : 0;
    if (idx < 0 || idx > 2) idx = 0;
    rt->mon_scale[mi] = idx;
    ex_mc_recompute_signals(ctx, rt, false);
}

static void ex_mc_on_mon_vrr(iui_ctx_t *ctx, bool checked, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app || rt->app->ex_mc_syncing) return;
    int32_t mi = (iui_sig_get_i32(ctx, rt->app->ex_mc_sel_hw_idx) == 1) ? 1 : 0;
    rt->mon_vrr[mi] = checked;
    ex_mc_recompute_signals(ctx, rt, false);
}

static void ex_mc_on_migrate_ccd(iui_ev_t *ev, void *ud) {
    ex_mc_migrate_ud_t *mu = (ex_mc_migrate_ud_t *)ud;
    if (!mu || !mu->rt || !mu->rt->app || mu->app_idx >= EX_MC_APP_COUNT) return;
    mu->rt->app->ex_mc_app_ccd[mu->app_idx] = mu->dst_ccd;
    ex_mc_recompute_signals(ev->ctx, mu->rt, true);
    char msg[96];
    snprintf(msg, sizeof(msg), "Migrated %s -> CCD %d", k_mc_apps[mu->app_idx].name, mu->dst_ccd);
    ex_mc_push_toast(ev->ctx, mu->rt->app, msg, IUI_TONE_ACCENT);
}

static void ex_mc_mem_saver_effect(iui_ctx_t *ctx, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app) return;
    (void)iui_sig_get_f32(ctx, rt->mem_saver_sig);
    (void)iui_sig_get_f32(ctx, rt->app->ex_mc_rtx_frac);
    (void)iui_sig_get_f32(ctx, rt->app->ex_mc_apu_frac);
    (void)iui_sig_get_i32(ctx, rt->app->ex_mc_sel_kind);
    (void)iui_sig_get_i32(ctx, rt->app->ex_mc_sel_hw_idx);
    ex_mc_sync_mem_saver(ctx, rt);
}

static void ex_mc_apply_selection(iui_ctx_t *ctx, ex_mc_select_ud_t *su) {
    if (!su || !su->app || !su->rt) return;
    IUI_BATCH(ctx) {
        iui_sig_set_i32(ctx, su->app->ex_mc_sel_kind, su->kind);
        if (su->kind == 0) iui_sig_set_i32(ctx, su->app->ex_mc_selected, su->idx);
        else               iui_sig_set_i32(ctx, su->app->ex_mc_sel_hw_idx, su->idx);
    }
    ex_mc_recompute_signals(ctx, su->rt, false);
    if (iui_sig_get_i32(ctx, su->rt->mode_sig) != 0) {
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

/* Determine whether an app's ribbons are spotlighted given the hovered or dragged node */
static bool ex_mc_app_is_spotlighted(const site_app_t *app, int32_t fkind, int32_t fidx, uint32_t app_i) {
    if (fkind < 0) return true;
    if (fkind == 0) return (int32_t)app_i == fidx;
    if (fkind == 1) return app->ex_mc_app_ccd[app_i] == fidx;
    if (fkind == 2) return app->ex_mc_app_gpu[app_i] == 1;
    if (fkind == 3) return app->ex_mc_app_gpu[app_i] == fidx;
    if (fkind == 4) return k_mc_apps[app_i].on_ext_mon == (fidx == 0);
    return false;
}

static void ex_mc_sync_ribbons(iui_ctx_t *ctx, ex_mc_ws_t *ws) {
    if (!ctx || !ws || !ws->app || !ws->rt || !ws->has_ribbons) return;
    site_app_t *app = ws->app;
    ex_mc_rt_t *rt  = ws->rt;
    const iui_theme_t  *th  = iui_ctx_theme(ctx);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    if (!th || !tok) return;

    int32_t flt = iui_sig_get_i32(ctx, app->ex_mc_filter);
    iui_rgba_t c_cyan    = ex_col_cyan(th);
    iui_rgba_t c_green   = th->green;
    iui_rgba_t c_crimson = th->crimson;
    iui_rgba_t c_amber   = th->amber;
    iui_rgba_t c_purple  = th->purple;

    int32_t fkind = -1, fidx = -1;
    if (ws->drag_app_idx >= 0) {
        fkind = 0;
        fidx  = ws->drag_app_idx;
    } else if (ws->hover_kind >= 0) {
        fkind = ws->hover_kind;
        fidx  = ws->hover_idx;
    }
    bool spotlight = (fkind >= 0);

    bool any_bypass    = false;
    bool any_cross_ext = false;
    bool any_cross_int = false;
    uint32_t vis_slots[EX_MC_APP_COUNT];
    uint32_t vis_count = 0u;
    for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
        bool vis     = ex_mc_app_visible_in_filter(rt, app, flt, i);
        bool on_dgpu = (app->ex_mc_app_gpu[i] == 0);
        if (ex_mc_app_is_direct_bypass(rt, app, ctx, i)) any_bypass = true;
        if (k_mc_apps[i].on_ext_mon && !on_dgpu)         any_cross_ext = true;
        if (!k_mc_apps[i].on_ext_mon && on_dgpu)         any_cross_int = true;
        if (vis) vis_slots[vis_count++] = i;
    }

    float port_r_hi  = spotlight ? 2.65f : 2.00f;
    float port_r_dim = 1.60f;
    float dim_a      = 0.22f;
    float hi_a       = spotlight ? 1.00f : (th->is_dark ? 0.80f : 0.86f);
    float hi_dot_a   = spotlight ? 1.00f : (th->is_dark ? 0.96f : 0.95f);
    float sw_boost   = spotlight ? 0.85f : 0.0f;

    /* Channel 1: Processor & Memory -> Open Apps */
    if (iui_node_is_alive(ctx, ws->chan_cpu) && iui_node_is_alive(ctx, ws->rib_cpu_hi)) {
        iui_rect_t ch = iui_node_rect(ctx, ws->chan_cpu);
        if (ch.w > 4.0f && ch.h > 4.0f) {
            float x0 = 3.5f;
            float x1 = ch.w - 3.5f;
            float y_ccd1 = ex_mc_card_center_y(ctx, ws->card_ccd1, ch, 0.34f);
            float y_ccd2 = ex_mc_card_center_y(ctx, ws->card_ccd2, ch, 0.56f);
            bool used_ccd1_hi = false, used_ccd2_hi = false;
            bool used_ccd1_dm = false, used_ccd2_dm = false;
            iui_path_t p_dm, p_hi;
            iui_path_init(&p_dm, iui_alloc_default());
            iui_path_init(&p_hi, iui_alloc_default());
            for (uint32_t s = 0u; s < vis_count; s++) {
                uint32_t idx = vis_slots[s];
                int32_t ccd = app->ex_mc_app_ccd[idx];
                if (ccd == 0 || ccd == 1) {
                    float y0 = (ccd == 0) ? y_ccd1 : y_ccd2;
                    float y1 = ex_mc_card_center_y(ctx, ws->app_cards[idx], ch, 0.50f);
                    bool hi = ex_mc_app_is_spotlighted(app, fkind, fidx, idx);
                    iui_path_t *dst = hi ? &p_hi : &p_dm;
                    ex_path_bezier_ribbon(dst, x0, y0, x1, y1);
                    ex_path_port_dot(dst, x1, y1, hi ? port_r_hi : port_r_dim);
                    if (ccd == 0) { if (hi) used_ccd1_hi = true; else used_ccd1_dm = true; }
                    else          { if (hi) used_ccd2_hi = true; else used_ccd2_dm = true; }
                }
            }
            if (used_ccd1_dm) ex_path_port_dot(&p_dm, x0, y_ccd1, port_r_dim);
            if (used_ccd2_dm) ex_path_port_dot(&p_dm, x0, y_ccd2, port_r_dim);
            if (used_ccd1_hi) ex_path_port_dot(&p_hi, x0, y_ccd1, port_r_hi);
            if (used_ccd2_hi) ex_path_port_dot(&p_hi, x0, y_ccd2, port_r_hi);

            iui_node_set_vector(ctx, ws->rib_cpu_dim, p_dm.cmds, p_dm.count,
                                iui_rgba_a(c_purple, dim_a), iui_rgba_a(c_purple, dim_a), 1.50f);
            iui_node_set_vector_viewbox(ctx, ws->rib_cpu_dim, ch.w, ch.h);
            iui_node_set_vector(ctx, ws->rib_cpu_hi, p_hi.cmds, p_hi.count,
                                iui_rgba_a(c_purple, hi_dot_a),
                                iui_rgba_a(c_purple, spotlight ? 1.0f : (th->is_dark ? 0.72f : 0.80f)),
                                1.85f + sw_boost);
            iui_node_set_vector_viewbox(ctx, ws->rib_cpu_hi, ch.w, ch.h);
            iui_path_free(&p_dm);
            iui_path_free(&p_hi);
        }
    }

    /* Channel 2: Open Apps -> Graphics */
    if (iui_node_is_alive(ctx, ws->chan_gpu) && iui_node_is_alive(ctx, ws->rib_gpu_cr_hi)) {
        iui_rect_t ch = iui_node_rect(ctx, ws->chan_gpu);
        if (ch.w > 4.0f && ch.h > 4.0f) {
            float x0 = 3.5f;
            float x1 = ch.w - 3.5f;
            float y_rtx = ex_mc_card_center_y(ctx, ws->card_rtx, ch, 0.36f);
            float y_apu = ex_mc_card_center_y(ctx, ws->card_apu, ch, 0.64f);
            iui_path_t cr_dm, gr_dm, cy_dm, am_dm;
            iui_path_t cr_hi, gr_hi, cy_hi, am_hi;
            iui_path_init(&cr_dm, iui_alloc_default()); iui_path_init(&gr_dm, iui_alloc_default());
            iui_path_init(&cy_dm, iui_alloc_default()); iui_path_init(&am_dm, iui_alloc_default());
            iui_path_init(&cr_hi, iui_alloc_default()); iui_path_init(&gr_hi, iui_alloc_default());
            iui_path_init(&cy_hi, iui_alloc_default()); iui_path_init(&am_hi, iui_alloc_default());
            bool d_rtx_cr = false, d_rtx_gr = false, d_rtx_am = false, d_apu_cy = false, d_apu_am = false;
            bool h_rtx_cr = false, h_rtx_gr = false, h_rtx_am = false, h_apu_cy = false, h_apu_am = false;

            for (uint32_t s = 0u; s < vis_count; s++) {
                uint32_t idx = vis_slots[s];
                float y0 = ex_mc_card_center_y(ctx, ws->app_cards[idx], ch, 0.50f);
                bool on_dgpu = (app->ex_mc_app_gpu[idx] == 0);
                float y1 = on_dgpu ? y_rtx : y_apu;
                bool hi = ex_mc_app_is_spotlighted(app, fkind, fidx, idx);
                float pr = hi ? port_r_hi : port_r_dim;

                if (ex_mc_app_is_direct_bypass(rt, app, ctx, idx)) {
                    iui_path_t *p = hi ? &cr_hi : &cr_dm;
                    ex_path_bezier_ribbon(p, x0, y0, x1, y1);
                    ex_path_port_dot(p, x0, y0, pr);
                    if (hi) h_rtx_cr = true; else d_rtx_cr = true;
                } else if (ex_mc_app_is_cross_gpu(app, idx)) {
                    iui_path_t *p = hi ? &am_hi : &am_dm;
                    ex_path_bezier_ribbon(p, x0, y0, x1, y1);
                    ex_path_port_dot(p, x0, y0, pr);
                    if (on_dgpu) { if (hi) h_rtx_am = true; else d_rtx_am = true; }
                    else         { if (hi) h_apu_am = true; else d_apu_am = true; }
                } else if (on_dgpu) {
                    iui_path_t *p = hi ? &gr_hi : &gr_dm;
                    ex_path_bezier_ribbon(p, x0, y0, x1, y1);
                    ex_path_port_dot(p, x0, y0, pr);
                    if (hi) h_rtx_gr = true; else d_rtx_gr = true;
                } else {
                    iui_path_t *p = hi ? &cy_hi : &cy_dm;
                    ex_path_bezier_ribbon(p, x0, y0, x1, y1);
                    ex_path_port_dot(p, x0, y0, pr);
                    if (hi) h_apu_cy = true; else d_apu_cy = true;
                }
            }
            if (d_rtx_cr) ex_path_port_dot(&cr_dm, x1, y_rtx, port_r_dim);
            if (d_rtx_gr) ex_path_port_dot(&gr_dm, x1, y_rtx, port_r_dim);
            if (d_rtx_am) ex_path_port_dot(&am_dm, x1, y_rtx, port_r_dim);
            if (d_apu_cy) ex_path_port_dot(&cy_dm, x1, y_apu, port_r_dim);
            if (d_apu_am) ex_path_port_dot(&am_dm, x1, y_apu, port_r_dim);
            if (h_rtx_cr) ex_path_port_dot(&cr_hi, x1, y_rtx, port_r_hi);
            if (h_rtx_gr) ex_path_port_dot(&gr_hi, x1, y_rtx, port_r_hi);
            if (h_rtx_am) ex_path_port_dot(&am_hi, x1, y_rtx, port_r_hi);
            if (h_apu_cy) ex_path_port_dot(&cy_hi, x1, y_apu, port_r_hi);
            if (h_apu_am) ex_path_port_dot(&am_hi, x1, y_apu, port_r_hi);

            iui_node_set_vector(ctx, ws->rib_gpu_cr_dim, cr_dm.cmds, cr_dm.count, iui_rgba_a(c_crimson, dim_a), iui_rgba_a(c_crimson, dim_a), 1.55f);
            iui_node_set_vector_viewbox(ctx, ws->rib_gpu_cr_dim, ch.w, ch.h);
            iui_node_set_vector(ctx, ws->rib_gpu_gr_dim, gr_dm.cmds, gr_dm.count, iui_rgba_a(c_green,   dim_a), iui_rgba_a(c_green,   dim_a), 1.50f);
            iui_node_set_vector_viewbox(ctx, ws->rib_gpu_gr_dim, ch.w, ch.h);
            iui_node_set_vector(ctx, ws->rib_gpu_cy_dim, cy_dm.cmds, cy_dm.count, iui_rgba_a(c_cyan,    dim_a), iui_rgba_a(c_cyan,    dim_a), 1.50f);
            iui_node_set_vector_viewbox(ctx, ws->rib_gpu_cy_dim, ch.w, ch.h);
            iui_node_set_vector(ctx, ws->rib_gpu_am_dim, am_dm.cmds, am_dm.count, iui_rgba_a(c_amber,   dim_a), iui_rgba_a(c_amber,   dim_a), 1.50f);
            iui_node_set_vector_viewbox(ctx, ws->rib_gpu_am_dim, ch.w, ch.h);

            iui_node_set_vector(ctx, ws->rib_gpu_cr_hi, cr_hi.cmds, cr_hi.count, iui_rgba_a(c_crimson, hi_dot_a), iui_rgba_a(c_crimson, hi_a), 2.15f + sw_boost);
            iui_node_set_vector_viewbox(ctx, ws->rib_gpu_cr_hi, ch.w, ch.h);
            iui_node_set_vector(ctx, ws->rib_gpu_gr_hi, gr_hi.cmds, gr_hi.count, iui_rgba_a(c_green,   hi_dot_a), iui_rgba_a(c_green,   hi_a), 1.95f + sw_boost);
            iui_node_set_vector_viewbox(ctx, ws->rib_gpu_gr_hi, ch.w, ch.h);
            iui_node_set_vector(ctx, ws->rib_gpu_cy_hi, cy_hi.cmds, cy_hi.count, iui_rgba_a(c_cyan,    hi_dot_a), iui_rgba_a(c_cyan,    hi_a), 1.90f + sw_boost);
            iui_node_set_vector_viewbox(ctx, ws->rib_gpu_cy_hi, ch.w, ch.h);
            iui_node_set_vector(ctx, ws->rib_gpu_am_hi, am_hi.cmds, am_hi.count, iui_rgba_a(c_amber,   hi_dot_a), iui_rgba_a(c_amber,   hi_a), 1.90f + sw_boost);
            iui_node_set_vector_viewbox(ctx, ws->rib_gpu_am_hi, ch.w, ch.h);

            iui_path_free(&cr_dm); iui_path_free(&gr_dm); iui_path_free(&cy_dm); iui_path_free(&am_dm);
            iui_path_free(&cr_hi); iui_path_free(&gr_hi); iui_path_free(&cy_hi); iui_path_free(&am_hi);
        }
    }

    /* Channel 3: Graphics -> Monitors */
    if (iui_node_is_alive(ctx, ws->chan_mon) && iui_node_is_alive(ctx, ws->rib_mon_dgpu_hi)) {
        iui_rect_t ch = iui_node_rect(ctx, ws->chan_mon);
        if (ch.w > 4.0f && ch.h > 4.0f) {
            float x0 = 3.5f;
            float x1 = ch.w - 3.5f;
            float y_rtx = ex_mc_card_center_y(ctx, ws->card_rtx, ch, 0.36f);
            float y_apu = ex_mc_card_center_y(ctx, ws->card_apu, ch, 0.64f);
            float y_ext = ex_mc_card_center_y(ctx, ws->card_ext, ch, 0.36f);
            float y_int = ex_mc_card_center_y(ctx, ws->card_int, ch, 0.64f);

            bool hi_dgpu = !spotlight, hi_apu = !spotlight;
            bool hi_xext = !spotlight, hi_xint = !spotlight;
            if (spotlight) {
                if (fkind == 3) {
                    hi_dgpu = (fidx == 0);
                    hi_apu  = (fidx == 1);
                    hi_xext = (fidx == 1);
                    hi_xint = (fidx == 0);
                } else if (fkind == 4) {
                    hi_dgpu = (fidx == 0);
                    hi_apu  = (fidx == 1);
                    hi_xext = (fidx == 0);
                    hi_xint = (fidx == 1);
                } else if (fkind == 2) {
                    hi_apu  = true;
                    hi_xext = any_cross_ext;
                } else {
                    for (uint32_t s = 0u; s < vis_count; s++) {
                        uint32_t idx = vis_slots[s];
                        if (!ex_mc_app_is_spotlighted(app, fkind, fidx, idx)) continue;
                        bool on_dgpu = (app->ex_mc_app_gpu[idx] == 0);
                        if (k_mc_apps[idx].on_ext_mon) {
                            hi_dgpu = true;
                            if (!on_dgpu) hi_xext = true;
                        } else {
                            hi_apu = true;
                            if (on_dgpu) hi_xint = true;
                        }
                    }
                }
            }

            iui_path_t d_dm, a_dm, x_dm, d_hi, a_hi, x_hi;
            iui_path_init(&d_dm, iui_alloc_default()); iui_path_init(&a_dm, iui_alloc_default()); iui_path_init(&x_dm, iui_alloc_default());
            iui_path_init(&d_hi, iui_alloc_default()); iui_path_init(&a_hi, iui_alloc_default()); iui_path_init(&x_hi, iui_alloc_default());

            {
                iui_path_t *p = hi_dgpu ? &d_hi : &d_dm;
                float pr = hi_dgpu ? port_r_hi : port_r_dim;
                ex_path_bezier_ribbon(p, x0, y_rtx, x1, y_ext);
                ex_path_port_dot(p, x0, y_rtx, pr);
                ex_path_port_dot(p, x1, y_ext, pr);
            }
            {
                iui_path_t *p = hi_apu ? &a_hi : &a_dm;
                float pr = hi_apu ? port_r_hi : port_r_dim;
                ex_path_bezier_ribbon(p, x0, y_apu, x1, y_int);
                ex_path_port_dot(p, x0, y_apu, pr);
                ex_path_port_dot(p, x1, y_int, pr);
            }
            if (any_cross_ext) {
                iui_path_t *p = hi_xext ? &x_hi : &x_dm;
                float pr = (hi_xext ? port_r_hi : port_r_dim) * 0.90f;
                float cy0 = iui_clampf(y_apu - 9.0f, 6.0f, ch.h - 6.0f);
                float cy1 = iui_clampf(y_ext + 10.0f, 6.0f, ch.h - 6.0f);
                ex_path_dashed_bezier(p, x0, cy0, x1, cy1, 14u);
                ex_path_port_dot(p, x0, cy0, pr);
                ex_path_port_dot(p, x1, cy1, pr);
            }
            if (any_cross_int) {
                iui_path_t *p = hi_xint ? &x_hi : &x_dm;
                float pr = (hi_xint ? port_r_hi : port_r_dim) * 0.90f;
                float cy0 = iui_clampf(y_rtx + 9.0f, 6.0f, ch.h - 6.0f);
                float cy1 = iui_clampf(y_int - 10.0f, 6.0f, ch.h - 6.0f);
                ex_path_dashed_bezier(p, x0, cy0, x1, cy1, 14u);
                ex_path_port_dot(p, x0, cy0, pr);
                ex_path_port_dot(p, x1, cy1, pr);
            }

            iui_rgba_t dgpu_col = any_bypass ? c_crimson : c_green;
            float mon_hi_a = spotlight ? 1.00f : 0.86f;
            iui_node_set_vector(ctx, ws->rib_mon_dgpu_dim,  d_dm.cmds, d_dm.count, iui_rgba_a(dgpu_col, dim_a), iui_rgba_a(dgpu_col, dim_a), 1.55f);
            iui_node_set_vector_viewbox(ctx, ws->rib_mon_dgpu_dim, ch.w, ch.h);
            iui_node_set_vector(ctx, ws->rib_mon_apu_dim,   a_dm.cmds, a_dm.count, iui_rgba_a(c_cyan,   dim_a), iui_rgba_a(c_cyan,   dim_a), 1.50f);
            iui_node_set_vector_viewbox(ctx, ws->rib_mon_apu_dim, ch.w, ch.h);
            iui_node_set_vector(ctx, ws->rib_mon_cross_dim, x_dm.cmds, x_dm.count, iui_rgba_a(c_amber,  dim_a), iui_rgba_a(c_amber,  dim_a), 1.45f);
            iui_node_set_vector_viewbox(ctx, ws->rib_mon_cross_dim, ch.w, ch.h);

            iui_node_set_vector(ctx, ws->rib_mon_dgpu_hi,  d_hi.cmds, d_hi.count, iui_rgba_a(dgpu_col, hi_dot_a), iui_rgba_a(dgpu_col, mon_hi_a), 2.25f + sw_boost);
            iui_node_set_vector_viewbox(ctx, ws->rib_mon_dgpu_hi, ch.w, ch.h);
            iui_node_set_vector(ctx, ws->rib_mon_apu_hi,   a_hi.cmds, a_hi.count, iui_rgba_a(c_cyan,   hi_dot_a), iui_rgba_a(c_cyan,   mon_hi_a), 2.05f + sw_boost);
            iui_node_set_vector_viewbox(ctx, ws->rib_mon_apu_hi, ch.w, ch.h);
            iui_node_set_vector(ctx, ws->rib_mon_cross_hi, x_hi.cmds, x_hi.count, iui_rgba_a(c_amber,  hi_dot_a), iui_rgba_a(c_amber,  mon_hi_a), 1.85f + sw_boost);
            iui_node_set_vector_viewbox(ctx, ws->rib_mon_cross_hi, ch.w, ch.h);

            iui_path_free(&d_dm); iui_path_free(&a_dm); iui_path_free(&x_dm);
            iui_path_free(&d_hi); iui_path_free(&a_hi); iui_path_free(&x_hi);
        }
    }
}

/* Paint-only card selection, drop-zone glow, and dragged-source dimming (0 layout passes!) */
static void ex_mc_sync_card_visuals(iui_ctx_t *ctx, ex_mc_ws_t *ws) {
    if (!ctx || !ws || !ws->app) return;
    site_app_t *app = ws->app;
    const iui_theme_t  *th  = iui_ctx_theme(ctx);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    if (!th || !tok) return;

    int32_t sel      = iui_sig_get_i32(ctx, app->ex_mc_selected);
    int32_t sel_kind = iui_sig_get_i32(ctx, app->ex_mc_sel_kind);
    int32_t hw_idx   = iui_sig_get_i32(ctx, app->ex_mc_sel_hw_idx);
    bool dragging    = (ws->drag_app_idx >= 0);

    iui_rgba_t c_cyan   = ex_col_cyan(th);
    iui_rgba_t c_green  = th->green;
    iui_rgba_t c_amber  = th->amber;
    iui_rgba_t c_purple = th->purple;

    iui_node_t hw_cards[7] = {
        ws->card_ccd1, ws->card_ccd2, ws->card_ram,
        ws->card_rtx,  ws->card_apu,  ws->card_ext, ws->card_int
    };
    int32_t hw_kinds[7] = { 1, 1, 2, 3, 3, 4, 4 };
    int32_t hw_idxs[7]  = { 0, 1, 0, 0, 1, 0, 1 };
    /* Drop target id: 0=RTX, 1=Radeon, 2=CCD 0, 3=CCD 1, -1=not a drop target */
    int32_t drop_ids[7] = { 2, 3, -1, 0, 1, -1, -1 };
    iui_rgba_t hw_cols[7] = { c_purple, c_purple, c_cyan, c_green, c_cyan, c_green, c_cyan };

    for (int hi = 0; hi < 7; hi++) {
        if (!iui_node_is_alive(ctx, hw_cards[hi])) continue;
        bool hsel = (sel_kind == hw_kinds[hi] && hw_idx == hw_idxs[hi]);
        int32_t did = drop_ids[hi];
        bool is_drop_zone   = dragging && (did >= 0);
        bool is_drop_active = is_drop_zone && (ws->drag_over_target == did);

        iui_style_t st = *iui_node_get_style(ctx, hw_cards[hi]);
        st.bg_kind    = IUI_BG_SOLID;
        st.bg_tok     = IUI_TOK_NONE;
        st.border_tok = IUI_TOK_NONE;

        if (is_drop_zone) {
            /* Unmistakable glowing cyan (GPU) / amber (CCD) drop-zone highlight — 100% paint-only! */
            iui_rgba_t dcol = (did <= 1) ? c_cyan : c_amber;
            float mix_amt = is_drop_active ? (tok->is_dark ? 0.28f : 0.19f)
                                           : (tok->is_dark ? 0.14f : 0.09f);
            st.bg_color     = iui_rgba_mix(tok->surface_card, dcol, mix_amt);
            st.border_color = iui_wcag_adapt_fg(dcol, tok->surface_base, th, 4.6f);
            st.border_w     = is_drop_active ? 2.5f : 2.0f;
            st.shadow.enabled = true;
            st.shadow.ox      = 0.0f;
            st.shadow.oy      = 0.0f;
            st.shadow.blur    = is_drop_active ? 16.0f : 8.0f;
            st.shadow.spread  = is_drop_active ? 2.0f  : 0.5f;
            st.shadow.color   = iui_rgba_a(dcol, is_drop_active ? 0.42f : 0.22f);
        } else {
            st.bg_color = hsel
                ? iui_rgba_mix(tok->surface_card, hw_cols[hi], tok->is_dark ? 0.16f : 0.10f)
                : tok->surface_card;
            st.border_color = hsel
                ? iui_wcag_adapt_fg(hw_cols[hi], tok->surface_base, th, 4.5f)
                : iui_wcag_adapt_fg(tok->border_strong, tok->surface_base, th, 3.6f);
            st.border_w       = hsel ? 2.0f : 1.0f;
            st.shadow.enabled = false;
        }
        iui_node_set_style(ctx, hw_cards[hi], &st);
        iui_a11y_set_states(ctx, hw_cards[hi], IUI_A11Y_STATE_SELECTED, hsel);
    }

    for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
        if (!iui_node_is_alive(ctx, ws->app_cards[i])) continue;
        bool is_sel     = (sel_kind == 0 && (int32_t)i == sel);
        bool is_dragged = (ws->drag_app_idx == (int32_t)i);
        iui_style_t st = *iui_node_get_style(ctx, ws->app_cards[i]);
        st.opacity      = is_dragged ? 0.52f : 1.0f;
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
}

static int32_t ex_mc_hit_drop_target(const iui_ctx_t *ctx, const ex_mc_ws_t *ws, float x, float y) {
    if (!ctx || !ws) return -1;
    iui_node_t targets[4] = { ws->card_rtx, ws->card_apu, ws->card_ccd1, ws->card_ccd2 };
    for (int i = 0; i < 4; i++) {
        if (!iui_node_is_alive(ctx, targets[i])) continue;
        iui_rect_t r = iui_node_rect(ctx, targets[i]);
        if (r.w > 1.0f && r.h > 1.0f && x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h) {
            return i;
        }
    }
    return -1;
}

static const char *ex_mc_drop_hint_str(int32_t target_id) {
    switch (target_id) {
        case 0:  return "Drop -> RTX 5060";
        case 1:  return "Drop -> Radeon 610M";
        case 2:  return "Drop -> CCD 0 (Group 1)";
        case 3:  return "Drop -> CCD 1 (Group 2)";
        default: return "Drag to GPU or CCD";
    }
}

static void ex_mc_update_drag_pill_pos(iui_ctx_t *ctx, ex_mc_rt_t *rt, float px, float py, int32_t target_id) {
    if (!ctx || !rt || !iui_node_is_alive(ctx, rt->drag_pill) || !iui_node_is_alive(ctx, rt->root_box)) return;
    iui_rect_t rr = iui_node_rect(ctx, rt->root_box);
    iui_rect_t pr = iui_node_rect(ctx, rt->drag_pill);
    float max_x = fmaxf(4.0f, rr.w - pr.w - 4.0f);
    float max_y = fmaxf(4.0f, rr.h - pr.h - 4.0f);
    float tx = iui_clampf((px - rr.x) + 14.0f, 4.0f, max_x);
    float ty = iui_clampf((py - rr.y) - 18.0f, 4.0f, max_y);
    iui_affine2d_t tf = iui_affine_identity();
    tf.tx = tx;
    tf.ty = ty;
    iui_node_set_transform(ctx, rt->drag_pill, tf);
    if (iui_node_is_alive(ctx, rt->drag_pill_hint)) {
        iui_node_set_text_paint_only(ctx, rt->drag_pill_hint, ex_mc_drop_hint_str(target_id));
    }
}

static void ex_mc_apply_app_drop(iui_ctx_t *ctx, ex_mc_ws_t *ws, int32_t app_idx, int32_t target_id) {
    if (!ctx || !ws || !ws->app || !ws->rt) return;
    if (app_idx < 0 || (uint32_t)app_idx >= EX_MC_APP_COUNT) return;
    if (target_id < 0 || target_id > 3) return;
    site_app_t *app = ws->app;
    ex_mc_rt_t *rt  = ws->rt;
    char msg[112];
    if (target_id == 0 || target_id == 1) {
        app->ex_mc_app_gpu[app_idx] = target_id;
        snprintf(msg, sizeof(msg), "Routed %s -> %s",
                 k_mc_apps[app_idx].name, target_id == 0 ? "RTX 5060" : "Radeon 610M");
        ex_mc_recompute_signals(ctx, rt, false);
        ex_mc_push_toast(ctx, app, msg, target_id == 0 ? IUI_TONE_SUCCESS : IUI_TONE_ACCENT);
    } else {
        int32_t ccd = target_id - 2;
        app->ex_mc_app_ccd[app_idx] = ccd;
        snprintf(msg, sizeof(msg), "Pinned %s -> CCD %d", k_mc_apps[app_idx].name, ccd);
        bool refresh_ccd = (iui_sig_get_i32(ctx, app->ex_mc_sel_kind) == 1);
        ex_mc_recompute_signals(ctx, rt, refresh_ccd);
        ex_mc_push_toast(ctx, app, msg, IUI_TONE_ACCENT);
    }
}

static void ex_mc_on_app_drag_start(iui_ev_t *ev, void *ud) {
    ex_mc_app_dnd_ud_t *du = (ex_mc_app_dnd_ud_t *)ud;
    if (!du || !du->ws || !du->ws->rt) return;
    ex_mc_ws_t *ws = du->ws;
    ex_mc_rt_t *rt = ws->rt;
    ws->drag_app_idx     = (int32_t)du->app_idx;
    ws->drag_over_target = ex_mc_hit_drop_target(ev->ctx, ws, ev->x, ev->y);
    if (iui_node_is_alive(ev->ctx, rt->drag_pill_title)) {
        iui_node_set_text_paint_only(ev->ctx, rt->drag_pill_title, k_mc_apps[du->app_idx].name);
    }
    ex_mc_update_drag_pill_pos(ev->ctx, rt, ev->x, ev->y, ws->drag_over_target);
    if (iui_node_is_alive(ev->ctx, rt->drag_pill)) {
        iui_node_set_opacity(ev->ctx, rt->drag_pill, 0.96f);
    }
    ex_mc_sync_card_visuals(ev->ctx, ws);
    ex_mc_sync_ribbons(ev->ctx, ws);
}

static void ex_mc_on_drag_pointer_move(iui_ev_t *ev, void *ud) {
    ex_mc_ws_t *ws = (ex_mc_ws_t *)ud;
    if (!ws || !ws->rt || ws->drag_app_idx < 0) return;
    int32_t over = ex_mc_hit_drop_target(ev->ctx, ws, ev->x, ev->y);
    ex_mc_update_drag_pill_pos(ev->ctx, ws->rt, ev->x, ev->y, over);
    if (over != ws->drag_over_target) {
        ws->drag_over_target = over;
        ex_mc_sync_card_visuals(ev->ctx, ws);
    }
}

static void ex_mc_on_drop_target_over(iui_ev_t *ev, void *ud) {
    ex_mc_drop_ud_t *du = (ex_mc_drop_ud_t *)ud;
    if (!du || !du->ws || ev->drag_type != EX_MC_DRAG_APP_TYPE) return;
    int32_t tid = (du->drop_kind == 1) ? du->target_idx : (2 + du->target_idx);
    if (du->ws->drag_over_target != tid) {
        du->ws->drag_over_target = tid;
        ex_mc_sync_card_visuals(ev->ctx, du->ws);
    }
    ex_mc_update_drag_pill_pos(ev->ctx, du->ws->rt, ev->x, ev->y, tid);
}

static void ex_mc_on_drop_target_drop(iui_ev_t *ev, void *ud) {
    ex_mc_drop_ud_t *du = (ex_mc_drop_ud_t *)ud;
    if (!du || !du->ws || ev->drag_type != EX_MC_DRAG_APP_TYPE) return;
    int32_t app_idx = du->ws->drag_app_idx;
    if (app_idx < 0 && ev->drag_payload) {
        ex_mc_app_dnd_ud_t *src = (ex_mc_app_dnd_ud_t *)ev->drag_payload;
        app_idx = (int32_t)src->app_idx;
    }
    int32_t tid = (du->drop_kind == 1) ? du->target_idx : (2 + du->target_idx);
    ex_mc_apply_app_drop(ev->ctx, du->ws, app_idx, tid);
    ev->drop_accepted = true;
}

static void ex_mc_hide_drag_pill(iui_ctx_t *ctx, ex_mc_rt_t *rt) {
    if (!ctx || !rt || !iui_node_is_alive(ctx, rt->drag_pill)) return;
    iui_node_set_opacity(ctx, rt->drag_pill, 0.0f);
    iui_affine2d_t off = iui_affine_identity();
    off.tx = -9999.0f;
    off.ty = -9999.0f;
    iui_node_set_transform(ctx, rt->drag_pill, off);
}

static void ex_mc_on_app_drag_end(iui_ev_t *ev, void *ud) {
    ex_mc_app_dnd_ud_t *du = (ex_mc_app_dnd_ud_t *)ud;
    if (!du || !du->ws || !du->ws->rt) return;
    ex_mc_ws_t *ws = du->ws;
    ex_mc_rt_t *rt = ws->rt;
    int32_t app_idx = ws->drag_app_idx;
    if (!ev->drop_accepted && app_idx >= 0) {
        int32_t hit = ex_mc_hit_drop_target(ev->ctx, ws, ev->x, ev->y);
        if (hit >= 0) {
            ex_mc_apply_app_drop(ev->ctx, ws, app_idx, hit);
        }
    }
    ws->drag_app_idx     = -1;
    ws->drag_over_target = -1;
    ex_mc_hide_drag_pill(ev->ctx, rt);
    ex_mc_sync_card_visuals(ev->ctx, ws);
    ex_mc_sync_ribbons(ev->ctx, ws);
}

static void ex_mc_on_card_enter(iui_ev_t *ev, void *ud) {
    ex_mc_select_ud_t *su = (ex_mc_select_ud_t *)ud;
    if (!su || !su->rt || !su->rt->active_ws) return;
    ex_mc_ws_t *ws = su->rt->active_ws;
    if (ws->hover_kind != su->kind || ws->hover_idx != su->idx) {
        ws->hover_kind = su->kind;
        ws->hover_idx  = su->idx;
        ex_mc_sync_ribbons(ev->ctx, ws);
    }
}

static void ex_mc_on_card_leave(iui_ev_t *ev, void *ud) {
    ex_mc_select_ud_t *su = (ex_mc_select_ud_t *)ud;
    if (!su || !su->rt || !su->rt->active_ws) return;
    ex_mc_ws_t *ws = su->rt->active_ws;
    if (ws->hover_kind == su->kind && ws->hover_idx == su->idx) {
        ws->hover_kind = -1;
        ws->hover_idx  = -1;
        ex_mc_sync_ribbons(ev->ctx, ws);
    }
}

static void ex_mc_ws_cleanup(void *ud) {
    ex_mc_ws_t *ws = (ex_mc_ws_t *)ud;
    if (!ws || !ws->rt) return;
    if (ws->rt->active_ws == ws) ws->rt->active_ws = NULL;
    if (ws->rt->app && ws->rt->app->ctx) {
        ex_mc_hide_drag_pill(ws->rt->app->ctx, ws->rt);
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
    if (!ws || !ws->app || !ws->rt) return;
    site_app_t *app = ws->app;
    ex_mc_rt_t *rt  = ws->rt;

    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    (void)iui_sig_get_i32(ctx, app->ex_mc_rev);
    (void)iui_sig_get_i32(ctx, app->ex_mc_selected);
    (void)iui_sig_get_i32(ctx, app->ex_mc_sel_kind);
    (void)iui_sig_get_i32(ctx, app->ex_mc_sel_hw_idx);
    int32_t flt      = iui_sig_get_i32(ctx, app->ex_mc_filter);
    (void)iui_sig_get_bool(ctx, app->ex_mc_direct_bypass);
    float f_rtx  = iui_sig_get_f32(ctx, app->ex_mc_rtx_frac);
    float f_apu  = iui_sig_get_f32(ctx, app->ex_mc_apu_frac);
    float f_ccd1 = iui_sig_get_f32(ctx, app->ex_mc_ccd1_frac);
    float f_ccd2 = iui_sig_get_f32(ctx, app->ex_mc_ccd2_frac);
    float f_ram  = iui_sig_get_f32(ctx, rt->ram_frac);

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
    ex_mc_set_bar_paint(ctx, ws->bar_ram,  f_ram,  c_cyan);
    ex_mc_set_bar_paint(ctx, ws->bar_rtx,  f_rtx,  c_green);
    ex_mc_set_bar_paint(ctx, ws->bar_apu,  f_apu,  c_cyan);

    /* 1b. Hardware & App card selection + drag drop-zone styling (paint-only!) */
    ex_mc_sync_card_visuals(ctx, ws);

    /* 2. App cards visibility filter & status/GPU/CCD/flags badges */
    bool any_bypass = false;
    for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
        bool vis     = ex_mc_app_visible_in_filter(rt, app, flt, i);
        bool bypass  = ex_mc_app_is_direct_bypass(rt, app, ctx, i);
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
                        on_dgpu ? "RTX 5060" : "Radeon 610M", true);

        ex_mc_style_tag(ctx, ws->app_tag_ccd[i], ws->app_tag_ccd_txt[i],
                        th, tok, ccd < 2 ? c_purple : tok->fg_tertiary,
                        ccd == 0 ? "CCD 0" : (ccd == 1 ? "CCD 1" : "Auto"), true);

        if (iui_node_is_alive(ctx, ws->app_tag_flags[i])) {
            bool gm = rt->app_game_mode[i];
            bool fx = rt->app_post_fx[i];
            bool rm = rt->app_remember_rule[i];
            bool any_flag = gm || fx || rm;
            iui_layout_in_t fli = *iui_node_get_layout(ctx, ws->app_tag_flags[i]);
            iui_display_t wd = any_flag ? IUI_DISPLAY_FLEX : IUI_DISPLAY_NONE;
            if (fli.display != wd) {
                fli.display = wd;
                iui_node_set_layout(ctx, ws->app_tag_flags[i], &fli);
            }
            if (any_flag) {
                char fb[36] = "";
                size_t fo = 0u;
                if (gm) { fo += (size_t)snprintf(fb + fo, sizeof(fb) - fo, "Game"); }
                if (fx) { fo += (size_t)snprintf(fb + fo, sizeof(fb) - fo, "%sFX", fo ? " \xC2\xB7 " : ""); }
                if (rm) { (void)snprintf(fb + fo, sizeof(fb) - fo, "%sRule", fo ? " \xC2\xB7 " : ""); }
                ex_mc_style_tag(ctx, ws->app_tag_flags[i], ws->app_tag_flags_txt[i],
                                th, tok, gm ? c_crimson : (fx ? tok->accent : c_amber), fb, true);
            }
        }
    }

    /* 3. Monitor Live Scale / VRR / Direct Bypass badges & Right Overview Callouts */
    ex_mc_style_tag(ctx, ws->mon_bypass_pill, ws->mon_bypass_txt,
                    th, tok, any_bypass ? c_crimson : tok->fg_tertiary,
                    any_bypass ? "Direct Bypass" : "Composited", true);
    ex_mc_style_tag(ctx, ws->mon_ext_vrr_pill, ws->mon_ext_vrr_txt,
                    th, tok, rt->mon_vrr[0] ? c_green : tok->fg_tertiary,
                    rt->mon_vrr[0] ? "VRR On" : "VRR Off", true);
    ex_mc_style_tag(ctx, ws->mon_ext_scale_pill, ws->mon_ext_scale_txt,
                    th, tok, c_cyan, ex_mc_scale_str(rt->mon_scale[0]), true);
    ex_mc_style_tag(ctx, ws->mon_int_scale_pill, ws->mon_int_scale_txt,
                    th, tok, c_cyan, ex_mc_scale_str(rt->mon_scale[1]), true);
    ex_mc_style_tag(ctx, ws->mon_int_vrr_pill, ws->mon_int_vrr_txt,
                    th, tok, rt->mon_vrr[1] ? c_green : tok->fg_tertiary,
                    rt->mon_vrr[1] ? "VRR On" : "VRR Off", true);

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

static void ex_mc_mount_tag_pill(iui_ctx_t *ctx, const char *init_lbl, bool fixed_box,
                                 iui_node_t *out_box, iui_node_t *out_txt) {
    IUI_MOUNT(ctx, iui_builder_parent(ctx)) {
        IUI_BOX(&(iui_box_t){
            .layout = { .pad = iui_pad_xy_rem(0.42f, 0.14f), .align_y = IUI_CENTER },
            .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_SUBTLE,
                        .border_w = 1.0f, .radius_rem = 0.30f },
        }) {
            *out_box = iui_builder_parent(ctx);
            *out_txt = IUI_TEXT(init_lbl, &(iui_text_t){
                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY, .fixed_box = fixed_box, .non_selectable = true,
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
    iui_node_on(ctx, card, IUI_EV_CLICK,         false, ex_mc_on_node_click, su);
    iui_node_on(ctx, card, IUI_EV_KEY_DOWN,      false, ex_mc_on_node_key,   su);
    iui_node_on(ctx, card, IUI_EV_POINTER_ENTER, false, ex_mc_on_card_enter, su);
    iui_node_on(ctx, card, IUI_EV_POINTER_LEAVE, false, ex_mc_on_card_leave, su);
}

static void ex_mc_wire_drop_target(iui_ctx_t *ctx, ex_mc_ws_t *ws, iui_node_t card, int32_t drop_kind, int32_t target_idx) {
    if (iui_node_is_null(card) || !ws) return;
    ex_mc_drop_ud_t *du = (ex_mc_drop_ud_t *)iui_scope_alloc(ctx, sizeof(ex_mc_drop_ud_t));
    if (!du) return;
    du->ws         = ws;
    du->drop_kind  = drop_kind;
    du->target_idx = target_idx;
    iui_node_on(ctx, card, IUI_EV_DRAG_OVER, false, ex_mc_on_drop_target_over, du);
    iui_node_on(ctx, card, IUI_EV_DROP,      false, ex_mc_on_drop_target_drop, du);
}

static void ex_mc_wire_draggable_app(iui_ctx_t *ctx, ex_mc_ws_t *ws, iui_node_t card, uint32_t app_idx) {
    if (iui_node_is_null(card) || !ws) return;
    ex_mc_app_dnd_ud_t *du = (ex_mc_app_dnd_ud_t *)iui_scope_alloc(ctx, sizeof(ex_mc_app_dnd_ud_t));
    if (!du) return;
    du->ws      = ws;
    du->app_idx = app_idx;
    iui_node_set_draggable(ctx, card, true, EX_MC_DRAG_APP_TYPE, du);
    iui_node_on(ctx, card, IUI_EV_DRAG_START, false, ex_mc_on_app_drag_start, du);
    iui_node_on(ctx, card, IUI_EV_DRAG_END,   false, ex_mc_on_app_drag_end,   du);
}

static void ex_mc_mount_proc_cards(iui_ctx_t *ctx, site_app_t *app, ex_mc_ws_t *ws) {
    ex_mc_rt_t *rt = ws->rt;
    IUI_MOUNT(ctx, iui_builder_parent(ctx)) {
        /* Core Group 1 (CCD 0 — valid drag drop zone!) */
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
            IUI_TEXT("CCD 0 \xC2\xB7 Cores 0-7 \xC2\xB7 16-23", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true, .non_selectable = true });
        }
        ex_mc_wire_card(ctx, ws, ws->card_ccd1, 1, 0);
        ex_mc_wire_drop_target(ctx, ws, ws->card_ccd1, 2, 0);

        /* Core Group 2 (CCD 1 — valid drag drop zone!) */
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
            IUI_TEXT("CCD 1 \xC2\xB7 Cores 8-15 \xC2\xB7 24-31", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true, .non_selectable = true });
        }
        ex_mc_wire_card(ctx, ws, ws->card_ccd2, 1, 1);
        ex_mc_wire_drop_target(ctx, ws, ws->card_ccd2, 2, 1);

        /* System RAM (32 GB DDR5) */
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
                IUI_TEXT_BIND(rt->ram_pct_txt, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .monospace = true, .fixed_box = true, .no_shrink = true, .non_selectable = true });
            }
            ws->bar_ram = ex_mc_mount_bar(ctx);
            IUI_TEXT_BIND(rt->ram_sub_txt, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .monospace = true, .wrap = true, .non_selectable = true });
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
                .on_change = ex_mc_on_filter_change, .ud = ws->rt,
            });
            for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
                char a11y[96];
                snprintf(a11y, sizeof(a11y), "Select %s for GPU and CPU routing", k_mc_apps[i].name);

                iui_node_t card = iui_build_box(ctx, &(iui_box_t){
                    .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.38f),
                                .pad = iui_pad_xy_rem(0.75f, 0.58f), .w = iui_pct(100.0f),
                                .min_h = iui_rem(4.0f), .cursor = IUI_CURSOR_GRAB },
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
                        ex_mc_mount_tag_pill(ctx, "Direct Bypass", true,  &ws->app_tag_status[i], &ws->app_tag_status_txt[i]);
                        ex_mc_mount_tag_pill(ctx, "Radeon 610M",   true,  &ws->app_tag_gpu[i],    &ws->app_tag_gpu_txt[i]);
                        ex_mc_mount_tag_pill(ctx, "CCD 0",         true,  &ws->app_tag_ccd[i],    &ws->app_tag_ccd_txt[i]);
                        ex_mc_mount_tag_pill(ctx, "Game",          false, &ws->app_tag_flags[i],  &ws->app_tag_flags_txt[i]);
                    }
                }
                ex_mc_wire_card(ctx, ws, card, 0, (int32_t)i);
                ex_mc_wire_draggable_app(ctx, ws, card, i);
                ws->app_cards[i] = card;
            }
        }
    }
}

static void ex_mc_mount_gpu_cards(iui_ctx_t *ctx, site_app_t *app, ex_mc_ws_t *ws) {
    IUI_MOUNT(ctx, iui_builder_parent(ctx)) {
        /* RTX 5060 (valid drag drop zone!) */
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
            IUI_TEXT_BIND(app->ex_mc_rtx_stats, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .monospace = true, .wrap = true, .non_selectable = true });
        }
        ex_mc_wire_card(ctx, ws, ws->card_rtx, 3, 0);
        ex_mc_wire_drop_target(ctx, ws, ws->card_rtx, 1, 0);

        /* Radeon 610M (valid drag drop zone!) */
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
            IUI_TEXT_BIND(app->ex_mc_apu_stats, &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .monospace = true, .wrap = true, .non_selectable = true });
        }
        ex_mc_wire_card(ctx, ws, ws->card_apu, 3, 1);
        ex_mc_wire_drop_target(ctx, ws, ws->card_apu, 1, 1);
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
                ex_mc_mount_tag_pill(ctx, "VRR On",        false, &ws->mon_ext_vrr_pill,   &ws->mon_ext_vrr_txt);
                ex_mc_mount_tag_pill(ctx, "100%",          false, &ws->mon_ext_scale_pill, &ws->mon_ext_scale_txt);
                ex_mc_mount_tag_pill(ctx, "Direct Bypass", true,  &ws->mon_bypass_pill,    &ws->mon_bypass_txt);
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
            IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.30f), .wrap = true, .align_y = IUI_CENTER }) {
                ex_mc_mount_tag_pill(ctx, "125%",   false, &ws->mon_int_scale_pill, &ws->mon_int_scale_txt);
                ex_mc_mount_tag_pill(ctx, "VRR Off", false, &ws->mon_int_vrr_pill,  &ws->mon_int_vrr_txt);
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

/* Reactive Per-Node Inspector Panel (5 full interactive node views!) */
static void ex_mc_mount_inspector_slot(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app) return;
    site_app_t *app = rt->app;
    int32_t sel_kind = iui_sig_get_i32(ctx, app->ex_mc_sel_kind);
    int32_t hw_idx   = iui_sig_get_i32(ctx, app->ex_mc_sel_hw_idx);

    IUI_MOUNT(ctx, parent) {
        if (sel_kind == 3) {
            /* 1. GPU Node Inspector (RTX 5060 / Radeon 610M) */
            static const char *const k_policies[3] = { "Balanced", "dGPU Only", "APU Eco" };
            int gi = (hw_idx == 1) ? 1 : 0;
            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.55f), .w = iui_pct(100.0f) }) {
                IUI_TEXT_BIND(app->ex_mc_insp_body, &(iui_text_t){
                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
                });
                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.24f), .w = iui_pct(100.0f) }) {
                    IUI_TEXT("Desktop Policy", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                    IUI_SEGMENTED(&(iui_segmented_t){
                        .labels = k_policies, .count = 3u, .active = rt->gpu_policy_sig,
                        .a11y_label = "Desktop GPU routing policy",
                        .on_change = ex_mc_on_gpu_policy, .ud = rt,
                    });
                }
                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.28f), .w = iui_pct(100.0f) }) {
                    IUI_SLIDER(&(iui_slider_t){
                        .label = "Auto Memory Saver",
                        .value = rt->mem_saver_sig,
                        .min_val = 50.0f, .max_val = 95.0f, .step = 5.0f,
                    });
                    IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                          .gap = iui_rem(0.35f), .wrap = true, .w = iui_pct(100.0f) }) {
                        IUI_TEXT_BIND(rt->mem_saver_txt, &(iui_text_t){
                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .monospace = true, .fixed_box = true,
                        });
                        IUI_BADGE(&(iui_badge_t){
                            .label_sig = rt->mem_warn_lbl,
                            .tone_sig  = rt->mem_warn_tone,
                        });
                    }
                }
                if (gi == 0) {
                    IUI_TOGGLE_SWITCH(&(iui_switch_t){
                        .label     = "Direct Bypass",
                        .sublabel  = "Zero-copy DISP-EXT-1 scanout",
                        .checked   = app->ex_mc_direct_bypass,
                        .on_change = ex_mc_on_bypass_switch,
                        .ud        = rt,
                    });
                }
            }
        } else if (sel_kind == 4) {
            /* 2. Monitor Node Inspector (DISP-EXT-1 / DISP-INT-1) */
            static const char *const k_scales[3] = { "100%", "125%", "150%" };
            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.55f), .w = iui_pct(100.0f) }) {
                IUI_TEXT_BIND(app->ex_mc_insp_body, &(iui_text_t){
                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
                });
                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.24f), .w = iui_pct(100.0f) }) {
                    IUI_TEXT("Display Scale", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                    IUI_SEGMENTED(&(iui_segmented_t){
                        .labels = k_scales, .count = 3u, .active = rt->mon_scale_sig,
                        .a11y_label = "Display scaling factor",
                        .on_change = ex_mc_on_mon_scale, .ud = rt,
                    });
                }
                IUI_TOGGLE_SWITCH(&(iui_switch_t){
                    .label     = "VRR / Adaptive Sync",
                    .sublabel  = "Sync panel refresh to frame pacing",
                    .checked   = rt->mon_vrr_sig,
                    .on_change = ex_mc_on_mon_vrr,
                    .ud        = rt,
                });
            }
        } else if (sel_kind == 2) {
            /* 3. RAM Node Inspector (32 GB DDR5 — live sorted Top Memory Consumers!) */
            uint32_t order[EX_MC_APP_COUNT];
            float    mibs[EX_MC_APP_COUNT];
            for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
                order[i] = i;
                mibs[i]  = ex_mc_app_live_ram_mib(rt, i);
            }
            for (uint32_t i = 1u; i < EX_MC_APP_COUNT; i++) {
                uint32_t k = order[i];
                float km = mibs[k];
                uint32_t j = i;
                while (j > 0u && mibs[order[j - 1u]] < km) {
                    order[j] = order[j - 1u];
                    j--;
                }
                order[j] = k;
            }
            float max_mib = mibs[order[0]] > 1.0f ? mibs[order[0]] : 1.0f;

            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.45f), .w = iui_pct(100.0f) }) {
                IUI_TEXT_BIND(app->ex_mc_insp_body, &(iui_text_t){
                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
                });
                IUI_TEXT("Top Memory Consumers", &(iui_text_t){
                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true,
                });
                for (uint32_t r = 0u; r < EX_MC_APP_COUNT; r++) {
                    uint32_t ai = order[r];
                    float frac = iui_clampf(mibs[ai] / max_mib, 0.08f, 1.0f);
                    char mem_lbl[24], a11y[96];
                    if (mibs[ai] >= 1024.0f) {
                        snprintf(mem_lbl, sizeof(mem_lbl), "%.2f GiB", (double)(mibs[ai] / 1024.0f));
                    } else {
                        snprintf(mem_lbl, sizeof(mem_lbl), "%.0f MiB", (double)mibs[ai]);
                    }
                    snprintf(a11y, sizeof(a11y), "Inspect %s memory details", k_mc_apps[ai].name);

                    iui_node_t row = iui_build_box(ctx, &(iui_box_t){
                        .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.24f),
                                    .pad = iui_pad_xy_rem(0.55f, 0.42f),
                                    .w = iui_pct(100.0f), .min_h = iui_rem(2.50f),
                                    .cursor = IUI_CURSOR_POINTER },
                        .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                    .border_w = 1.0f, .radius_rem = 0.40f },
                        .role   = IUI_A11Y_ROLE_BUTTON, .a11y_label = a11y,
                    });
                    IUI_INTO(row) {
                        IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                              .gap = iui_rem(0.35f), .w = iui_pct(100.0f) }) {
                            IUI_TEXT(k_mc_apps[ai].name, &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY,
                                .overflow = IUI_TEXT_ELLIPSIS, .non_selectable = true,
                            });
                            IUI_TEXT(mem_lbl, &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG,
                                .monospace = true, .no_shrink = true, .non_selectable = true,
                            });
                        }
                        iui_node_t bar = ex_mc_mount_bar(ctx);
                        if (iui_node_is_alive(ctx, bar)) {
                            iui_style_t bst = *iui_node_get_style(ctx, bar);
                            bst.bg_kind        = IUI_BG_SOLID;
                            bst.bg_tok         = (app->ex_mc_app_gpu[ai] == 0) ? IUI_TOK_SUCCESS_FG : IUI_TOK_ACCENT;
                            bst.use_paint_frac = true;
                            bst.paint_w_frac   = frac;
                            bst.paint_h_frac   = 1.0f;
                            iui_node_set_style(ctx, bar, &bst);
                        }
                    }
                    ex_mc_select_ud_t *su = (ex_mc_select_ud_t *)iui_scope_alloc(ctx, sizeof(ex_mc_select_ud_t));
                    if (su) {
                        su->rt = rt; su->app = app; su->kind = 0; su->idx = (int32_t)ai;
                        iui_a11y_set_states(ctx, row, IUI_A11Y_STATE_FOCUSABLE, true);
                        iui_node_on(ctx, row, IUI_EV_CLICK,    false, ex_mc_on_node_click, su);
                        iui_node_on(ctx, row, IUI_EV_KEY_DOWN, false, ex_mc_on_node_key,   su);
                    }
                }
            }
        } else if (sel_kind == 1) {
            /* 4. CPU Core Group Inspector (CCD 0 / CCD 1 — pinned apps + 1-click migrate!) */
            int32_t ci  = (hw_idx == 1) ? 1 : 0;
            int32_t dst = 1 - ci;
            char btn_lbl[24];
            snprintf(btn_lbl, sizeof(btn_lbl), "Move to CCD %d", dst);

            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.45f), .w = iui_pct(100.0f) }) {
                IUI_TEXT_BIND(app->ex_mc_insp_body, &(iui_text_t){
                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true,
                });
                IUI_TEXT("Pinned Workloads", &(iui_text_t){
                    .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true,
                });
                uint32_t pinned_cnt = 0u;
                for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
                    if (app->ex_mc_app_ccd[i] != ci) continue;
                    pinned_cnt++;
                    char load_lbl[16], a11y[96];
                    snprintf(load_lbl, sizeof(load_lbl), "%.0f%% CPU", (double)k_mc_apps[i].cpu_load_pct);
                    snprintf(a11y, sizeof(a11y), "Move %s to CCD %d", k_mc_apps[i].name, dst);
                    ex_mc_migrate_ud_t *mu = (ex_mc_migrate_ud_t *)iui_scope_alloc(ctx, sizeof(ex_mc_migrate_ud_t));
                    if (mu) { mu->rt = rt; mu->app_idx = i; mu->dst_ccd = dst; }

                    IUI_BOX(&(iui_box_t){
                        .layout = { .dir = IUI_DIR_COL, .gap = iui_rem(0.32f),
                                    .pad = iui_pad_xy_rem(0.55f, 0.45f), .w = iui_pct(100.0f) },
                        .style  = { .bg_tok = IUI_TOK_SURFACE_ELEVATED, .border_tok = IUI_TOK_BORDER_SUBTLE,
                                    .border_w = 1.0f, .radius_rem = 0.42f },
                    }) {
                        IUI_ROW(&(iui_row_t){ .align_x = IUI_SPACE_BETWEEN, .align_y = IUI_CENTER,
                                              .gap = iui_rem(0.30f), .w = iui_pct(100.0f) }) {
                            IUI_TEXT(k_mc_apps[i].name, &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY,
                                .overflow = IUI_TEXT_ELLIPSIS, .non_selectable = true,
                            });
                            IUI_TEXT(load_lbl, &(iui_text_t){
                                .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY,
                                .monospace = true, .no_shrink = true, .non_selectable = true,
                            });
                        }
                        IUI_BUTTON(&(iui_btn_t){
                            .label      = btn_lbl,
                            .a11y_label = a11y,
                            .variant    = IUI_BTN_TINTED,
                            .on_click   = ex_mc_on_migrate_ccd,
                            .ud         = mu,
                        });
                    }
                }
                if (pinned_cnt == 0u) {
                    IUI_TEXT("No apps pinned to this CCD. Drag any app card onto this Core Group to pin it.", &(iui_text_t){
                        .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .wrap = true,
                    });
                }
            }
        } else {
            /* 5. App Node Inspector (GPU Target, CPU Affinity, Game Mode, Post-FX, Remember Rule) */
            static const char *const k_gpu_opts[2] = { "RTX 5060", "Radeon 610M" };
            static const char *const k_ccd_opts[3] = { "CCD 0", "CCD 1", "Auto" };
            IUI_COL(&(iui_col_t){ .gap = iui_rem(0.50f), .w = iui_pct(100.0f) }) {
                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.22f), .w = iui_pct(100.0f) }) {
                    IUI_TEXT("GPU Target", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                    IUI_SEGMENTED(&(iui_segmented_t){
                        .labels = k_gpu_opts, .count = 2u, .active = app->ex_mc_gpu_sel,
                        .a11y_label = "Assign app GPU target",
                        .on_change = ex_mc_on_gpu_change, .ud = rt,
                    });
                }
                IUI_COL(&(iui_col_t){ .gap = iui_rem(0.22f), .w = iui_pct(100.0f) }) {
                    IUI_TEXT("CPU Affinity", &(iui_text_t){ .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_SECONDARY, .wrap = true });
                    IUI_SEGMENTED(&(iui_segmented_t){
                        .labels = k_ccd_opts, .count = 3u, .active = app->ex_mc_ccd_sel,
                        .a11y_label = "Assign app CPU affinity",
                        .on_change = ex_mc_on_ccd_change, .ud = rt,
                    });
                }
                IUI_TOGGLE_SWITCH(&(iui_switch_t){
                    .label     = "Game Mode",
                    .sublabel  = "Direct Bypass & low-latency pacing",
                    .checked   = rt->app_game_mode_sig,
                    .on_change = ex_mc_on_app_game_mode,
                    .ud        = rt,
                });
                IUI_TOGGLE_SWITCH(&(iui_switch_t){
                    .label     = "Post-FX",
                    .sublabel  = "Linear-light shader pass (+48 MiB)",
                    .checked   = rt->app_post_fx_sig,
                    .on_change = ex_mc_on_app_post_fx,
                    .ud        = rt,
                });
                IUI_TOGGLE_SWITCH(&(iui_switch_t){
                    .label     = "Remember Rule",
                    .sublabel  = "Persist GPU & CCD rule on launch",
                    .checked   = rt->app_remember_sig,
                    .on_change = ex_mc_on_app_remember,
                    .ud        = rt,
                });
            }
        }
    }
}

static void ex_mc_mount_overview_and_smooth(iui_ctx_t *ctx, site_app_t *app, ex_mc_ws_t *ws, bool docked_rail) {
    (void)docked_rail;

    IUI_MOUNT(ctx, iui_builder_parent(ctx)) {
        IUI_BOX(&(iui_box_t){
            .layout = { .dir = IUI_DIR_COL, .align_y = IUI_START,
                        .gap = iui_rem(0.90f), .w = iui_pct(100.0f) },
        }) {
            /* Top: SYSTEM OVERVIEW + Selected Per-Node Inspector */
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

                /* Live Hardware & App Routing Inspector (per-node reactive controls!) */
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

                    IUI_REACTIVE_SLOT(ws->rt->insp_slot_sig, ex_mc_mount_inspector_slot, ws->rt);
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

            /* Channel 1: CPU -> Apps Purple Bezier Ribbons (dim layer + spotlight hi layer) */
            IUI_BOX(&(iui_box_t){ .layout = { .w = iui_pct(100.0f), .h = iui_pct(100.0f) } }) {
                ws->chan_cpu    = iui_builder_parent(ctx);
                ws->rib_cpu_dim = ex_mc_add_abs_vec(ctx, ws->chan_cpu);
                ws->rib_cpu_hi  = ex_mc_add_abs_vec(ctx, ws->chan_cpu);
            }

            /* Col 2: Open Apps */
            ex_mc_mount_apps_col(ctx, app, ws, true);

            /* Channel 2: Apps -> Graphics Multi-Color Bezier Ribbons (dim layers beneath spotlight hi layers) */
            IUI_BOX(&(iui_box_t){ .layout = { .w = iui_pct(100.0f), .h = iui_pct(100.0f) } }) {
                ws->chan_gpu       = iui_builder_parent(ctx);
                ws->rib_gpu_cy_dim = ex_mc_add_abs_vec(ctx, ws->chan_gpu);
                ws->rib_gpu_am_dim = ex_mc_add_abs_vec(ctx, ws->chan_gpu);
                ws->rib_gpu_gr_dim = ex_mc_add_abs_vec(ctx, ws->chan_gpu);
                ws->rib_gpu_cr_dim = ex_mc_add_abs_vec(ctx, ws->chan_gpu);
                ws->rib_gpu_cy_hi  = ex_mc_add_abs_vec(ctx, ws->chan_gpu);
                ws->rib_gpu_am_hi  = ex_mc_add_abs_vec(ctx, ws->chan_gpu);
                ws->rib_gpu_gr_hi  = ex_mc_add_abs_vec(ctx, ws->chan_gpu);
                ws->rib_gpu_cr_hi  = ex_mc_add_abs_vec(ctx, ws->chan_gpu);
            }

            /* Col 3: Graphics */
            ex_mc_mount_gpu_col(ctx, app, ws, true, false);

            /* Channel 3: Graphics -> Monitors Solid & Dashed Bezier Ribbons (dim + hi layers) */
            IUI_BOX(&(iui_box_t){ .layout = { .w = iui_pct(100.0f), .h = iui_pct(100.0f) } }) {
                ws->chan_mon          = iui_builder_parent(ctx);
                ws->rib_mon_cross_dim = ex_mc_add_abs_vec(ctx, ws->chan_mon);
                ws->rib_mon_apu_dim   = ex_mc_add_abs_vec(ctx, ws->chan_mon);
                ws->rib_mon_dgpu_dim  = ex_mc_add_abs_vec(ctx, ws->chan_mon);
                ws->rib_mon_cross_hi  = ex_mc_add_abs_vec(ctx, ws->chan_mon);
                ws->rib_mon_apu_hi    = ex_mc_add_abs_vec(ctx, ws->chan_mon);
                ws->rib_mon_dgpu_hi   = ex_mc_add_abs_vec(ctx, ws->chan_mon);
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

static ex_mc_ws_t *ex_mc_ws_init(iui_ctx_t *ctx, ex_mc_rt_t *rt) {
    ex_mc_ws_t *ws = (ex_mc_ws_t *)iui_scope_calloc(ctx, 1u, sizeof(ex_mc_ws_t));
    if (!ws) return NULL;
    ws->rt               = rt;
    ws->app              = rt->app;
    ws->hover_kind       = -1;
    ws->hover_idx        = -1;
    ws->drag_app_idx     = -1;
    ws->drag_over_target = -1;
    rt->active_ws        = ws;
    iui_on_cleanup(ctx, ex_mc_ws_cleanup, ws);
    /* Scope-owned capture listener moves floating drag pill smoothly with 0 layout passes! */
    iui_node_t wroot = iui_win_root(ctx, rt->app->win);
    if (!iui_node_is_null(wroot)) {
        iui_node_on(ctx, wroot, IUI_EV_POINTER_MOVE, true, ex_mc_on_drag_pointer_move, ws);
    }
    return ws;
}

static void ex_mc_mount_ws_wide(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    site_app_t *app = rt->app;
    ex_mc_ws_t *ws = ex_mc_ws_init(ctx, rt);
    if (!ws) return;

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

            /* Docked Right Rail: SYSTEM OVERVIEW + Interactive Per-Node Inspector + FRAME SMOOTHNESS */
            IUI_BOX(&(iui_box_t){
                .layout = { .dir = IUI_DIR_COL, .w = iui_rem(18.5f), .h = iui_pct(100.0f),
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
    ex_mc_ws_t *ws = ex_mc_ws_init(ctx, rt);
    if (!ws) return;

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
            .width = iui_rem(21.0f),
        }) {
            ex_mc_mount_overview_and_smooth(ctx, app, ws, true);
        }
    }
    (void)iui_effect_create(ctx, ex_mc_ws_sync_effect, ws);
}

static void ex_mc_mount_ws_tablet(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    site_app_t *app = rt->app;
    ex_mc_ws_t *ws = ex_mc_ws_init(ctx, rt);
    if (!ws) return;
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
            .width = iui_rem(21.0f),
        }) {
            ex_mc_mount_overview_and_smooth(ctx, app, ws, true);
        }
    }
    (void)iui_effect_create(ctx, ex_mc_ws_sync_effect, ws);
}

static void ex_mc_mount_ws_mobile(iui_ctx_t *ctx, iui_node_t parent, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    site_app_t *app = rt->app;
    ex_mc_ws_t *ws = ex_mc_ws_init(ctx, rt);
    if (!ws) return;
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

    ex_mc_rt_t *rt = (ex_mc_rt_t *)iui_scope_calloc(ctx, 1u, sizeof(ex_mc_rt_t));
    if (!rt) return;
    rt->app             = app;
    rt->drawer_open_sig = iui_sig_bool(ctx, false);

    for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
        rt->app_game_mode[i]     = k_mc_apps[i].is_game;
        rt->app_post_fx[i]       = (i == 0u || i == 1u);
        rt->app_remember_rule[i] = (i == 0u || i == 1u);
    }
    rt->app_game_mode_sig = iui_sig_bool(ctx, rt->app_game_mode[0]);
    rt->app_post_fx_sig   = iui_sig_bool(ctx, rt->app_post_fx[0]);
    rt->app_remember_sig  = iui_sig_bool(ctx, rt->app_remember_rule[0]);

    rt->gpu_policy_sig = iui_sig_i32(ctx, 0);
    rt->mem_saver_sig  = iui_sig_f32(ctx, 75.0f);
    rt->mem_saver_txt  = iui_sig_str(ctx, "Limit 75% \xC2\xB7 VRAM 30%");
    rt->mem_warn_lbl   = iui_sig_str(ctx, "Headroom OK");
    rt->mem_warn_tone  = iui_sig_i32(ctx, (int32_t)IUI_TONE_SUCCESS);

    rt->mon_scale[0] = 0; rt->mon_vrr[0] = true;
    rt->mon_scale[1] = 1; rt->mon_vrr[1] = false;
    rt->mon_scale_sig = iui_sig_i32(ctx, 0);
    rt->mon_vrr_sig   = iui_sig_bool(ctx, true);

    rt->ram_pct_txt = iui_sig_str(ctx, "37%");
    rt->ram_sub_txt = iui_sig_str(ctx, "11.8 / 32.0 GB DDR5");
    rt->ram_frac    = iui_sig_f32(ctx, 0.37f);

    rt->insp_last_kind = -1;
    rt->insp_last_hw   = -1;
    rt->insp_slot_sig  = iui_sig_i32(ctx, 0);

    ex_mc_recompute_signals(ctx, rt, true);

    int32_t init_mode = ex_mc_compute_mode(ctx, app, parent);
    rt->mode_sig = iui_sig_i32(ctx, init_mode);

    IUI_MOUNT(ctx, parent) {
        /* Full-Bleed Multicast Root Shell (portal root contains Inspector drawer & Drag Pill strictly inside Topology!) */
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
                        IUI_TEXT("AMD Ryzen 9 8940HX \xC2\xB7 32 threads \xC2\xB7 32 GB DDR5 \xC2\xB7 Drag apps to GPU or CCD", &(iui_text_t){
                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_TERTIARY, .monospace = true, .wrap = true,
                            .show_from_bp = IUI_FROM_BP(IUI_BP_LG),
                        });
                    }
                }

                /* Right: Hardware Scanout Toggle, Medium-Mode Inspector Drawer Toggle & Reset */
                IUI_ROW(&(iui_row_t){ .gap = iui_rem(0.40f), .wrap = true, .align_y = IUI_CENTER }) {
                    rt->pill_bypass = ex_mc_mount_chrome_pill(ctx, rt, IUI_ICON_ZAP, NULL,
                                                              app->ex_mc_bypass_pill,
                                                              "Toggle Direct Bypass scanout mode",
                                                              ex_mc_on_toggle_bypass, &rt->pill_bypass_txt);
                    rt->pill_inspector = ex_mc_mount_chrome_pill(ctx, rt, IUI_ICON_INFO, "Inspector", IUI_SIG_NULL,
                                                                 "Toggle Hardware Inspector drawer",
                                                                 ex_mc_on_toggle_inspector, &rt->pill_inspector_txt);
                    rt->pill_reset  = ex_mc_mount_chrome_pill(ctx, rt, IUI_ICON_SLIDERS, "Reset Routing", IUI_SIG_NULL,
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

            /* ── Zero-Layout Floating Drag Pill (z_index = 900, IUI_PE_NONE, transform + opacity only!) ── */
            {
                iui_node_t pill = iui_node_create(ctx, IUI_NODE_BOX);
                iui_node_append(ctx, rt->root_box, pill);
                iui_layout_in_t pli = iui_layout_in_default();
                pli.pos           = IUI_POS_ABSOLUTE;
                pli.inset_x       = iui_px(0.0f);
                pli.inset_y       = iui_px(0.0f);
                pli.dir           = IUI_DIR_ROW;
                pli.align_items   = IUI_CENTER;
                pli.gap_x         = iui_rem(0.45f);
                pli.pad           = iui_pad_xy_rem(0.75f, 0.42f);
                pli.width         = iui_rem(14.8f);
                pli.max_w         = iui_pct(90.0f);
                pli.clip_overflow = true;
                iui_node_set_layout(ctx, pill, &pli);

                iui_style_t pst = iui_style_default();
                pst.bg_kind        = IUI_BG_SOLID;
                pst.bg_tok         = IUI_TOK_SURFACE_ELEVATED;
                pst.border_tok     = IUI_TOK_ACCENT;
                pst.border_w       = 1.5f;
                pst.radius         = iui_radii_all(8.0f);
                pst.elev           = IUI_ELEV_3;
                pst.opacity        = 0.0f;
                pst.z_index        = 900;
                pst.pointer_events = IUI_PE_NONE;
                pst.has_transform  = true;
                pst.transform      = iui_affine_identity();
                pst.transform.tx   = -9999.0f;
                pst.transform.ty   = -9999.0f;
                iui_node_set_style(ctx, pill, &pst);
                rt->drag_pill = pill;

                IUI_INTO(pill) {
                    iui_node_t pic = IUI_ICON(IUI_ICON_LAYERS, &(iui_icon_spec_t){ .size_rem = 0.90f, .fg_tok = IUI_TOK_ACCENT_FG });
                    iui_node_set_pointer_events(ctx, pic, IUI_PE_NONE);
                    IUI_COL(&(iui_col_t){ .gap = iui_rem(0.05f), .w = iui_grow(1.0f) }) {
                        iui_node_set_pointer_events(ctx, iui_builder_parent(ctx), IUI_PE_NONE);
                        rt->drag_pill_title = IUI_TEXT("Dragging App", &(iui_text_t){
                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_FG_PRIMARY,
                            .overflow = IUI_TEXT_ELLIPSIS, .fixed_box = true, .non_selectable = true,
                        });
                        rt->drag_pill_hint = IUI_TEXT("Drag to GPU or CCD", &(iui_text_t){
                            .role = IUI_TYPE_SMALL, .fg_tok = IUI_TOK_ACCENT_FG,
                            .overflow = IUI_TEXT_ELLIPSIS, .fixed_box = true, .non_selectable = true,
                        });
                        iui_node_set_pointer_events(ctx, rt->drag_pill_title, IUI_PE_NONE);
                        iui_node_set_pointer_events(ctx, rt->drag_pill_hint,  IUI_PE_NONE);
                    }
                }
            }
        }
    }

    iui_node_on_layout(ctx, rt->root_box, ex_mc_on_root_layout, rt);
    (void)iui_effect_create(ctx, ex_mc_bp_watch_effect, rt);
    (void)iui_effect_create(ctx, ex_mc_chrome_sync_effect, rt);
    (void)iui_effect_create(ctx, ex_mc_mem_saver_effect, rt);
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
