#ifndef IGNI_FLAGSHIP_SITE_EX_TOPO_STATE_H
#define IGNI_FLAGSHIP_SITE_EX_TOPO_STATE_H
/* ============================================================================================
 * APP 0: HARDWARE TOPOLOGY — DUAL-GPU & CPU ROUTING CONTROL CENTER (#/examples/topology)
 * Upgraded onto Igni v0.5.0 M1+M2: IG_CANVAS_2D anti-aliased Bezier ribbons with interactive
 * ig_paint_hit_rect cable tooltips, pan/zoom ig_viewport_2d_t schematic view, IG_LIST_ITEM
 * inspector rows, declarative positioning/interactivity, and ig_sig_fmt live readouts.
 * ============================================================================================ */

static const site_ex_page_t k_site_ex_pages[SITE_EX_COUNT] = {
    {
        "topology",
        "Hardware Topology",
        "Hardware Topology",
        "System \xC2\xB7 Dual-GPU Routing",
        "Dual-GPU & CPU routing graph with live IG_CANVAS_2D Bezier ribbons, pan/zoom schematic, and per-app affinity inspector.",
        "Dual-GPU",
        IG_ICON_LAYERS
    },
    {
        "music-player",
        "Music Player",
        "Music Player",
        "Audio \xC2\xB7 Desktop Player",
        "Atmospheric desktop player with dual-texture artwork crossfade, slim buffered sliders, keyed DnD queue, and scoped keymap.",
        "Audio",
        IG_ICON_PLAY
    },
};

static inline const site_ex_page_t *site_get_ex_page(uint32_t idx) {
    if (idx >= SITE_EX_COUNT) idx = 0u;
    return &k_site_ex_pages[idx];
}

/* ==================== Theme-Derived Semantic Color Helpers ==================== */

static inline ig_rgba_t ex_col_cyan(const ig_theme_t *th) {
    return ig_rgba_mix(th->green, th->purple, 0.48f);
}

static inline ig_rgba_t ex_col_pill_bg(const ig_tokens_t *tok, ig_rgba_t tint, bool active) {
    if (!active) return tok->surface_elevated;
    return ig_rgba_mix(tok->surface_card, tint, tok->is_dark ? 0.22f : 0.14f);
}

static inline ig_rgba_t ex_col_pill_border(const ig_theme_t *th, const ig_tokens_t *tok,
                                           ig_rgba_t tint, bool active) {
    if (!active) return ig_wcag_adapt_fg(tok->border_strong, tok->surface_base, th, 3.8f);
    return ig_wcag_adapt_fg(tint, tok->surface_base, th, 3.8f);
}

static inline ig_rgba_t ex_col_pill_fg(const ig_theme_t *th, ig_rgba_t tint, ig_rgba_t bg) {
    return ig_wcag_adapt_fg(tint, bg, th, 4.8f);
}

/* ==================== Shared Timer Cleanup Helper ==================== */

static void ex_cancel_timer(ig_ctx_t *ctx, ig_timer_t *t) {
    if (!ctx || !t) return;
    if (!ig_timer_is_null(*t)) {
        ig_timer_cancel(ctx, *t);
        *t = IG_TIMER_NULL;
    }
}

static void ex_cleanup_all_timers(void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!app || !app->ctx) return;
    ex_cancel_timer(app->ctx, &app->ex_swamp_timer);
    if (ig_sig_is_alive(app->ctx, app->ex_swamp_playing)) {
        ig_sig_set_bool(app->ctx, app->ex_swamp_playing, false);
    }
}

/* ==================== Multicast Hardware Topology Model & State ==================== */

#define EX_MC_DRAG_APP_TYPE 0x4D434150ULL

typedef struct {
    const char *name;
    const char *mem_str;
    float       vram_mib;
    float       cpu_load_pct;
    ig_icon_t   icon;
    bool        is_game;
    bool        on_ext_mon; /* true = DISP-EXT-1 (RTX 5060 wired), false = DISP-INT-1 (Radeon 610M wired) */
} ex_mc_app_info_t;

static const ex_mc_app_info_t k_mc_apps[EX_MC_APP_COUNT] = {
    { "Counter-Strike: Source", "1.8 GiB", 1843.0f, 34.0f, IG_ICON_ZAP,      true,  true  },
    { "Zen Browser",            "188 MiB",  188.0f,  7.0f, IG_ICON_WINDOW,   false, true  },
    { "Discord",                "94 MiB",    94.0f,  4.0f, IG_ICON_INFO,     false, true  },
    { "Terminal",               "18 MiB",    18.0f,  2.0f, IG_ICON_TERMINAL, false, false },
    { "Steam",                  "142 MiB",  142.0f,  5.0f, IG_ICON_LAYERS,   false, false },
};

typedef struct ex_mc_ws ex_mc_ws_t;

typedef struct {
    site_app_t *app;
    ig_node_t   root_box;
    ig_sig_t    mode_sig;        /* i32: 0=Wide, 1=Medium, 2=Tablet, 3=Mobile */
    ig_sig_t    view_mode_sig;   /* i32: 0=Cards (4-col + IG_CANVAS_2D ribbons), 1=Pan/Zoom Schematic */
    ig_sig_t    drawer_open_sig; /* bool: Hardware Inspector drawer open */
    ig_node_t   pill_bypass, pill_bypass_txt;
    ig_node_t   pill_inspector, pill_inspector_txt;
    ig_node_t   pill_reset, pill_reset_txt;

    /* Floating zero-layout Drag Pill (declarative IG_POS_ABSOLUTE, transform + opacity only) */
    ig_node_t   drag_pill;
    ig_node_t   drag_pill_title;
    ig_node_t   drag_pill_hint;

    /* Per-Node Interactive State (scope-owned, zero globals) */
    bool        app_game_mode[EX_MC_APP_COUNT];
    bool        app_post_fx[EX_MC_APP_COUNT];
    bool        app_remember_rule[EX_MC_APP_COUNT];
    ig_sig_t    app_game_mode_sig;
    ig_sig_t    app_post_fx_sig;
    ig_sig_t    app_remember_sig;

    /* GPU Inspector controls */
    ig_sig_t    gpu_policy_sig;
    ig_sig_t    mem_saver_sig;
    ig_sig_t    mem_saver_txt;
    ig_sig_t    mem_warn_lbl;
    ig_sig_t    mem_warn_tone;

    /* Monitor Inspector controls (0=DISP-EXT-1, 1=DISP-INT-1) */
    int32_t     mon_scale[2];
    bool        mon_vrr[2];
    ig_sig_t    mon_scale_sig;
    ig_sig_t    mon_vrr_sig;

    /* System RAM live telemetry */
    ig_sig_t    ram_pct_txt;
    ig_sig_t    ram_sub_txt;
    ig_sig_t    ram_frac;

    /* Inspector panel reactive slot key */
    ig_sig_t    insp_slot_sig;
    int32_t     insp_last_kind;
    int32_t     insp_last_hw;
    int32_t     insp_list_ver;

    /* Multi-series IG_CHART live telemetry */
    ig_sig_t    chart_ver_sig;
    float       chart_gpu[8];
    float       chart_cpu[8];

    /* Pan/Zoom 2D Viewport Camera (for Schematic mode) */
    ig_viewport_2d_t schematic_vp;
    ig_sig_t         schematic_vp_ver;
    ig_sig_t         schematic_zoom_txt;
    ig_node_t        schematic_cv;
    bool             schematic_auto_fitted;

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
    int32_t     drag_app_idx;
    int32_t     drag_over_target;
    ig_sig_t    ribbon_ver_sig;   /* paint-only repaint trigger for all 3 IG_CANVAS_2D channels */

    ig_node_t   card_ccd1, card_ccd2, card_ram;
    ig_node_t   card_rtx, card_apu;
    ig_node_t   card_ext, card_int;
    ig_node_t   app_cards[EX_MC_APP_COUNT];
    ig_node_t   app_tag_status[EX_MC_APP_COUNT];
    ig_node_t   app_tag_status_txt[EX_MC_APP_COUNT];
    ig_node_t   app_tag_gpu[EX_MC_APP_COUNT];
    ig_node_t   app_tag_gpu_txt[EX_MC_APP_COUNT];
    ig_node_t   app_tag_ccd[EX_MC_APP_COUNT];
    ig_node_t   app_tag_ccd_txt[EX_MC_APP_COUNT];
    ig_node_t   app_tag_flags[EX_MC_APP_COUNT];
    ig_node_t   app_tag_flags_txt[EX_MC_APP_COUNT];
    ig_node_t   bar_ccd1, bar_ccd2, bar_ram, bar_rtx, bar_apu;
    ig_node_t   mon_bypass_pill, mon_bypass_txt;
    ig_node_t   mon_ext_vrr_pill, mon_ext_vrr_txt;
    ig_node_t   mon_ext_scale_pill, mon_ext_scale_txt;
    ig_node_t   mon_int_scale_pill, mon_int_scale_txt;
    ig_node_t   mon_int_vrr_pill, mon_int_vrr_txt;
    ig_node_t   ov_bypass_box, ov_bypass_title;
    ig_node_t   ov_saving_box, ov_saving_title;
    /* 3 zero-alloc IG_CANVAS_2D Bezier channels (replacing 16 manual IG_NODE_VECTOR nodes!) */
    ig_node_t   chan_cpu_cv, chan_gpu_cv, chan_mon_cv;
    ig_node_t   leg_dot_bypass, leg_dot_dgpu, leg_dot_apu, leg_dot_cross;
    ig_node_t   sum_bypass_dot;
};

/* ---- Pure Model Helpers ---- */

static bool ex_mc_app_is_game(const ex_mc_rt_t *rt, uint32_t i) {
    if (i >= EX_MC_APP_COUNT) return false;
    return rt ? rt->app_game_mode[i] : k_mc_apps[i].is_game;
}

static bool ex_mc_app_is_direct_bypass(const ex_mc_rt_t *rt, const site_app_t *app, ig_ctx_t *ctx, uint32_t i) {
    if (i >= EX_MC_APP_COUNT) return false;
    return ex_mc_app_is_game(rt, i) && app->ex_mc_app_gpu[i] == 0 &&
           ig_sig_get_bool(ctx, app->ex_mc_direct_bypass);
}

static bool ex_mc_app_is_cross_gpu(const site_app_t *app, uint32_t i) {
    if (i >= EX_MC_APP_COUNT) return false;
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

static void ex_mc_sync_mem_saver(ig_ctx_t *ctx, ex_mc_rt_t *rt) {
    if (!ctx || !rt || !rt->app) return;
    site_app_t *app = rt->app;
    float thresh = ig_clampf(ig_sig_get_f32(ctx, rt->mem_saver_sig), 50.0f, 95.0f);
    bool is_apu = (ig_sig_get_i32(ctx, app->ex_mc_sel_kind) == 3 &&
                   ig_sig_get_i32(ctx, app->ex_mc_sel_hw_idx) == 1);
    float vram_pct = (is_apu ? ig_sig_get_f32(ctx, app->ex_mc_apu_frac)
                             : ig_sig_get_f32(ctx, app->ex_mc_rtx_frac)) * 100.0f;
    bool over = (vram_pct >= thresh);
    IG_BATCH(ctx) {
        ig_sig_fmt(ctx, rt->mem_saver_txt, "Limit %.0f%% \xC2\xB7 VRAM %.0f%%",
                   (double)thresh, (double)vram_pct);
        ig_sig_set_str(ctx, rt->mem_warn_lbl, over ? "VRAM Over Limit" : "Headroom OK");
        ig_sig_set_i32(ctx, rt->mem_warn_tone, over ? (int32_t)IG_TONE_WARNING : (int32_t)IG_TONE_SUCCESS);
    }
}

static void ex_mc_bump_insp_slot_if_needed(ig_ctx_t *ctx, ex_mc_rt_t *rt, bool force_list) {
    if (!ctx || !rt || !rt->app) return;
    int32_t sel_kind = ig_sig_get_i32(ctx, rt->app->ex_mc_sel_kind);
    int32_t hw_idx   = (sel_kind == 0) ? 0 : ig_sig_get_i32(ctx, rt->app->ex_mc_sel_hw_idx);
    if (force_list) rt->insp_list_ver++;
    if (sel_kind != rt->insp_last_kind || hw_idx != rt->insp_last_hw || force_list) {
        rt->insp_last_kind = sel_kind;
        rt->insp_last_hw   = hw_idx;
        ig_sig_set_i32(ctx, rt->insp_slot_sig,
                       (rt->insp_list_ver << 6) | ((sel_kind & 0x7) << 3) | (hw_idx & 0x7));
    }
}

static void ex_mc_update_inspector_copy(ig_ctx_t *ctx, ex_mc_rt_t *rt,
                                        int32_t sel_kind, int32_t hw_idx, int32_t sel,
                                        float ccd1_pct, float ccd2_pct, float ram_gb, float ram_f,
                                        bool any_bypass) {
    site_app_t *app = rt->app;
    if (sel_kind == 1) {
        int ci = (hw_idx == 1) ? 1 : 0;
        ig_sig_set_str(ctx, app->ex_mc_insp_kicker, "PROCESSOR CORE GROUP");
        ig_sig_fmt(ctx, app->ex_mc_insp_name, "Core Group %d (CCD %d)", ci + 1, ci);
        ig_sig_fmt(ctx, app->ex_mc_insp_meta, "%s \xC2\xB7 %.0f%% load \xC2\xB7 32 MiB L3",
                   ci == 0 ? "Cores 0-7 / 16-23" : "Cores 8-15 / 24-31",
                   (double)(ci == 0 ? ccd1_pct : ccd2_pct));
        ig_sig_fmt(ctx, app->ex_mc_insp_body,
                   "Shared 32 MiB L3 cache domain. Drag any app onto CCD %d or migrate pinned workloads below.", ci);
    } else if (sel_kind == 2) {
        ig_sig_set_str(ctx, app->ex_mc_insp_kicker, "SYSTEM MEMORY");
        ig_sig_set_str(ctx, app->ex_mc_insp_name, "32 GB DDR5");
        ig_sig_fmt(ctx, app->ex_mc_insp_meta, "%.1f / 32.0 GB (%.0f%%) \xC2\xB7 Swap 0 MiB",
                   (double)ram_gb, (double)(ram_f * 100.0f));
        ig_sig_set_str(ctx, app->ex_mc_insp_body,
                       "Unified main memory shared with Radeon 610M integrated graphics. Click any app below to inspect routing.");
    } else if (sel_kind == 3) {
        int gi = (hw_idx == 1) ? 1 : 0;
        ig_sig_set_str(ctx, app->ex_mc_insp_kicker, "GRAPHICS CARD");
        ig_sig_set_str(ctx, app->ex_mc_insp_name, gi == 0 ? "NVIDIA RTX 5060" : "AMD Radeon 610M");
        ig_sig_fmt(ctx, app->ex_mc_insp_meta, "VRAM %s \xC2\xB7 %s",
                   gi == 0 ? ig_sig_get_str(ctx, app->ex_mc_rtx_vram) : ig_sig_get_str(ctx, app->ex_mc_apu_vram),
                   gi == 0 ? ig_sig_get_str(ctx, app->ex_mc_rtx_stats) : ig_sig_get_str(ctx, app->ex_mc_apu_stats));
        ig_sig_set_str(ctx, app->ex_mc_insp_body,
                       gi == 0 ? "Discrete gaming GPU wired to DISP-EXT-1. Drop apps on this card or tune policy below."
                               : "Integrated APU wired to DISP-INT-1; offloads desktop apps to keep RTX 5060 VRAM free.");
    } else if (sel_kind == 4) {
        int mi = (hw_idx == 1) ? 1 : 0;
        ig_sig_set_str(ctx, app->ex_mc_insp_kicker, "DISPLAY OUTPUT");
        ig_sig_set_str(ctx, app->ex_mc_insp_name, mi == 0 ? "DISP-EXT-1" : "DISP-INT-1");
        ig_sig_fmt(ctx, app->ex_mc_insp_meta, "%s \xC2\xB7 %s \xC2\xB7 %s",
                   mi == 0 ? "2560x1440 \xC2\xB7 144 Hz" : "2560x1600 \xC2\xB7 165 Hz",
                   ex_mc_scale_str(rt->mon_scale[mi]),
                   rt->mon_vrr[mi] ? "VRR On" : "VRR Off");
        ig_sig_set_str(ctx, app->ex_mc_insp_body,
                       mi == 0
                           ? (any_bypass ? "Wired to RTX 5060. Zero-copy Direct Bypass scanout is active for lowest frame latency."
                                         : "Wired to RTX 5060. Running through linear composited output.")
                           : "Wired to Radeon 610M integrated graphics. Runs desktop apps at 0 MiB discrete GPU VRAM.");
    } else {
        ig_sig_set_str(ctx, app->ex_mc_insp_kicker, "APP ROUTING");
        ig_sig_set_str(ctx, app->ex_mc_insp_name, k_mc_apps[sel].name);
        ig_sig_fmt(ctx, app->ex_mc_insp_meta, "%s \xC2\xB7 %s",
                   k_mc_apps[sel].mem_str, k_mc_apps[sel].on_ext_mon ? "DISP-EXT-1" : "DISP-INT-1");
        ig_sig_set_str(ctx, app->ex_mc_insp_body,
                       "Drag cards onto any GPU or CCD, or adjust affinity and switches below.");
    }
}

static void ex_mc_recompute_signals(ig_ctx_t *ctx, ex_mc_rt_t *rt, bool force_insp_list) {
    if (!ctx || !rt || !rt->app) return;
    site_app_t *app = rt->app;

    bool    db  = ig_sig_get_bool(ctx, app->ex_mc_direct_bypass);
    int32_t flt = ig_sig_get_i32(ctx, app->ex_mc_filter);
    int32_t sel = ig_sig_get_i32(ctx, app->ex_mc_selected);
    if (sel < 0 || (uint32_t)sel >= EX_MC_APP_COUNT) sel = 0;
    int32_t sel_kind = ig_sig_get_i32(ctx, app->ex_mc_sel_kind);
    int32_t hw_idx   = ig_sig_get_i32(ctx, app->ex_mc_sel_hw_idx);
    int32_t policy   = ig_sig_get_i32(ctx, rt->gpu_policy_sig);

    float rtx_mib = (policy == 1) ? 2180.0f : 615.0f;
    float apu_mib = 104.0f, ram_mib = 6840.0f, ccd1_pct = 12.0f, ccd2_pct = 1.0f;
    uint32_t rtx_apps = 0u, apu_apps = 0u, saving_dgpu = 0u, visible_cnt = 0u;
    bool any_bypass = false;

    for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
        float app_vram = ex_mc_app_live_vram_mib(rt, i);
        ram_mib += ex_mc_app_live_ram_mib(rt, i);
        if (ex_mc_app_visible_in_filter(rt, app, flt, i)) visible_cnt++;
        if (app->ex_mc_app_gpu[i] == 0) { rtx_mib += app_vram; rtx_apps++; }
        else { apu_mib += app_vram * 0.55f; apu_apps++; if (k_mc_apps[i].on_ext_mon) saving_dgpu++; }
        if (app->ex_mc_app_ccd[i] == 0) ccd1_pct += k_mc_apps[i].cpu_load_pct;
        else if (app->ex_mc_app_ccd[i] == 1) ccd2_pct += k_mc_apps[i].cpu_load_pct;
        else { ccd1_pct += k_mc_apps[i].cpu_load_pct * 0.4f; ccd2_pct += k_mc_apps[i].cpu_load_pct * 0.6f; }
        if (ex_mc_app_is_direct_bypass(rt, app, ctx, i)) any_bypass = true;
    }

    if (rtx_mib > 7980.0f) rtx_mib = 7980.0f;
    if (apu_mib > 504.0f)  apu_mib = 504.0f;
    ccd1_pct = ig_clampf(ccd1_pct, 4.0f, 98.0f);
    ccd2_pct = ig_clampf(ccd2_pct, 4.0f, 98.0f);

    float ram_gb = ig_clampf(ram_mib / 1024.0f, 4.0f, 31.2f);
    float ram_f  = ig_clampf(ram_gb / 32.0f, 0.10f, 0.98f);
    int rtx_w = (int)(12.0f + (rtx_mib / 8192.0f) * 86.0f + (db ? 0.0f : 4.0f));
    int rtx_u = (int)ig_clampf((rtx_mib / 8192.0f) * 165.0f, 8.0f, 99.0f);
    int apu_w = (int)(3.0f + (apu_mib / 512.0f) * 4.0f);
    int apu_u = (int)ig_clampf((apu_mib / 512.0f) * 26.0f, 4.0f, 88.0f);
    int32_t mon_i = (sel_kind == 4 && hw_idx == 1) ? 1 : 0;

    app->ex_mc_syncing = true;
    IG_BATCH(ctx) {
        ig_sig_fmt(ctx, app->ex_mc_bypass_pill, "Direct Bypass: %s", db ? "On" : "Off");
        ig_sig_fmt(ctx, app->ex_mc_open_lbl, "%u open", visible_cnt);
        ig_sig_set_str(ctx, app->ex_mc_bypass_title, any_bypass ? "Direct Bypass Active" : "Composited Output");
        ig_sig_set_str(ctx, app->ex_mc_bypass_desc,
                       any_bypass ? "Your fullscreen game is talking straight to the monitor for lowest lag."
                                  : "Enable Direct Bypass and assign a Game Mode app to RTX 5060 for zero-copy scanout.");
        ig_sig_fmt(ctx, app->ex_mc_saving_title, "%u %s Saving Gaming GPU",
                   saving_dgpu, saving_dgpu == 1u ? "App" : "Apps");
        ig_sig_set_str(ctx, app->ex_mc_saving_desc,
                       saving_dgpu > 0u ? "Running on integrated graphics to keep gaming memory free and fans quiet."
                                        : "All external-monitor apps are on the gaming GPU. Move desktop apps to save VRAM.");
        ig_sig_fmt(ctx, app->ex_mc_rtx_vram, "%.1f / 8.0 GiB", (double)(rtx_mib / 1024.0f));
        ig_sig_fmt(ctx, app->ex_mc_rtx_stats, "%u %s \xC2\xB7 %d W \xC2\xB7 %d%%",
                   rtx_apps, rtx_apps == 1u ? "app" : "apps", rtx_w, rtx_u);
        ig_sig_fmt(ctx, app->ex_mc_apu_vram, "%.0f / 512 MiB", (double)apu_mib);
        ig_sig_fmt(ctx, app->ex_mc_apu_stats, "%u %s \xC2\xB7 %d W \xC2\xB7 %d%%",
                   apu_apps, apu_apps == 1u ? "app" : "apps", apu_w, apu_u);
        ig_sig_fmt(ctx, app->ex_mc_ccd1_pct, "%.0f%%", (double)ccd1_pct);
        ig_sig_fmt(ctx, app->ex_mc_ccd2_pct, "%.0f%%", (double)ccd2_pct);
        ig_sig_fmt(ctx, rt->ram_pct_txt, "%.0f%%", (double)(ram_f * 100.0f));
        ig_sig_fmt(ctx, rt->ram_sub_txt, "%.1f / 32.0 GB DDR5", (double)ram_gb);
        ig_sig_set_f32(ctx, rt->ram_frac, ram_f);
        ig_sig_fmt(ctx, app->ex_mc_smooth_stats, "DISP-EXT-1 \xC2\xB7 144 FPS \xC2\xB7 %s", any_bypass ? "6.9ms" : "7.4ms");
        ig_sig_set_f32(ctx, app->ex_mc_rtx_frac, ig_clampf(rtx_mib / 8192.0f, 0.04f, 1.0f));
        ig_sig_set_f32(ctx, app->ex_mc_apu_frac, ig_clampf(apu_mib / 512.0f, 0.08f, 1.0f));
        ig_sig_set_f32(ctx, app->ex_mc_ccd1_frac, ccd1_pct / 100.0f);
        ig_sig_set_f32(ctx, app->ex_mc_ccd2_frac, ccd2_pct / 100.0f);
        ex_mc_update_inspector_copy(ctx, rt, sel_kind, hw_idx, sel, ccd1_pct, ccd2_pct, ram_gb, ram_f, any_bypass);

        float base_gpu = ig_clampf((rtx_mib / 8192.0f) * 88.0f + (any_bypass ? 10.0f : 4.0f), 8.0f, 96.0f);
        float base_cpu = ig_clampf(ccd1_pct, 10.0f, 92.0f);
        static const float k_gpu_d[8] = { -6.0f, -3.5f, 2.0f, -1.5f, 4.5f, 1.5f, -2.0f, 0.0f };
        static const float k_cpu_d[8] = { -4.0f,  2.5f, -1.5f, 3.0f, -2.5f, 1.0f,  2.0f, 0.0f };
        for (uint32_t k = 0u; k < 8u; k++) {
            rt->chart_gpu[k] = ig_clampf(base_gpu + k_gpu_d[k], 4.0f, 99.0f);
            rt->chart_cpu[k] = ig_clampf(base_cpu + k_cpu_d[k], 4.0f, 99.0f);
        }
        if (!ig_sig_is_null(rt->chart_ver_sig)) {
            ig_sig_set_i32(ctx, rt->chart_ver_sig, ig_sig_get_i32(ctx, rt->chart_ver_sig) + 1);
        }
        ig_sig_set_i32(ctx, app->ex_mc_gpu_sel, app->ex_mc_app_gpu[sel]);
        ig_sig_set_i32(ctx, app->ex_mc_ccd_sel, app->ex_mc_app_ccd[sel]);
        ig_sig_set_bool(ctx, rt->app_game_mode_sig, rt->app_game_mode[sel]);
        ig_sig_set_bool(ctx, rt->app_post_fx_sig, rt->app_post_fx[sel]);
        ig_sig_set_bool(ctx, rt->app_remember_sig, rt->app_remember_rule[sel]);
        ig_sig_set_i32(ctx, rt->mon_scale_sig, rt->mon_scale[mon_i]);
        ig_sig_set_bool(ctx, rt->mon_vrr_sig, rt->mon_vrr[mon_i]);
        ig_sig_set_i32(ctx, app->ex_mc_rev, ig_sig_get_i32(ctx, app->ex_mc_rev) + 1);
    }
    app->ex_mc_syncing = false;
    ex_mc_sync_mem_saver(ctx, rt);
    ex_mc_bump_insp_slot_if_needed(ctx, rt, force_insp_list);
}

/* ---- Interactive Callbacks & Paint Helpers ---- */

static void ex_mc_push_toast(ig_ctx_t *ctx, site_app_t *app, const char *msg, ig_tone_t tone) {
    if (!ctx || !app || !msg) return;
    ig_toast_mgr_t *tm = ig_win_toasts(ctx, app->win);
    if (tm) ig_toast_push(tm, msg, tone, 2200u);
}

static void ex_mc_on_toggle_bypass(ig_ev_t *ev, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app) return;
    ig_sig_set_bool(ev->ctx, rt->app->ex_mc_direct_bypass, !ig_sig_get_bool(ev->ctx, rt->app->ex_mc_direct_bypass));
    ex_mc_recompute_signals(ev->ctx, rt, false);
}

static void ex_mc_on_bypass_switch(ig_ctx_t *ctx, bool checked, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app || rt->app->ex_mc_syncing) return;
    ig_sig_set_bool(ctx, rt->app->ex_mc_direct_bypass, checked);
    ex_mc_recompute_signals(ctx, rt, false);
}

static void ex_mc_on_reset_topology(ig_ev_t *ev, void *ud) {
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
    IG_BATCH(ev->ctx) {
        ig_sig_set_bool(ev->ctx, app->ex_mc_direct_bypass, true);
        ig_sig_set_i32(ev->ctx, app->ex_mc_filter, 0);
        ig_sig_set_i32(ev->ctx, app->ex_mc_selected, 0);
        ig_sig_set_i32(ev->ctx, app->ex_mc_sel_kind, 0);
        ig_sig_set_i32(ev->ctx, app->ex_mc_sel_hw_idx, 0);
        ig_sig_set_i32(ev->ctx, rt->gpu_policy_sig, 0);
        ig_sig_set_f32(ev->ctx, rt->mem_saver_sig, 75.0f);
    }
    ex_mc_recompute_signals(ev->ctx, rt, true);
    ex_mc_push_toast(ev->ctx, app, "Topology routing reset to defaults", IG_TONE_ACCENT);
}

static void ex_mc_on_filter_change(ig_ctx_t *ctx, int32_t idx, void *ud) { (void)idx; ex_mc_recompute_signals(ctx, (ex_mc_rt_t *)ud, false); }

static void ex_mc_on_gpu_change(ig_ctx_t *ctx, int32_t idx, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app || rt->app->ex_mc_syncing) return;
    int32_t sel = ig_sig_get_i32(ctx, rt->app->ex_mc_selected);
    if (sel < 0 || (uint32_t)sel >= EX_MC_APP_COUNT) return;
    rt->app->ex_mc_app_gpu[sel] = (idx == 0) ? 0 : 1;
    ex_mc_recompute_signals(ctx, rt, false);
}

static void ex_mc_on_ccd_change(ig_ctx_t *ctx, int32_t idx, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app || rt->app->ex_mc_syncing) return;
    int32_t sel = ig_sig_get_i32(ctx, rt->app->ex_mc_selected);
    if (sel < 0 || (uint32_t)sel >= EX_MC_APP_COUNT) return;
    rt->app->ex_mc_app_ccd[sel] = (idx >= 0 && idx <= 2) ? idx : 2;
    ex_mc_recompute_signals(ctx, rt, false);
}

static void ex_mc_on_app_game_mode(ig_ctx_t *ctx, bool checked, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app || rt->app->ex_mc_syncing) return;
    int32_t sel = ig_sig_get_i32(ctx, rt->app->ex_mc_selected);
    if (sel >= 0 && (uint32_t)sel < EX_MC_APP_COUNT) { rt->app_game_mode[sel] = checked; ex_mc_recompute_signals(ctx, rt, false); }
}

static void ex_mc_on_app_post_fx(ig_ctx_t *ctx, bool checked, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app || rt->app->ex_mc_syncing) return;
    int32_t sel = ig_sig_get_i32(ctx, rt->app->ex_mc_selected);
    if (sel >= 0 && (uint32_t)sel < EX_MC_APP_COUNT) { rt->app_post_fx[sel] = checked; ex_mc_recompute_signals(ctx, rt, false); }
}

static void ex_mc_on_app_remember(ig_ctx_t *ctx, bool checked, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app || rt->app->ex_mc_syncing) return;
    int32_t sel = ig_sig_get_i32(ctx, rt->app->ex_mc_selected);
    if (sel >= 0 && (uint32_t)sel < EX_MC_APP_COUNT) { rt->app_remember_rule[sel] = checked; ex_mc_recompute_signals(ctx, rt, false); }
}

static void ex_mc_on_gpu_policy(ig_ctx_t *ctx, int32_t idx, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app || rt->app->ex_mc_syncing) return;
    for (uint32_t i = 0u; i < EX_MC_APP_COUNT; i++) {
        rt->app->ex_mc_app_gpu[i] = (idx == 0) ? (ex_mc_app_is_game(rt, i) ? 0 : 1) : ((idx == 1) ? 0 : 1);
    }
    ex_mc_recompute_signals(ctx, rt, false);
    const char *pname = (idx == 1) ? "dGPU Only (RTX 5060)" : (idx == 2 ? "APU Eco (Radeon 610M)" : "Balanced");
    char msg[96]; snprintf(msg, sizeof(msg), "Desktop policy -> %s", pname);
    ex_mc_push_toast(ctx, rt->app, msg, idx == 1 ? IG_TONE_WARNING : IG_TONE_SUCCESS);
}

static void ex_mc_on_mon_scale(ig_ctx_t *ctx, int32_t idx, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app || rt->app->ex_mc_syncing) return;
    int32_t mi = (ig_sig_get_i32(ctx, rt->app->ex_mc_sel_hw_idx) == 1) ? 1 : 0;
    rt->mon_scale[mi] = (idx >= 0 && idx <= 2) ? idx : 0;
    ex_mc_recompute_signals(ctx, rt, false);
}

static void ex_mc_on_mon_vrr(ig_ctx_t *ctx, bool checked, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app || rt->app->ex_mc_syncing) return;
    int32_t mi = (ig_sig_get_i32(ctx, rt->app->ex_mc_sel_hw_idx) == 1) ? 1 : 0;
    rt->mon_vrr[mi] = checked;
    ex_mc_recompute_signals(ctx, rt, false);
}

static void ex_mc_on_migrate_ccd(ig_ev_t *ev, void *ud) {
    ex_mc_migrate_ud_t *mu = (ex_mc_migrate_ud_t *)ud;
    if (!mu || !mu->rt || !mu->rt->app || mu->app_idx >= EX_MC_APP_COUNT) return;
    mu->rt->app->ex_mc_app_ccd[mu->app_idx] = mu->dst_ccd;
    ex_mc_recompute_signals(ev->ctx, mu->rt, true);
    char msg[96]; snprintf(msg, sizeof(msg), "Migrated %s -> CCD %d", k_mc_apps[mu->app_idx].name, mu->dst_ccd);
    ex_mc_push_toast(ev->ctx, mu->rt->app, msg, IG_TONE_ACCENT);
}

static void ex_mc_mem_saver_effect(ig_ctx_t *ctx, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (!rt || !rt->app) return;
    (void)ig_sig_get_f32(ctx, rt->mem_saver_sig);
    (void)ig_sig_get_f32(ctx, rt->app->ex_mc_rtx_frac);
    (void)ig_sig_get_f32(ctx, rt->app->ex_mc_apu_frac);
    (void)ig_sig_get_i32(ctx, rt->app->ex_mc_sel_kind);
    (void)ig_sig_get_i32(ctx, rt->app->ex_mc_sel_hw_idx);
    ex_mc_sync_mem_saver(ctx, rt);
}

static void ex_mc_select_entity(ig_ctx_t *ctx, ex_mc_rt_t *rt, int32_t kind, int32_t idx) {
    if (!ctx || !rt || !rt->app) return;
    IG_BATCH(ctx) {
        ig_sig_set_i32(ctx, rt->app->ex_mc_sel_kind, kind);
        if (kind == 0) ig_sig_set_i32(ctx, rt->app->ex_mc_selected, idx);
        else           ig_sig_set_i32(ctx, rt->app->ex_mc_sel_hw_idx, idx);
    }
    ex_mc_recompute_signals(ctx, rt, false);
    if (ig_sig_get_i32(ctx, rt->mode_sig) != 0) {
        ig_sig_set_bool(ctx, rt->drawer_open_sig, true);
    }
}

static void ex_mc_on_node_click(ig_ev_t *ev, void *ud) {
    ex_mc_select_ud_t *su = (ex_mc_select_ud_t *)ud;
    if (su) ex_mc_select_entity(ev->ctx, su->rt, su->kind, su->idx);
}

static void ex_mc_on_toggle_inspector(ig_ev_t *ev, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (rt) ig_sig_set_bool(ev->ctx, rt->drawer_open_sig, !ig_sig_get_bool(ev->ctx, rt->drawer_open_sig));
}

static void ex_mc_on_open_inspector(ig_ev_t *ev, void *ud) {
    ex_mc_rt_t *rt = (ex_mc_rt_t *)ud;
    if (rt) ig_sig_set_bool(ev->ctx, rt->drawer_open_sig, true);
}

static void ex_mc_style_tag(ig_ctx_t *ctx, ig_node_t box, ig_node_t txt,
                            const ig_theme_t *th, const ig_tokens_t *tok,
                            ig_rgba_t tint, const char *label, bool show) {
    if (!ig_node_is_alive(ctx, box)) return;
    if (!show) { ig_node_set_opacity(ctx, box, 0.0f); return; }
    ig_rgba_t bg  = ig_rgba_mix(tok->surface_card, tint, tok->is_dark ? 0.22f : 0.14f);
    ig_rgba_t brd = ig_wcag_adapt_fg(tint, tok->surface_card, th, 3.1f);
    ig_rgba_t fg  = ig_wcag_adapt_fg(tint, bg, th, 4.8f);
    ig_style_t st = *ig_node_get_style(ctx, box);
    st.opacity = 1.0f; st.bg_kind = IG_BG_SOLID; st.bg_tok = IG_TOK_NONE; st.bg_color = bg;
    st.border_tok = IG_TOK_NONE; st.border_color = brd; st.border_w = 1.0f;
    ig_node_set_style(ctx, box, &st);
    if (ig_node_is_alive(ctx, txt)) {
        if (label) ig_node_set_text(ctx, txt, label);
        ig_node_set_fg_color(ctx, txt, fg);
    }
}

static void ex_mc_style_chrome_pill(ig_ctx_t *ctx, ig_node_t btn, ig_node_t txt,
                                    const ig_theme_t *th, const ig_tokens_t *tok,
                                    ig_rgba_t tint, bool active) {
    if (!ig_node_is_alive(ctx, btn)) return;
    ig_rgba_t bg  = ex_col_pill_bg(tok, tint, active);
    ig_rgba_t fg  = active ? ex_col_pill_fg(th, tint, bg) : tok->fg_secondary;
    ig_style_t st = *ig_node_get_style(ctx, btn);
    st.bg_kind = IG_BG_SOLID; st.elev = IG_ELEV_1; st.inner_rim = 0.14f;
    if (active) {
        st.bg_tok = IG_TOK_NONE; st.bg_color = bg;
        st.border_tok = IG_TOK_NONE; st.border_color = ex_col_pill_border(th, tok, tint, true);
        st.border_w = 1.25f;
    } else {
        st.bg_tok = IG_TOK_SURFACE_ELEVATED; st.border_tok = IG_TOK_NONE; st.border_w = 0.0f;
    }
    ig_node_set_style(ctx, btn, &st);
    if (ig_node_is_alive(ctx, txt)) ig_node_set_fg_color(ctx, txt, fg);
    ig_a11y_set_states(ctx, btn, IG_A11Y_STATE_PRESSED, active);
}

static void ex_mc_set_bar_paint(ig_ctx_t *ctx, ig_node_t bar, float frac, ig_rgba_t col) {
    if (!ig_node_is_alive(ctx, bar)) return;
    ig_style_t st = *ig_node_get_style(ctx, bar);
    st.bg_kind = IG_BG_SOLID; st.bg_tok = IG_TOK_NONE; st.bg_color = col;
    st.use_paint_frac = true; st.paint_w_frac = ig_clampf(frac, 0.04f, 1.0f); st.paint_h_frac = 1.0f;
    ig_node_set_style(ctx, bar, &st);
}

static float ex_mc_card_center_y(const ig_ctx_t *ctx, ig_node_t card, ig_rect_t chan, float fallback_frac) {
    if (ig_node_is_alive(ctx, card)) {
        ig_rect_t cr = ig_node_rect(ctx, card);
        if (cr.h > 1.0f) {
            float cy = (cr.y + cr.h * 0.5f) - chan.y;
            float lim = chan.h > 12.0f ? 6.0f : 1.0f;
            return ig_clampf(cy, lim, chan.h - lim);
        }
    }
    return chan.h * fallback_frac;
}

static bool ex_mc_app_is_spotlighted(const site_app_t *app, int32_t fkind, int32_t fidx, uint32_t app_i) {
    if (fkind < 0) return true;
    if (fkind == 0) return (int32_t)app_i == fidx;
    if (fkind == 1) return app->ex_mc_app_ccd[app_i] == fidx;
    if (fkind == 2) return app->ex_mc_app_gpu[app_i] == 1;
    if (fkind == 3) return app->ex_mc_app_gpu[app_i] == fidx;
    if (fkind == 4) return k_mc_apps[app_i].on_ext_mon == (fidx == 0);
    return false;
}

#endif /* IGNI_FLAGSHIP_SITE_EX_TOPO_STATE_H */
