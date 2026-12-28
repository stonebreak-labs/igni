#ifndef IGNI_FLAGSHIP_SITE_STATE_H
#define IGNI_FLAGSHIP_SITE_STATE_H

#include <igni/short.h>
#include "site_nav_meta.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#ifdef __wasm__
#define site_wire_prefetch(ctx, node, path) ig_router_wire_prefetch((ctx), (node), (path))
#ifndef IG_WASM_CHUNK
#include <igni/backends/wasm/ig_wasm.h>
#endif
#else
#define site_wire_prefetch(ctx, node, path) ((void)(ctx), (void)(node), (void)(path))
#include <time.h>
#endif

/* ==================== Top-Level Routes, Docs & Component Wiki Slugs ==================== */

typedef enum {
    SITE_ROUTE_HOME = 0,
    SITE_ROUTE_MANIFESTO,
    SITE_ROUTE_COMPONENTS,
    SITE_ROUTE_DOCS,
    SITE_ROUTE_BENCHMARKS,
    SITE_ROUTE_STUDIO,
    SITE_ROUTE_EXAMPLES
} site_route_t;

#define EX_MC_APP_COUNT        5u
#define EX_SWAMP_TRACK_COUNT   5u

typedef struct {
    const char *slug;
    const char *title;
    const char *short_label;
    const char *category;
    const char *tagline;
    const char *badge;
    ig_icon_t  icon;
} site_ex_page_t;

typedef struct {
    const char *name;
    const char *type;
    const char *def_val;
    const char *desc;
} site_comp_prop_t;

typedef struct {
    const char *name;
    const char *category;
    uint32_t    page_idx;
    const char *badge;
    const char *summary;
    ig_icon_t  icon;
} site_comp_catalog_item_t;

typedef struct {
    const char             *slug;
    const char             *category;
    const char             *title;
    const char             *short_label;
    const char             *subtitle;
    const char             *badge;
    const char             *overview;
    const char             *code_title;
    const char             *code_snippet;
    const char             *kb_contract;
    const char             *wcag_contract;
    const site_comp_prop_t *props;
    uint32_t                prop_count;
} site_comp_page_t;

typedef struct {
    const char *slug;
    const char *section;
    const char *title;
    const char *subtitle;
    const char *badge;
    const char *lead;
    const char *body_a;
    const char *heading_b;
    const char *body_b;
    const char *code_title;
    const char *code_snippet;
    const char *demo_title;
    const char *demo_caption;
} site_doc_page_t;

typedef struct {
    uint32_t    id;
    const char *name;
    const char *path;
    const char *badge;
    const char *source;
} site_studio_file_t;

typedef struct {
    uint64_t    key;
    char        label[40];
    int32_t     score;
} site_for_item_t;

typedef struct {
    site_for_item_t items[12];
    uint32_t        count;
    uint64_t        next_key;
} site_for_list_t;

/* ==================== Application Model (Zero Globals in Core) ==================== */

struct site_app;
typedef void (*site_studio_result_fn)(ig_ctx_t *ctx, struct site_app *app,
                                      bool ok, double compile_ms,
                                      uint32_t bin_bytes, uint32_t lint_warnings,
                                      const char *diag, void *ud);
typedef void (*site_studio_compile_fn)(ig_ctx_t *ctx, struct site_app *app,
                                       ig_scope_t host_scope, ig_node_t preview_root,
                                       const char *src, size_t src_len,
                                       site_studio_result_fn on_result, void *ud);
typedef void (*site_studio_detach_fn)(ig_ctx_t *ctx, struct site_app *app, ig_node_t expected_root);
typedef bool (*site_studio_tick_fn)(void *wb, float dt_sec);

typedef struct site_app {
    ig_ctx_t          *ctx;
    ig_win_t           win;
    ig_scope_t         app_scope;

    /* Lazy route-chunk initialization guards (0 overhead on initial Home #/ boot) */
    bool               manifesto_inited;
    bool               components_inited;
    bool               examples_inited;
    bool               docs_inited;
    bool               bench_inited;
    bool               studio_inited;

    site_studio_compile_fn     studio_compile_fn;
    site_studio_detach_fn      studio_detach_fn;
    site_studio_tick_fn        studio_tick_fn;
    void                  *studio_real_wb;
    void                  *studio_wb;

    /* Navigation & Browser Routing Signals */
    ig_sig_t           route_sig;        /* i32: site_route_t */
    ig_sig_t           comp_idx_sig;     /* i32: 0..SITE_COMP_COUNT-1 */
    ig_sig_t           ex_idx_sig;       /* i32: 0..SITE_EX_COUNT-1 */
    ig_sig_t           doc_idx_sig;      /* i32: 0..SITE_DOC_COUNT-1 */
    ig_sig_t           zoom_idx_sig;     /* i32: 0=100%, 1=125%, 2=150% */
    ig_sig_t           comp_sidebar_sig; /* bool: component wiki sidebar expanded */
    ig_sig_t           docs_sidebar_sig; /* bool: docs sidebar expanded */

    /* Section 1 — Home Inline "Try Pure C11 Live" Playground */
    ig_doc_t           home_play_doc;
    ig_sig_t           home_play_status;       /* str: live compile/preview status pill */
    ig_sig_t           home_play_tone;         /* i32: ig_tone_t */
    ig_sig_t           home_play_telemetry;    /* str: 1-line live telemetry strip */
    ig_sig_t           home_play_has_err;      /* bool: inline compiler error visible */
    ig_sig_t           home_play_diag;         /* str: inline compiler error text */
    ig_node_t          home_play_editor_node;
    ig_node_t          home_play_preview_root;
    ig_node_t          home_play_status_dot;
    ig_scope_t         home_play_host_scope;
    uint64_t            home_layout_base;

    /* Section 2 — Manifesto Pipeline & Live Self-Auditor State */
    ig_sig_t           man_pipe_mode;       /* i32: 0=Paint-Only, 1=Layout-Affecting */
    ig_sig_t           man_audit_runs;      /* i32 */
    ig_sig_t           man_audit_nodes;     /* str */
    ig_sig_t           man_audit_overflows; /* str */
    ig_sig_t           man_audit_text_ov;   /* str */
    ig_sig_t           man_audit_overlaps;  /* str */
    ig_sig_t           man_audit_contrast;  /* str */
    ig_sig_t           man_audit_targets;   /* str */
    ig_sig_t           man_audit_summary;   /* str */
    ig_sig_t           man_audit_json;      /* str */

    /* Section 3 — Dedicated Component Wiki (#/components & #/components/<slug>) */
    ig_doc_t           cw_search_doc;       /* live search filter TextField doc */
    ig_sig_t           cw_search_sig;       /* str: live search query */
    ig_sig_t           cw_cat_filter;       /* i32: 0=All, 1..7 categories */

    /* Component Page 1: Buttons & Badges */
    ig_sig_t           cw_btn_variant;      /* i32: 0..5 */
    ig_sig_t           cw_btn_disabled;     /* bool */
    ig_sig_t           cw_btn_icon;         /* bool */
    ig_sig_t           cw_btn_clicks;       /* i32 */
    ig_sig_t           cw_btn_status;       /* memo str */

    /* Component Page 2: Selection Controls */
    ig_sig_t           cw_sel_chk;          /* bool */
    ig_sig_t           cw_sel_sw;           /* bool */
    ig_sig_t           cw_sel_radio;        /* i32 */
    ig_sig_t           cw_sel_seg;          /* i32 */
    ig_sig_t           cw_sel_drop;         /* i32 */
    ig_sig_t           cw_sel_ops;          /* i32 */
    uint64_t            cw_sel_layout_base;
    ig_sig_t           cw_sel_readout;      /* memo str */

    /* Component Page 3: Sliders & Progress (1 shared float signal!) */
    ig_sig_t           cw_sl_val;           /* f32 [0..1] */
    ig_sig_t           cw_sl_readout;       /* memo str */
    ig_sig_t           cw_sl_ring_lbl;      /* memo str */

    /* Component Page 4: Text Inputs & Code Editor + Page 5: Prose + Page 6: TextArea */
    ig_doc_t           cw_tf_doc;
    ig_sig_t           cw_tf_val;           /* str */
    ig_sig_t           cw_tf_stats;         /* memo str */
    ig_doc_t           cw_ed_doc;
    ig_sig_t           cw_ed_stats;         /* memo str */
    ig_sig_t           cw_prose_status;     /* str: last clicked Quick-Doc chip */
    ig_sig_t           cw_arc_rise;         /* f32: interactive ARC_TEXT rise_rem [-1.6..2.0] */
    ig_sig_t           cw_arc_readout;      /* memo str: live ARC_TEXT readout */
    ig_sig_t           cw_tnum_enabled;     /* bool: toggle tabular_nums on live counter */
    ig_sig_t           cw_tnum_counter;     /* i32: stepped editorial telemetry counter */
    ig_sig_t           cw_tnum_text;        /* memo str: live formatted clock/FPS counter */
    ig_sig_t           cw_clarity_mode;     /* i32: 0=Auto, 1=Grayscale, 2=RGB, 3=BGR */
    ig_doc_t           cw_ta_doc;
    ig_sig_t           cw_ta_val;           /* str */
    ig_sig_t           cw_ta_stats;         /* memo str */

    /* Component Page 5: Layout & Navigation */
    ig_sig_t           cw_ln_tab;           /* i32 */
    ig_sig_t           cw_ln_chip;          /* i32 */
    ig_sig_t           cw_ln_acc1;          /* bool */
    ig_sig_t           cw_ln_acc2;          /* bool */
    ig_sig_t           cw_ln_hsplit;        /* f32 */
    ig_sig_t           cw_ln_vsplit;        /* f32 */
    ig_sig_t           cw_ln_bc_txt;        /* str */

    /* Component Page 6: Data Views */
    ig_sig_t           cw_dv_tbl_sel;       /* i32 */
    ig_sig_t           cw_dv_tbl_sort;      /* i32 */
    ig_sig_t           cw_dv_tbl_asc;       /* bool */
    ig_sig_t           cw_dv_spark_ver;     /* i32 */
    float               cw_dv_spark_samples[16];
    ig_sig_t           cw_dv_vlist_total;   /* i32: 100000 */
    ig_sig_t           cw_dv_vlist_sel;     /* i32 */
    ig_sig_t           cw_dv_tree_sel;      /* i32 */
    ig_tree_item_t     cw_dv_tree_items[7];
    const char         *cw_dv_dnd_items[4];

    /* Component Page 7: Overlays & Universal Nav */
    ig_sig_t           cw_ov_modal;         /* bool */
    ig_sig_t           cw_ov_drawer;        /* bool */
    ig_sig_t           cw_ov_popover;       /* bool */
    ig_node_t          cw_ov_pop_anchor;
    ig_node_t          cw_ov_menu_anchor;
    ig_sig_t           cw_ov_status;        /* str */

    /* Component Page 10: Pre-Compiled Custom GPU Shader Canvas */
    ig_sig_t           cw_sh_mode;          /* i32: 0=Spectrum, 1=Waveform, 2=Radial */
    ig_sig_t           cw_sh_playing;       /* bool: false on mount -> 0% idle */
    ig_sig_t           cw_sh_intensity;     /* f32: Glow 0.4..1.6 */
    ig_sig_t           cw_sh_speed;         /* f32: Speed 0.25..2.5 */
    ig_sig_t           cw_sh_freq;          /* f32: Frequency 0.5..2.5 */
    ig_sig_t           cw_sh_status;        /* str */

    /* Component Page 11: Live Editable GLSL 450 Shader Playground */
    ig_sig_t           cw_pg_playing;       /* bool: false on mount -> 0% idle */
    ig_sig_t           cw_pg_speed;         /* f32: Speed 0.25..2.5 */

    /* Section 3b — Real App Examples Showcase (#/examples/multicast & #/examples/swampbox) */
    /* Example 0: Multicast — Dual-GPU & CPU Topology Control Center */
    ig_sig_t           ex_mc_filter;        /* i32: 0=All, 1=Games, 2=Cross-GPU */
    ig_sig_t           ex_mc_selected;      /* i32: 0..4 selected app */
    ig_sig_t           ex_mc_sel_kind;      /* i32: 0=App, 1=CPU, 2=RAM, 3=GPU, 4=Monitor */
    ig_sig_t           ex_mc_sel_hw_idx;    /* i32: 0..1 selected hardware device index */
    ig_sig_t           ex_mc_direct_bypass; /* bool: default true (zero-copy scanout) */
    ig_sig_t           ex_mc_rev;           /* i32: bumps on any GPU/CCD/toggle mutation (paint-only) */
    ig_sig_t           ex_mc_gpu_sel;       /* i32: inspector GPU affinity (0=Gaming, 1=Integrated) */
    ig_sig_t           ex_mc_ccd_sel;       /* i32: inspector CCD affinity (0=Group 1, 1=Group 2, 2=Auto) */
    int32_t             ex_mc_app_gpu[EX_MC_APP_COUNT]; /* 0=Gaming GPU, 1=Integrated */
    int32_t             ex_mc_app_ccd[EX_MC_APP_COUNT]; /* 0=Group 1, 1=Group 2, 2=Auto */
    bool                ex_mc_syncing;
    ig_sig_t           ex_mc_bypass_pill;   /* str */
    ig_sig_t           ex_mc_open_lbl;      /* str */
    ig_sig_t           ex_mc_bypass_title;  /* str */
    ig_sig_t           ex_mc_bypass_desc;   /* str */
    ig_sig_t           ex_mc_saving_title;  /* str */
    ig_sig_t           ex_mc_saving_desc;   /* str */
    ig_sig_t           ex_mc_insp_kicker;   /* str */
    ig_sig_t           ex_mc_insp_name;     /* str */
    ig_sig_t           ex_mc_insp_meta;     /* str */
    ig_sig_t           ex_mc_insp_body;     /* str */
    ig_sig_t           ex_mc_rtx_vram;      /* str */
    ig_sig_t           ex_mc_rtx_stats;     /* str */
    ig_sig_t           ex_mc_apu_vram;      /* str */
    ig_sig_t           ex_mc_apu_stats;     /* str */
    ig_sig_t           ex_mc_ccd1_pct;      /* str */
    ig_sig_t           ex_mc_ccd2_pct;      /* str */
    ig_sig_t           ex_mc_smooth_stats;  /* str */
    ig_sig_t           ex_mc_rtx_frac;      /* f32 */
    ig_sig_t           ex_mc_apu_frac;      /* f32 */
    ig_sig_t           ex_mc_ccd1_frac;     /* f32 */
    ig_sig_t           ex_mc_ccd2_frac;     /* f32 */

    /* Example 1: Swampbox — Full-Bleed Atmospheric Mini-Player */
    ig_sig_t           ex_swamp_track;      /* i32 0..4 */
    ig_sig_t           ex_swamp_playing;    /* bool (false on mount -> 0% idle!) */
    ig_sig_t           ex_swamp_pos_sec;    /* f32 current playback seconds */
    ig_sig_t           ex_swamp_vol;        /* f32 0..1 */
    ig_sig_t           ex_swamp_shuffle;    /* bool */
    ig_sig_t           ex_swamp_repeat;     /* bool */
    ig_sig_t           ex_swamp_liked;      /* i32: -1=disliked, 0=neutral, 1=liked */
    ig_sig_t           ex_swamp_viz_mode;   /* i32: 0=Spectrum, 1=Waveform, 2=Radial, 3=Off */
    ig_sig_t           ex_swamp_stage_mode; /* i32: 0=CD Wheel, 1=Visualizer Showcase */
    ig_sig_t           ex_swamp_coverflow;  /* bool: false=CD Wheel, true=Cover Flow */
    ig_sig_t           ex_swamp_drawer;     /* i32: 0=None, 1=EQ, 2=Sleep, 3=Output, 4=Queue, 5=Lyrics */
    ig_sig_t           ex_swamp_eq_bass;    /* f32 -12..+12 dB */
    ig_sig_t           ex_swamp_eq_mid;     /* f32 -12..+12 dB */
    ig_sig_t           ex_swamp_eq_treble;  /* f32 -12..+12 dB */
    ig_sig_t           ex_swamp_sleep_idx;  /* i32: 0=Off, 1=15m, 2=30m, 3=60m */
    ig_sig_t           ex_swamp_output_idx; /* i32: 0=USB DAC, 1=HDMI, 2=Speakers */
    ig_sig_t           ex_swamp_crossfade;  /* bool */
    ig_sig_t           ex_swamp_loudness;   /* bool */
    ig_sig_t           ex_swamp_anim_phase; /* f32: advances only while playing */
    ig_sig_t           ex_swamp_title_txt;  /* memo str */
    ig_sig_t           ex_swamp_artist_txt; /* memo str */
    ig_sig_t           ex_swamp_codec_txt;  /* memo str */
    ig_sig_t           ex_swamp_cur_txt;    /* memo str */
    ig_sig_t           ex_swamp_dur_txt;    /* memo str */
    ig_sig_t           ex_swamp_vol_txt;    /* memo str */
    ig_sig_t           ex_swamp_viz_txt;    /* memo str */
    ig_sig_t           ex_swamp_sleep_txt;  /* memo str */
    ig_timer_t         ex_swamp_timer;

    /* Section 4 — Embedded Interactive Doc Demo State */
    /* Doc 0: Quick Start */
    ig_sig_t           doc0_clicks;
    ig_sig_t           doc0_energy;
    ig_sig_t           doc0_summary;
    /* Doc 1: Architecture pool inspector */
    ig_sig_t           doc1_rev;
    ig_sig_t           doc1_pool_txt;
    uint32_t            doc1_mounted_cycles;
    /* Doc 2: Reactivity control flow */
    ig_sig_t           doc2_show_panel;
    ig_sig_t           doc2_list_sig;       /* ptr -> &doc2_list */
    ig_sig_t           doc2_paint_pulse;
    ig_sig_t           doc2_status_txt;
    uint64_t            doc2_layout_base;
    site_for_list_t     doc2_list;
    /* Doc 3: Layout playground */
    ig_sig_t           doc3_cols_mode;      /* 0=2col, 1=1fr 2fr, 2=auto-fit */
    ig_sig_t           doc3_gap_mode;       /* 0=compact, 1=normal, 2=airy */
    /* Doc 4: Optical Post-FX explorer */
    ig_sig_t           doc4_elev;           /* 0..3 */
    ig_sig_t           doc4_blur;           /* f32 0..28 */
    ig_sig_t           doc4_radial;         /* bool */
    /* Doc 5: Gap-Buffer text engine */
    ig_doc_t           doc5_editor_doc;
    ig_sig_t           doc5_metrics_txt;
    /* Doc 6: Components sampler */
    ig_sig_t           doc6_tab;
    ig_sig_t           doc6_seg;
    ig_sig_t           doc6_sel;
    ig_sig_t           doc6_chk;
    ig_sig_t           doc6_sw;
    ig_sig_t           doc6_prog;
    ig_sig_t           doc6_acc;
    ig_sig_t           doc6_modal;
    ig_sig_t           doc6_drawer;
    ig_sig_t           doc6_popover;
    ig_node_t          doc6_popover_anchor;
    /* Doc 7: Accessibility live WCAG ratios */
    ig_sig_t           doc7_wcag_txt;

    /* Section 5 — Live Stress Benchmarks & Peer Comparison */
    ig_sig_t           bench_peer_idx;         /* i32: 0=GPUI, 1=Qt 6, 2=React, 3=SolidJS */
    ig_sig_t           bench_sig_status;
    ig_sig_t           bench_node_status;
    ig_sig_t           bench_spark_ver;
    ig_sig_t           bench_has_data;
    float               bench_samples[16];
    uint32_t            bench_runs;
    ig_sig_t           studio_vlist_total;
    ig_sig_t           studio_vlist_sel;
    ig_sig_t           studio_vlist_info;
    ig_virtual_list_t *studio_vlist_rt;

    /* Section 6 — Real Live In-Browser & Native C11 Compiler Studio */
    ig_sig_t           studio_template_idx;   /* i32: 0..3 */
    ig_sig_t           studio_viewport_mode;  /* i32: 0=Full, 1=Tablet(640px), 2=Narrow(310px) */
    ig_sig_t           studio_zoom_mode;      /* i32: 0=100%, 1=150%, 2=200% */
    ig_sig_t           studio_h_split;        /* f32: left/right pane ratio */
    ig_sig_t           studio_compile_badge;  /* str: e.g. "Compiled in 38 ms - 4.3 KB" */
    ig_sig_t           studio_compile_tone;   /* i32: ig_tone_t */
    ig_sig_t           studio_diag_badge;     /* str: "0 errors - 0 lint warnings" */
    ig_sig_t           studio_diag_tone;      /* i32: ig_tone_t */
    ig_sig_t           studio_diag_text;      /* str: compiler & lint output */
    ig_sig_t           studio_audit_badge;    /* str: "PASS - 0 issues" / "FAIL - N issues" */
    ig_sig_t           studio_audit_tone;     /* i32: ig_tone_t */
    ig_sig_t           studio_audit_summary;  /* str: mounted nodes & layout delta */
    ig_sig_t           studio_audit_details;  /* str: plain-English WCAG audit findings */
    ig_doc_t           studio_doc;
    ig_node_t          studio_root_node;
    ig_node_t          studio_split_node;
    ig_node_t          studio_editor_node;
    ig_node_t          studio_preview_frame;
    ig_node_t          studio_preview_root;
    ig_scope_t         studio_host_scope;
    ig_scope_t         studio_guest_host_scope;
    ig_node_t          studio_guest_root;
    ig_scope_t         studio_guest_scope;
    bool                studio_guest_scope_pushed;
    site_studio_result_fn studio_result_cb;
    void               *studio_result_ud;
    uint32_t            studio_compile_gen;
    uint64_t            studio_layout_base;
    float               studio_prev_zoom;
    bool                studio_syncing_zoom;
    void               *studio_dl_handle;
    void               *studio_async;
    bool              (*audit_window_fn)(const ig_ctx_t *ctx, ig_win_t win, ig_audit_report_t *rep);

    /* Global Overlays & Managers */
    ig_context_menu_t *cmenu;
    ig_tooltip_mgr_t  *tooltips;
    ig_toast_mgr_t    *toasts;
    ig_palette_t      *palette;
    ig_hints_t        *hints;
    ig_inspector_t    *inspector;
    ig_find_t         *find;
    void             (*devtools_act_fn)(ig_ctx_t *ctx, struct site_app *app, uint32_t action);
    uint32_t           wasm_devtools_key_lid;
    uint32_t           pending_devtools_act;

    /* Top Nav Reactive Highlights, Whole-Page Atmospheric Backdrop & Live Theme Preset Switcher */
    ig_node_t          nav_btns[SITE_NAV_COUNT];
    ig_node_t          topbar_node;
    ig_node_t          github_icon_node;
    ig_shader_t        bg_shader;
    ig_node_t          bg_canvas_node;
    ig_sig_t           bg_anim_sig;
    double              bg_sim_sec;
    ig_sig_t           theme_popover_open;
    ig_node_t          theme_picker_anchor;
    ig_node_t          theme_preset_rows[4];
    ig_node_t          theme_preset_checks[4];
    char                initial_route[128];
    bool                history_applying;
} site_app_t;

/* ==================== Portable Sub-Millisecond Monotonic Timer ==================== */

#if !defined(__wasm__) || defined(IG_WASM_CHUNK) || defined(IG_WASM_MONOLITH)
static inline void site_devtools_real_act(ig_ctx_t *ctx, site_app_t *app, uint32_t action) {
    if (!ctx || !app) return;
    if (app->wasm_devtools_key_lid != 0u) {
        ig_node_t wroot = ig_win_root(ctx, app->win);
        if (ig_node_is_alive(ctx, wroot)) ig_node_off(ctx, wroot, app->wasm_devtools_key_lid);
        app->wasm_devtools_key_lid = 0u;
    }
    if (!app->hints)     app->hints     = ig_win_hints(ctx, app->win);
    if (!app->inspector) app->inspector = ig_win_inspector(ctx, app->win);
    if (!app->find)      app->find      = ig_win_find(ctx, app->win);
    app->devtools_act_fn = site_devtools_real_act;
    if (action == 1u && app->inspector) ig_inspector_toggle(app->inspector);
    else if (action == 2u && app->hints) ig_hints_toggle(app->hints);
    else if (action == 3u && app->find)  ig_find_open(app->find);
}
#else
static void site_on_devtools_chunk_ready_(ig_ctx_t *ctx, uintptr_t entry_fn_idx, void *ud) {
    site_app_t *app = (site_app_t *)ud;
    if (!ctx || !app || entry_fn_idx == 0u) return;
    uint32_t act = app->pending_devtools_act;
    app->pending_devtools_act = 0u;
    typedef void (*devtools_init_fn_t)(ig_ctx_t *, site_app_t *, uint32_t);
    ((devtools_init_fn_t)entry_fn_idx)(ctx, app, act);
}
#endif

static inline void site_devtools_trigger(ig_ctx_t *ctx, site_app_t *app, uint32_t action) {
    if (!ctx || !app) return;
#if !defined(__wasm__) || defined(IG_WASM_CHUNK) || defined(IG_WASM_MONOLITH)
    site_devtools_real_act(ctx, app, action);
#else
    if (app->devtools_act_fn) {
        app->devtools_act_fn(ctx, app, action);
        return;
    }
    app->pending_devtools_act = action;
    ig_wasm_request_aux_chunk("manifesto", "ig_chunk_manifesto_init_devtools",
                              site_on_devtools_chunk_ready_, app);
#endif
}

static inline double site_now_ms_f64(ig_ctx_t *ctx) {
#ifdef __wasm__
    return ig_now_ms_f64(ctx);
#else
    (void)ctx;
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) {
        return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
    }
    return 0.0;
#endif
}

/* ==================== Studio Subtree Helpers (Shared by Main & Studio Chunk) ==================== */

static inline uint32_t site_studio_count_subtree_nodes(const ig_ctx_t *ctx, ig_node_t root) {
    if (!ctx || !ig_node_is_alive(ctx, root)) return 0u;
    uint32_t total = 0u;
    ig_node_t c = ig_node_first_child(ctx, root);
    while (!ig_node_is_null(c)) {
        total += 1u + site_studio_count_subtree_nodes(ctx, c);
        c = ig_node_next_sibling(ctx, c);
    }
    return total;
}

static inline bool site_studio_node_in_subtree(const ig_ctx_t *ctx, ig_node_t node, ig_node_t root) {
    if (!ctx || !ig_node_is_alive(ctx, node) || !ig_node_is_alive(ctx, root)) return false;
    ig_node_t cur = node;
    for (uint32_t depth = 0u; depth < 128u && !ig_node_is_null(cur); depth++) {
        if (ig_node_eq(cur, root)) return true;
        cur = ig_node_parent(ctx, cur);
    }
    return false;
}

/* ==================== Case-Insensitive Substring Helper (Pure ISO C11) ==================== */

static inline bool site_str_icontains(const char *hay, const char *needle) {
    if (!needle || needle[0] == '\0') return true;
    if (!hay) return false;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0u;
        while (i < nlen && p[i] != '\0') {
            char a = p[i];
            char b = needle[i];
            if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
            if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
            if (a != b) break;
            i++;
        }
        if (i == nlen) return true;
    }
    return false;
}

/* ==================== Declarative IG_ROUTER Navigation Helpers ==================== */

static inline void site_navigate(site_app_t *app, site_route_t route, int32_t doc_idx_or_neg) {
    if (!app || !app->ctx) return;
    char path[128];
    switch (route) {
        case SITE_ROUTE_MANIFESTO:
            snprintf(path, sizeof(path), "/manifesto");
            break;
        case SITE_ROUTE_COMPONENTS: {
            int32_t c = ig_sig_get_i32(app->ctx, app->comp_idx_sig);
            if (c <= 0 || (uint32_t)c >= SITE_COMP_COUNT) snprintf(path, sizeof(path), "/components");
            else snprintf(path, sizeof(path), "/components/%s", k_site_comp_meta[c].slug);
            break;
        }
        case SITE_ROUTE_EXAMPLES: {
            int32_t e = ig_sig_get_i32(app->ctx, app->ex_idx_sig);
            if (e < 0 || (uint32_t)e >= SITE_EX_COUNT) e = 0;
            snprintf(path, sizeof(path), "/examples/%s", k_site_ex_meta[e].slug);
            break;
        }
        case SITE_ROUTE_DOCS: {
            int32_t d = doc_idx_or_neg >= 0 ? doc_idx_or_neg : ig_sig_get_i32(app->ctx, app->doc_idx_sig);
            if (d < 0 || (uint32_t)d >= SITE_DOC_COUNT) d = 0;
            snprintf(path, sizeof(path), "/docs/%s", k_site_doc_meta[d].slug);
            break;
        }
        case SITE_ROUTE_BENCHMARKS:
            snprintf(path, sizeof(path), "/benchmarks");
            break;
        case SITE_ROUTE_STUDIO:
            snprintf(path, sizeof(path), "/studio");
            break;
        case SITE_ROUTE_HOME:
        default:
            snprintf(path, sizeof(path), "/");
            break;
    }
    ig_router_go(app->ctx, path);
}

static inline void site_navigate_comp(site_app_t *app, int32_t comp_idx_or_neg) {
    if (!app || !app->ctx) return;
    int32_t c = comp_idx_or_neg >= 0 ? comp_idx_or_neg : ig_sig_get_i32(app->ctx, app->comp_idx_sig);
    char path[128];
    if (c <= 0 || (uint32_t)c >= SITE_COMP_COUNT) {
        snprintf(path, sizeof(path), "/components");
    } else {
        snprintf(path, sizeof(path), "/components/%s", k_site_comp_meta[c].slug);
    }
    ig_router_go(app->ctx, path);
}

static inline void site_navigate_example(site_app_t *app, int32_t ex_idx_or_neg) {
    if (!app || !app->ctx) return;
    int32_t e = ex_idx_or_neg >= 0 ? ex_idx_or_neg : ig_sig_get_i32(app->ctx, app->ex_idx_sig);
    if (e < 0 || (uint32_t)e >= SITE_EX_COUNT) e = 0;
    char path[128];
    snprintf(path, sizeof(path), "/examples/%s", k_site_ex_meta[e].slug);
    ig_router_go(app->ctx, path);
}

static inline void site_apply_hash(site_app_t *app, const char *raw_hash) {
    if (!app || !app->ctx || !raw_hash) return;
    ig_router_handle_external(app->ctx, raw_hash);
}

/* ==================== Shared Flagship UI Primitives ==================== */

/* Official Stonebreak Labs multi-layer 2D vector crest (32x32 viewBox, 4x MSAA):
 * Dark-basalt rock slabs split by a molten-amber left bolt + electric-cyan split
 * right bolt rising above a glowing molten-amber crescent base. */
static inline void site_crest_add_layer(ig_ctx_t *ctx, ig_node_t host,
                                 const ig_path_t *p, ig_rgba_t fill) {
    ig_node_t v = ig_node_create(ctx, IG_NODE_VECTOR);
    if (ig_node_is_null(v)) return;
    ig_node_append(ctx, host, v);
    ig_layout_in_t li = ig_layout_in_default();
    li.pos     = IG_POS_ABSOLUTE;
    li.inset_x = ig_px(0.0f);
    li.inset_y = ig_px(0.0f);
    li.width   = ig_pct(100.0f);
    li.height  = ig_pct(100.0f);
    ig_node_set_layout(ctx, v, &li);
    ig_node_set_pointer_events(ctx, v, IG_PE_NONE);
    ig_node_set_vector(ctx, v, p->cmds, p->count, fill, ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), 0.0f); /* ig-lint-ok: official Stonebreak Labs brand crest */
    ig_node_set_vector_viewbox(ctx, v, 32.0f, 32.0f);
}

static inline ig_node_t site_build_brand_emblem(ig_ctx_t *ctx, float size_rem, bool on_accent) {
    (void)on_accent;
    ig_node_t host = ig_build_box(ctx, &(const ig_box_t){
        .w = ig_rem(size_rem), .h = ig_rem(size_rem), .no_shrink = true,
    });
    if (ig_node_is_null(host)) return host;
    ig_node_set_pointer_events(ctx, host, IG_PE_NONE);

    ig_path_t p;
    ig_path_init(&p, ig_alloc_default());

    /* Layer 1: Dark-basalt rock slab shadow bodies (#2A3038) */
    ig_path_move_to(&p, 5.6f, 15.6f);
    ig_path_line_to(&p, 9.8f, 11.8f);
    ig_path_line_to(&p, 12.8f, 17.2f);
    ig_path_line_to(&p, 13.6f, 24.4f);
    ig_path_line_to(&p, 8.2f, 23.6f);
    ig_path_line_to(&p, 5.2f, 19.2f);
    ig_path_close(&p);
    ig_path_move_to(&p, 26.4f, 15.6f);
    ig_path_line_to(&p, 22.2f, 11.8f);
    ig_path_line_to(&p, 19.2f, 17.2f);
    ig_path_line_to(&p, 18.4f, 24.4f);
    ig_path_line_to(&p, 23.8f, 23.6f);
    ig_path_line_to(&p, 26.8f, 19.2f);
    ig_path_close(&p);
    site_crest_add_layer(ctx, host, &p, ig_rgba_hex("#2a3038", 1.0f)); /* ig-lint-ok: official Stonebreak Labs brand crest */

    /* Layer 2: Lit upper basalt rock facets (#485360) */
    p.count = 0u;
    ig_path_move_to(&p, 5.6f, 15.6f);
    ig_path_line_to(&p, 9.8f, 11.8f);
    ig_path_line_to(&p, 11.4f, 15.4f);
    ig_path_line_to(&p, 8.5f, 17.2f);
    ig_path_line_to(&p, 6.7f, 16.5f);
    ig_path_close(&p);
    ig_path_move_to(&p, 26.4f, 15.6f);
    ig_path_line_to(&p, 22.2f, 11.8f);
    ig_path_line_to(&p, 20.6f, 15.4f);
    ig_path_line_to(&p, 23.5f, 17.2f);
    ig_path_line_to(&p, 25.3f, 16.5f);
    ig_path_close(&p);
    site_crest_add_layer(ctx, host, &p, ig_rgba_hex("#485360", 1.0f)); /* ig-lint-ok: official Stonebreak Labs brand crest */

    /* Layer 3: Glowing molten-amber crescent base (#FF6D00) */
    p.count = 0u;
    ig_path_move_to(&p, 4.0f, 18.0f);
    ig_path_quad_to(&p, 9.0f, 29.2f, 16.0f, 29.4f);
    ig_path_quad_to(&p, 23.0f, 29.2f, 28.0f, 18.0f);
    ig_path_quad_to(&p, 23.2f, 24.8f, 18.4f, 25.2f);
    ig_path_line_to(&p, 16.0f, 22.0f);
    ig_path_line_to(&p, 13.6f, 25.2f);
    ig_path_quad_to(&p, 8.8f, 24.8f, 4.0f, 18.0f);
    ig_path_close(&p);
    site_crest_add_layer(ctx, host, &p, ig_rgba_hex("#ff6d00", 1.0f)); /* ig-lint-ok: official Stonebreak Labs brand crest */

    /* Layer 4: Molten-gold inner crescent flare (#FFB22E) */
    p.count = 0u;
    ig_path_move_to(&p, 11.0f, 25.8f);
    ig_path_line_to(&p, 14.0f, 26.8f);
    ig_path_line_to(&p, 16.0f, 23.5f);
    ig_path_line_to(&p, 18.0f, 26.8f);
    ig_path_line_to(&p, 21.0f, 25.8f);
    ig_path_line_to(&p, 16.0f, 28.6f);
    ig_path_close(&p);
    site_crest_add_layer(ctx, host, &p, ig_rgba_hex("#ffb22e", 1.0f)); /* ig-lint-ok: official Stonebreak Labs brand crest */

    /* Layer 5: Left faceted molten-amber lightning bolt (#FF8C1A) */
    p.count = 0u;
    ig_path_move_to(&p, 11.9f, 3.4f);
    ig_path_line_to(&p, 15.2f, 6.6f);
    ig_path_line_to(&p, 15.2f, 13.0f);
    ig_path_line_to(&p, 13.4f, 15.4f);
    ig_path_line_to(&p, 15.4f, 18.0f);
    ig_path_line_to(&p, 15.4f, 25.6f);
    ig_path_line_to(&p, 13.8f, 18.6f);
    ig_path_line_to(&p, 11.2f, 15.4f);
    ig_path_line_to(&p, 13.4f, 12.2f);
    ig_path_line_to(&p, 13.6f, 7.4f);
    ig_path_close(&p);
    site_crest_add_layer(ctx, host, &p, ig_rgba_hex("#ff8c1a", 1.0f)); /* ig-lint-ok: official Stonebreak Labs brand crest */

    /* Layer 6: Right electric-cyan upper bolt shard (#00D4FF) */
    p.count = 0u;
    ig_path_move_to(&p, 20.1f, 3.4f);
    ig_path_line_to(&p, 18.4f, 7.4f);
    ig_path_line_to(&p, 18.6f, 12.4f);
    ig_path_line_to(&p, 16.0f, 16.4f);
    ig_path_line_to(&p, 14.7f, 15.2f);
    ig_path_line_to(&p, 16.8f, 12.2f);
    ig_path_line_to(&p, 16.8f, 6.6f);
    ig_path_close(&p);
    site_crest_add_layer(ctx, host, &p, ig_rgba_hex("#00d4ff", 1.0f)); /* ig-lint-ok: official Stonebreak Labs brand crest */

    /* Layer 7: Right electric-cyan lower split shard (#00A3D9) */
    p.count = 0u;
    ig_path_move_to(&p, 19.4f, 13.6f);
    ig_path_line_to(&p, 20.8f, 15.3f);
    ig_path_line_to(&p, 18.2f, 18.6f);
    ig_path_line_to(&p, 16.6f, 25.6f);
    ig_path_line_to(&p, 16.6f, 17.8f);
    ig_path_close(&p);
    site_crest_add_layer(ctx, host, &p, ig_rgba_hex("#00a3d9", 1.0f)); /* ig-lint-ok: official Stonebreak Labs brand crest */

    ig_path_free(&p);
    return host;
}

#if defined(__GNUC__) || defined(__clang__)
#define SITE_NOINLINE __attribute__((noinline))
#else
#define SITE_NOINLINE
#endif

/* Strip 4-sided wireframe border on tonal surface buttons (Stonebreak Core borderless chrome) */
static SITE_NOINLINE void site_btn_borderless(ig_ctx_t *ctx, ig_node_t btn) {
    if (!ctx || !ig_node_is_alive(ctx, btn)) return;
    ig_style_t st = *ig_node_get_style(ctx, btn);
    st.border_w   = 0.0f;
    st.border_tok = IG_TOK_NONE;
    ig_node_set_style(ctx, btn, &st);
}

static SITE_NOINLINE void site_node_set_abs_pos_(ig_ctx_t *ctx, ig_node_t n, ig_len_t ix, ig_len_t iy) {
    if (!ctx || !ig_node_is_alive(ctx, n)) return;
    ig_layout_in_t li = *ig_node_get_layout(ctx, n);
    li.pos     = IG_POS_ABSOLUTE;
    li.inset_x = ix;
    li.inset_y = iy;
    ig_node_set_layout(ctx, n, &li);
}

static SITE_NOINLINE void site_node_style_compact_btn_(ig_ctx_t *ctx, ig_node_t btn,
                                                       float pad_x_rem, float pad_y_rem,
                                                       float min_h_rem, ig_color_tok_t lbl_fg) {
    if (!ctx || !ig_node_is_alive(ctx, btn)) return;
    ig_layout_in_t li = *ig_node_get_layout(ctx, btn);
    li.pad   = ig_pad_xy_rem(pad_x_rem, pad_y_rem);
    li.min_h = ig_rem(min_h_rem);
    ig_node_set_layout(ctx, btn, &li);
    ig_node_t lbl = ig_node_last_child(ctx, btn);
    if (ig_node_is_alive(ctx, lbl) && ig_node_kind(ctx, lbl) == IG_NODE_TEXT) {
        ig_node_set_text_style(ctx, lbl, IG_TYPE_SMALL, lbl_fg,
                               ig_rgba(0.0f, 0.0f, 0.0f, 0.0f), false);
    }
}

/* Dogfood core IG_CODE_BLOCK (syntax highlighting, Copy button, toast feedback) */
static inline ig_node_t site_build_code_card_lang(ig_ctx_t *ctx, site_app_t *app,
                                                   const char *title, const char *code,
                                                   const char *lang_name) {
    (void)app;
    bool is_sh = (lang_name && lang_name[0] != '\0' && strcmp(lang_name, "sh") == 0);
    return ig_build_code_block_spec(ctx, &(const ig_code_block_t){
        .title           = title ? title : (is_sh ? "commands.sh" : "example.c"),
        .code            = code ? code : "",
        .lang            = (lang_name && lang_name[0]) ? IG_LANG_NONE : IG_LANG_C11,
        .lang_name       = (lang_name && lang_name[0]) ? lang_name : NULL,
        .a11y_label      = title ? title : (is_sh ? "Shell command example" : "C11 code example"),
        .copy_button     = true,
        .show_copy_toast = true,
    });
}

static inline ig_node_t site_build_code_card(ig_ctx_t *ctx, site_app_t *app,
                                              const char *title, const char *code) {
    const char *lname = NULL;
    if (title) {
        size_t n = strlen(title);
        if (n >= 3u && strcmp(title + n - 3u, ".sh") == 0) lname = "sh";
    }
    return site_build_code_card_lang(ctx, app, title, code, lname);
}

/* ==================== Section Heading Anchor Helper (#/route#anchor) ==================== */

static inline void site_slugify_anchor(const char *src, char *out, size_t cap) {
    if (!out || cap < 2u) return;
    if (!src) { out[0] = '\0'; return; }
    size_t pos = 0u;
    bool prev_dash = true;
    for (const unsigned char *p = (const unsigned char *)src; *p && pos + 1u < cap && pos < 44u; p++) {
        unsigned char c = *p;
        if (c == '`' || c == '\'' || c == '"') continue;
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c - 'A' + 'a');
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
            out[pos++] = (char)c;
            prev_dash = false;
        } else if (!prev_dash) {
            out[pos++] = '-';
            prev_dash = true;
        }
    }
    while (pos > 0u && out[pos - 1u] == '-') pos--;
    out[pos] = '\0';
}

#endif /* IGNI_FLAGSHIP_SITE_STATE_H */
