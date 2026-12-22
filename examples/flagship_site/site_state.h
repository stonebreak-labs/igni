#ifndef IGNITE_FLAGSHIP_SITE_STATE_H
#define IGNITE_FLAGSHIP_SITE_STATE_H

#include <igniteui/igniteui.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#ifdef __wasm__
#include <igniteui/backends/wasm/iui_wasm.h>
#else
#include <time.h>
#endif

/* ==================== Top-Level Routes, Docs & Component Wiki Slugs ==================== */

typedef enum {
    SITE_ROUTE_HOME = 0,
    SITE_ROUTE_MANIFESTO,
    SITE_ROUTE_COMPONENTS,
    SITE_ROUTE_EXAMPLES,
    SITE_ROUTE_DOCS,
    SITE_ROUTE_BENCHMARKS,
    SITE_ROUTE_STUDIO
} site_route_t;

#define SITE_NAV_COUNT         7u
#define SITE_COMP_COUNT        11u
#define SITE_COMP_CATALOG_MAX  40u
#define SITE_EX_COUNT          2u
#define SITE_DOC_COUNT         14u
#define SITE_STUDIO_FILE_COUNT 5u

#define EX_MC_APP_COUNT        5u
#define EX_SWAMP_TRACK_COUNT   5u

typedef struct {
    const char *slug;
    const char *title;
    const char *short_label;
    const char *category;
    const char *tagline;
    const char *badge;
    iui_icon_t  icon;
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
    iui_icon_t  icon;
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
typedef void (*site_studio_result_fn)(iui_ctx_t *ctx, struct site_app *app,
                                      bool ok, double compile_ms,
                                      uint32_t bin_bytes, uint32_t lint_warnings,
                                      const char *diag, void *ud);

typedef struct site_app {
    iui_ctx_t          *ctx;
    iui_win_t           win;

    /* Navigation & Browser Routing Signals */
    iui_sig_t           route_sig;        /* i32: site_route_t */
    iui_sig_t           comp_idx_sig;     /* i32: 0..SITE_COMP_COUNT-1 */
    iui_sig_t           ex_idx_sig;       /* i32: 0..SITE_EX_COUNT-1 */
    iui_sig_t           doc_idx_sig;      /* i32: 0..SITE_DOC_COUNT-1 */
    iui_sig_t           zoom_idx_sig;     /* i32: 0=100%, 1=125%, 2=150% */
    iui_sig_t           comp_sidebar_sig; /* bool: component wiki sidebar expanded */
    iui_sig_t           docs_sidebar_sig; /* bool: docs sidebar expanded */

    /* Section 1 — Home Inline "Try Pure C11 Live" Playground & Peer Comparison */
    iui_doc_t           home_play_doc;
    iui_sig_t           home_play_status;       /* str: live compile/preview status pill */
    iui_sig_t           home_play_tone;         /* i32: iui_tone_t */
    iui_sig_t           home_play_telemetry;    /* str: 1-line live telemetry strip */
    iui_sig_t           home_play_has_err;      /* bool: inline compiler error visible */
    iui_sig_t           home_play_diag;         /* str: inline compiler error text */
    iui_node_t          home_play_editor_node;
    iui_node_t          home_play_preview_root;
    iui_node_t          home_play_status_dot;
    iui_scope_t         home_play_host_scope;
    uint64_t            home_layout_base;
    iui_sig_t           home_peer_idx;          /* i32: 0=GPUI, 1=Qt 6, 2=React, 3=SolidJS */

    /* Section 2 — Manifesto Pipeline & Live Self-Auditor State */
    iui_sig_t           man_pipe_mode;       /* i32: 0=Paint-Only, 1=Layout-Affecting */
    iui_sig_t           man_audit_runs;      /* i32 */
    iui_sig_t           man_audit_nodes;     /* str */
    iui_sig_t           man_audit_overflows; /* str */
    iui_sig_t           man_audit_text_ov;   /* str */
    iui_sig_t           man_audit_overlaps;  /* str */
    iui_sig_t           man_audit_contrast;  /* str */
    iui_sig_t           man_audit_targets;   /* str */
    iui_sig_t           man_audit_summary;   /* str */
    iui_sig_t           man_audit_json;      /* str */

    /* Section 3 — Dedicated Component Wiki (#/components & #/components/<slug>) */
    iui_doc_t           cw_search_doc;       /* live search filter TextField doc */
    iui_sig_t           cw_search_sig;       /* str: live search query */
    iui_sig_t           cw_cat_filter;       /* i32: 0=All, 1..7 categories */

    /* Component Page 1: Buttons & Badges */
    iui_sig_t           cw_btn_variant;      /* i32: 0..5 */
    iui_sig_t           cw_btn_disabled;     /* bool */
    iui_sig_t           cw_btn_icon;         /* bool */
    iui_sig_t           cw_btn_clicks;       /* i32 */
    iui_sig_t           cw_btn_status;       /* memo str */

    /* Component Page 2: Selection Controls */
    iui_sig_t           cw_sel_chk;          /* bool */
    iui_sig_t           cw_sel_sw;           /* bool */
    iui_sig_t           cw_sel_radio;        /* i32 */
    iui_sig_t           cw_sel_seg;          /* i32 */
    iui_sig_t           cw_sel_drop;         /* i32 */
    iui_sig_t           cw_sel_ops;          /* i32 */
    uint64_t            cw_sel_layout_base;
    iui_sig_t           cw_sel_readout;      /* memo str */

    /* Component Page 3: Sliders & Progress (1 shared float signal!) */
    iui_sig_t           cw_sl_val;           /* f32 [0..1] */
    iui_sig_t           cw_sl_readout;       /* memo str */
    iui_sig_t           cw_sl_ring_lbl;      /* memo str */

    /* Component Page 4: Text Inputs & Code Editor + Page 5: Prose + Page 6: TextArea */
    iui_doc_t           cw_tf_doc;
    iui_sig_t           cw_tf_val;           /* str */
    iui_sig_t           cw_tf_stats;         /* memo str */
    iui_doc_t           cw_ed_doc;
    iui_sig_t           cw_ed_stats;         /* memo str */
    iui_sig_t           cw_prose_status;     /* str: last clicked Quick-Doc chip */
    iui_doc_t           cw_ta_doc;
    iui_sig_t           cw_ta_val;           /* str */
    iui_sig_t           cw_ta_stats;         /* memo str */

    /* Component Page 5: Layout & Navigation */
    iui_sig_t           cw_ln_tab;           /* i32 */
    iui_sig_t           cw_ln_chip;          /* i32 */
    iui_sig_t           cw_ln_acc1;          /* bool */
    iui_sig_t           cw_ln_acc2;          /* bool */
    iui_sig_t           cw_ln_hsplit;        /* f32 */
    iui_sig_t           cw_ln_vsplit;        /* f32 */
    iui_sig_t           cw_ln_bc_txt;        /* str */

    /* Component Page 6: Data Views */
    iui_sig_t           cw_dv_tbl_sel;       /* i32 */
    iui_sig_t           cw_dv_tbl_sort;      /* i32 */
    iui_sig_t           cw_dv_tbl_asc;       /* bool */
    iui_sig_t           cw_dv_spark_ver;     /* i32 */
    float               cw_dv_spark_samples[16];
    iui_sig_t           cw_dv_vlist_total;   /* i32: 100000 */
    iui_sig_t           cw_dv_vlist_sel;     /* i32 */
    iui_sig_t           cw_dv_tree_sel;      /* i32 */
    iui_tree_item_t     cw_dv_tree_items[7];
    const char         *cw_dv_dnd_items[4];

    /* Component Page 7: Overlays & Universal Nav */
    iui_sig_t           cw_ov_modal;         /* bool */
    iui_sig_t           cw_ov_drawer;        /* bool */
    iui_sig_t           cw_ov_popover;       /* bool */
    iui_node_t          cw_ov_pop_anchor;
    iui_node_t          cw_ov_menu_anchor;
    iui_sig_t           cw_ov_status;        /* str */

    /* Component Page 8: Custom GPU Shader Canvas */
    iui_sig_t           cw_sh_mode;          /* i32: 0=Spectrum, 1=Waveform, 2=Radial */
    iui_sig_t           cw_sh_playing;       /* bool: false on mount -> 0% idle */
    iui_sig_t           cw_sh_intensity;     /* f32: 0.4..1.4 */
    iui_sig_t           cw_sh_speed;         /* f32: 0.5..2.0 */
    iui_sig_t           cw_sh_status;        /* str */

    /* Section 3b — Real App Examples Showcase (#/examples/multicast & #/examples/swampbox) */
    /* Example 0: Multicast — Dual-GPU & CPU Topology Control Center */
    iui_sig_t           ex_mc_filter;        /* i32: 0=All, 1=Games, 2=Cross-GPU */
    iui_sig_t           ex_mc_selected;      /* i32: 0..4 selected app */
    iui_sig_t           ex_mc_sel_kind;      /* i32: 0=App, 1=CPU, 2=RAM, 3=GPU, 4=Monitor */
    iui_sig_t           ex_mc_sel_hw_idx;    /* i32: 0..1 selected hardware device index */
    iui_sig_t           ex_mc_direct_bypass; /* bool: default true (zero-copy scanout) */
    iui_sig_t           ex_mc_rev;           /* i32: bumps on any GPU/CCD/toggle mutation (paint-only) */
    iui_sig_t           ex_mc_gpu_sel;       /* i32: inspector GPU affinity (0=Gaming, 1=Integrated) */
    iui_sig_t           ex_mc_ccd_sel;       /* i32: inspector CCD affinity (0=Group 1, 1=Group 2, 2=Auto) */
    int32_t             ex_mc_app_gpu[EX_MC_APP_COUNT]; /* 0=Gaming GPU, 1=Integrated */
    int32_t             ex_mc_app_ccd[EX_MC_APP_COUNT]; /* 0=Group 1, 1=Group 2, 2=Auto */
    bool                ex_mc_syncing;
    iui_sig_t           ex_mc_bypass_pill;   /* str */
    iui_sig_t           ex_mc_open_lbl;      /* str */
    iui_sig_t           ex_mc_bypass_title;  /* str */
    iui_sig_t           ex_mc_bypass_desc;   /* str */
    iui_sig_t           ex_mc_saving_title;  /* str */
    iui_sig_t           ex_mc_saving_desc;   /* str */
    iui_sig_t           ex_mc_insp_kicker;   /* str */
    iui_sig_t           ex_mc_insp_name;     /* str */
    iui_sig_t           ex_mc_insp_meta;     /* str */
    iui_sig_t           ex_mc_insp_body;     /* str */
    iui_sig_t           ex_mc_rtx_vram;      /* str */
    iui_sig_t           ex_mc_rtx_stats;     /* str */
    iui_sig_t           ex_mc_apu_vram;      /* str */
    iui_sig_t           ex_mc_apu_stats;     /* str */
    iui_sig_t           ex_mc_ccd1_pct;      /* str */
    iui_sig_t           ex_mc_ccd2_pct;      /* str */
    iui_sig_t           ex_mc_smooth_stats;  /* str */
    iui_sig_t           ex_mc_rtx_frac;      /* f32 */
    iui_sig_t           ex_mc_apu_frac;      /* f32 */
    iui_sig_t           ex_mc_ccd1_frac;     /* f32 */
    iui_sig_t           ex_mc_ccd2_frac;     /* f32 */

    /* Example 1: Swampbox — Full-Bleed Atmospheric Mini-Player */
    iui_sig_t           ex_swamp_track;      /* i32 0..4 */
    iui_sig_t           ex_swamp_playing;    /* bool (false on mount -> 0% idle!) */
    iui_sig_t           ex_swamp_pos_sec;    /* f32 current playback seconds */
    iui_sig_t           ex_swamp_vol;        /* f32 0..1 */
    iui_sig_t           ex_swamp_shuffle;    /* bool */
    iui_sig_t           ex_swamp_repeat;     /* bool */
    iui_sig_t           ex_swamp_liked;      /* i32: -1=disliked, 0=neutral, 1=liked */
    iui_sig_t           ex_swamp_viz_mode;   /* i32: 0=Spectrum, 1=Waveform, 2=Radial, 3=Off */
    iui_sig_t           ex_swamp_stage_mode; /* i32: 0=CD Wheel, 1=Visualizer Showcase */
    iui_sig_t           ex_swamp_coverflow;  /* bool: false=CD Wheel, true=Cover Flow */
    iui_sig_t           ex_swamp_drawer;     /* i32: 0=None, 1=EQ, 2=Sleep, 3=Output, 4=Queue, 5=Lyrics */
    iui_sig_t           ex_swamp_eq_bass;    /* f32 -12..+12 dB */
    iui_sig_t           ex_swamp_eq_mid;     /* f32 -12..+12 dB */
    iui_sig_t           ex_swamp_eq_treble;  /* f32 -12..+12 dB */
    iui_sig_t           ex_swamp_sleep_idx;  /* i32: 0=Off, 1=15m, 2=30m, 3=60m */
    iui_sig_t           ex_swamp_output_idx; /* i32: 0=USB DAC, 1=HDMI, 2=Speakers */
    iui_sig_t           ex_swamp_crossfade;  /* bool */
    iui_sig_t           ex_swamp_loudness;   /* bool */
    iui_sig_t           ex_swamp_anim_phase; /* f32: advances only while playing */
    iui_sig_t           ex_swamp_title_txt;  /* memo str */
    iui_sig_t           ex_swamp_artist_txt; /* memo str */
    iui_sig_t           ex_swamp_codec_txt;  /* memo str */
    iui_sig_t           ex_swamp_cur_txt;    /* memo str */
    iui_sig_t           ex_swamp_dur_txt;    /* memo str */
    iui_sig_t           ex_swamp_vol_txt;    /* memo str */
    iui_sig_t           ex_swamp_viz_txt;    /* memo str */
    iui_sig_t           ex_swamp_sleep_txt;  /* memo str */
    iui_timer_t         ex_swamp_timer;

    /* Section 4 — Embedded Interactive Doc Demo State */
    /* Doc 0: Quick Start */
    iui_sig_t           doc0_clicks;
    iui_sig_t           doc0_energy;
    iui_sig_t           doc0_summary;
    /* Doc 1: Architecture pool inspector */
    iui_sig_t           doc1_rev;
    iui_sig_t           doc1_pool_txt;
    uint32_t            doc1_mounted_cycles;
    /* Doc 2: Reactivity control flow */
    iui_sig_t           doc2_show_panel;
    iui_sig_t           doc2_list_sig;       /* ptr -> &doc2_list */
    iui_sig_t           doc2_paint_pulse;
    iui_sig_t           doc2_status_txt;
    uint64_t            doc2_layout_base;
    site_for_list_t     doc2_list;
    /* Doc 3: Layout playground */
    iui_sig_t           doc3_cols_mode;      /* 0=2col, 1=1fr 2fr, 2=auto-fit */
    iui_sig_t           doc3_gap_mode;       /* 0=compact, 1=normal, 2=airy */
    /* Doc 4: Optical Post-FX explorer */
    iui_sig_t           doc4_elev;           /* 0..3 */
    iui_sig_t           doc4_blur;           /* f32 0..28 */
    iui_sig_t           doc4_radial;         /* bool */
    /* Doc 5: Gap-Buffer text engine */
    iui_doc_t           doc5_editor_doc;
    iui_sig_t           doc5_metrics_txt;
    /* Doc 6: Components sampler */
    iui_sig_t           doc6_tab;
    iui_sig_t           doc6_seg;
    iui_sig_t           doc6_sel;
    iui_sig_t           doc6_chk;
    iui_sig_t           doc6_sw;
    iui_sig_t           doc6_prog;
    iui_sig_t           doc6_acc;
    iui_sig_t           doc6_modal;
    iui_sig_t           doc6_drawer;
    iui_sig_t           doc6_popover;
    iui_node_t          doc6_popover_anchor;
    /* Doc 7: Accessibility live WCAG ratios */
    iui_sig_t           doc7_wcag_txt;

    /* Section 5 — Live Stress Benchmarks */
    iui_sig_t           bench_sig_status;
    iui_sig_t           bench_node_status;
    iui_sig_t           bench_spark_ver;
    iui_sig_t           bench_has_data;
    float               bench_samples[16];
    uint32_t            bench_runs;
    iui_sig_t           studio_vlist_total;
    iui_sig_t           studio_vlist_sel;
    iui_sig_t           studio_vlist_info;
    iui_virtual_list_t *studio_vlist_rt;

    /* Section 6 — Real Live In-Browser & Native C11 Compiler Studio */
    iui_sig_t           studio_template_idx;   /* i32: 0..3 */
    iui_sig_t           studio_viewport_mode;  /* i32: 0=Full, 1=Tablet(640px), 2=Narrow(310px) */
    iui_sig_t           studio_zoom_mode;      /* i32: 0=100%, 1=150%, 2=200% */
    iui_sig_t           studio_h_split;        /* f32: left/right pane ratio */
    iui_sig_t           studio_compile_badge;  /* str: e.g. "Compiled in 38 ms - 4.3 KB" */
    iui_sig_t           studio_compile_tone;   /* i32: iui_tone_t */
    iui_sig_t           studio_diag_badge;     /* str: "0 errors - 0 lint warnings" */
    iui_sig_t           studio_diag_tone;      /* i32: iui_tone_t */
    iui_sig_t           studio_diag_text;      /* str: compiler & lint output */
    iui_sig_t           studio_audit_badge;    /* str: "PASS - 0 issues" / "FAIL - N issues" */
    iui_sig_t           studio_audit_tone;     /* i32: iui_tone_t */
    iui_sig_t           studio_audit_summary;  /* str: mounted nodes & layout delta */
    iui_sig_t           studio_audit_details;  /* str: plain-English WCAG audit findings */
    iui_doc_t           studio_doc;
    iui_node_t          studio_root_node;
    iui_node_t          studio_split_node;
    iui_node_t          studio_editor_node;
    iui_node_t          studio_preview_frame;
    iui_node_t          studio_preview_root;
    iui_scope_t         studio_host_scope;
    iui_scope_t         studio_guest_host_scope;
    iui_node_t          studio_guest_root;
    iui_scope_t         studio_guest_scope;
    bool                studio_guest_scope_pushed;
    site_studio_result_fn studio_result_cb;
    void               *studio_result_ud;
    uint32_t            studio_compile_gen;
    uint64_t            studio_layout_base;
    float               studio_prev_zoom;
    bool                studio_syncing_zoom;
    void               *studio_dl_handle;

    /* Global Overlays & Managers */
    iui_context_menu_t *cmenu;
    iui_tooltip_mgr_t  *tooltips;
    iui_toast_mgr_t    *toasts;
    iui_palette_t      *palette;
    iui_hints_t        *hints;
    iui_inspector_t    *inspector;

    /* Top Nav Reactive Highlights, Whole-Page Atmospheric Backdrop & Live Theme Preset Switcher */
    iui_node_t          nav_btns[SITE_NAV_COUNT];
    iui_node_t          topbar_node;
    iui_node_t          github_icon_node;
    iui_shader_t        bg_shader;
    iui_node_t          bg_canvas_node;
    iui_sig_t           bg_anim_sig;
    double              bg_sim_sec;
    iui_sig_t           theme_popover_open;
    iui_node_t          theme_picker_anchor;
    iui_node_t          theme_preset_rows[4];
    iui_node_t          theme_preset_checks[4];
    char                initial_route[128];
    bool                history_applying;
} site_app_t;

/* ==================== Portable Sub-Millisecond Monotonic Timer ==================== */

static inline double site_now_ms_f64(iui_ctx_t *ctx) {
#ifdef __wasm__
    (void)ctx;
    return iui_wasm_now_ms_f64();
#else
    (void)ctx;
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) {
        return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
    }
    return 0.0;
#endif
}

/* ==================== Data Declarations ==================== */

static const site_doc_page_t          *site_get_doc_page(uint32_t idx);
static const site_studio_file_t       *site_get_studio_file(uint32_t idx);
static const site_comp_page_t         *site_get_comp_page(uint32_t idx);
static const site_comp_catalog_item_t *site_get_comp_catalog(uint32_t *out_count);
static const site_ex_page_t           *site_get_ex_page(uint32_t idx);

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

/* ==================== Route & Browser Hash Synchronization ==================== */

static void site_sync_browser_route(site_app_t *app, site_route_t r,
                                    uint32_t doc_idx, uint32_t comp_idx, uint32_t ex_idx, bool push_hash) {
    char hash[128];
    char win_title[160];
    if (doc_idx >= SITE_DOC_COUNT) doc_idx = 0u;
    if (comp_idx >= SITE_COMP_COUNT) comp_idx = 0u;
    if (ex_idx >= SITE_EX_COUNT) ex_idx = 0u;

    switch (r) {
        case SITE_ROUTE_MANIFESTO:
            snprintf(hash, sizeof(hash), "#/manifesto");
            snprintf(win_title, sizeof(win_title), "Manifesto — Ignite UI " IGNITE_UI_VERSION_TAG);
            break;
        case SITE_ROUTE_COMPONENTS: {
            const site_comp_page_t *cp = site_get_comp_page(comp_idx);
            if (comp_idx == 0u || !cp) {
                snprintf(hash, sizeof(hash), "#/components");
                snprintf(win_title, sizeof(win_title), "Component Wiki — Ignite UI " IGNITE_UI_VERSION_TAG);
            } else {
                snprintf(hash, sizeof(hash), "#/components/%s", cp->slug);
                snprintf(win_title, sizeof(win_title), "%s — Ignite UI " IGNITE_UI_VERSION_TAG " Components", cp->title);
            }
            break;
        }
        case SITE_ROUTE_EXAMPLES: {
            const site_ex_page_t *ep = site_get_ex_page(ex_idx);
            snprintf(hash, sizeof(hash), "#/examples/%s", ep ? ep->slug : "topology");
            snprintf(win_title, sizeof(win_title), "%s — Ignite UI " IGNITE_UI_VERSION_TAG " Examples", ep ? ep->title : "Examples");
            break;
        }
        case SITE_ROUTE_DOCS: {
            const site_doc_page_t *pg = site_get_doc_page(doc_idx);
            snprintf(hash, sizeof(hash), "#/docs/%s", pg ? pg->slug : "quick-start");
            snprintf(win_title, sizeof(win_title), "%s — Ignite UI " IGNITE_UI_VERSION_TAG " Docs", pg ? pg->title : "Docs");
            break;
        }
        case SITE_ROUTE_BENCHMARKS:
            snprintf(hash, sizeof(hash), "#/benchmarks");
            snprintf(win_title, sizeof(win_title), "Benchmarks — Ignite UI " IGNITE_UI_VERSION_TAG);
            break;
        case SITE_ROUTE_STUDIO:
            snprintf(hash, sizeof(hash), "#/studio");
            snprintf(win_title, sizeof(win_title), "Developer Studio — Ignite UI " IGNITE_UI_VERSION_TAG);
            break;
        case SITE_ROUTE_HOME:
        default:
            snprintf(hash, sizeof(hash), "#/");
            snprintf(win_title, sizeof(win_title), "Ignite UI " IGNITE_UI_VERSION_TAG " — Native & WebAssembly UI in Plain C11");
            break;
    }

#ifdef __wasm__
    (void)app;
    if (push_hash) iui_wasm_set_hash(hash);
    iui_wasm_set_title(win_title);
#else
    if (app && app->ctx) {
        if (push_hash && !app->history_applying) {
            iui_ctx_history_push(app->ctx, hash);
        }
        iui_win_set_route(app->ctx, app->win, hash, win_title);
    }
#endif
}

static void site_navigate(site_app_t *app, site_route_t route, int32_t doc_idx_or_neg) {
    if (!app || !app->ctx) return;
    int32_t d = doc_idx_or_neg >= 0 ? doc_idx_or_neg : iui_sig_get_i32(app->ctx, app->doc_idx_sig);
    if (d < 0 || (uint32_t)d >= SITE_DOC_COUNT) d = 0;
    int32_t c = iui_sig_get_i32(app->ctx, app->comp_idx_sig);
    if (c < 0 || (uint32_t)c >= SITE_COMP_COUNT) c = 0;
    int32_t e = iui_sig_get_i32(app->ctx, app->ex_idx_sig);
    if (e < 0 || (uint32_t)e >= SITE_EX_COUNT) e = 0;

    IUI_BATCH(app->ctx) {
        iui_sig_set_i32(app->ctx, app->doc_idx_sig, d);
        iui_sig_set_i32(app->ctx, app->route_sig, (int32_t)route);
    }
    site_sync_browser_route(app, route, (uint32_t)d, (uint32_t)c, (uint32_t)e, true);
}

static void site_navigate_comp(site_app_t *app, int32_t comp_idx_or_neg) {
    if (!app || !app->ctx) return;
    int32_t c = comp_idx_or_neg >= 0 ? comp_idx_or_neg : iui_sig_get_i32(app->ctx, app->comp_idx_sig);
    if (c < 0 || (uint32_t)c >= SITE_COMP_COUNT) c = 0;
    int32_t d = iui_sig_get_i32(app->ctx, app->doc_idx_sig);
    if (d < 0 || (uint32_t)d >= SITE_DOC_COUNT) d = 0;
    int32_t e = iui_sig_get_i32(app->ctx, app->ex_idx_sig);
    if (e < 0 || (uint32_t)e >= SITE_EX_COUNT) e = 0;

    IUI_BATCH(app->ctx) {
        iui_sig_set_i32(app->ctx, app->comp_idx_sig, c);
        iui_sig_set_i32(app->ctx, app->route_sig, (int32_t)SITE_ROUTE_COMPONENTS);
    }
    site_sync_browser_route(app, SITE_ROUTE_COMPONENTS, (uint32_t)d, (uint32_t)c, (uint32_t)e, true);
}

static void site_navigate_example(site_app_t *app, int32_t ex_idx_or_neg) {
    if (!app || !app->ctx) return;
    int32_t e = ex_idx_or_neg >= 0 ? ex_idx_or_neg : iui_sig_get_i32(app->ctx, app->ex_idx_sig);
    if (e < 0 || (uint32_t)e >= SITE_EX_COUNT) e = 0;
    int32_t d = iui_sig_get_i32(app->ctx, app->doc_idx_sig);
    if (d < 0 || (uint32_t)d >= SITE_DOC_COUNT) d = 0;
    int32_t c = iui_sig_get_i32(app->ctx, app->comp_idx_sig);
    if (c < 0 || (uint32_t)c >= SITE_COMP_COUNT) c = 0;

    IUI_BATCH(app->ctx) {
        iui_sig_set_i32(app->ctx, app->ex_idx_sig, e);
        iui_sig_set_i32(app->ctx, app->route_sig, (int32_t)SITE_ROUTE_EXAMPLES);
    }
    site_sync_browser_route(app, SITE_ROUTE_EXAMPLES, (uint32_t)d, (uint32_t)c, (uint32_t)e, true);
}

static void site_apply_hash(site_app_t *app, const char *raw_hash) {
    if (!app || !app->ctx || !raw_hash) return;
    const char *p = raw_hash;
    while (*p == '#' || *p == '/') p++;

    site_route_t route = SITE_ROUTE_HOME;
    int32_t doc_idx = iui_sig_get_i32(app->ctx, app->doc_idx_sig);
    if (doc_idx < 0 || (uint32_t)doc_idx >= SITE_DOC_COUNT) doc_idx = 0;
    int32_t comp_idx = iui_sig_get_i32(app->ctx, app->comp_idx_sig);
    if (comp_idx < 0 || (uint32_t)comp_idx >= SITE_COMP_COUNT) comp_idx = 0;
    int32_t ex_idx = iui_sig_get_i32(app->ctx, app->ex_idx_sig);
    if (ex_idx < 0 || (uint32_t)ex_idx >= SITE_EX_COUNT) ex_idx = 0;

    if (strncmp(p, "manifesto", 9) == 0) {
        route = SITE_ROUTE_MANIFESTO;
    } else if (strncmp(p, "components", 10) == 0) {
        route = SITE_ROUTE_COMPONENTS;
        const char *slug = p + 10;
        while (*slug == '/') slug++;
        if (*slug == '\0') {
            comp_idx = 0;
        } else {
            const char *eff_slug = (strcmp(slug, "overlays") == 0) ? "overlays-nav" : slug;
            comp_idx = 0;
            for (uint32_t i = 0u; i < SITE_COMP_COUNT; i++) {
                const site_comp_page_t *cp = site_get_comp_page(i);
                if (cp && strcmp(cp->slug, eff_slug) == 0) {
                    comp_idx = (int32_t)i;
                    break;
                }
            }
        }
    } else if (strncmp(p, "examples", 8) == 0) {
        route = SITE_ROUTE_EXAMPLES;
        const char *slug = p + 8;
        while (*slug == '/') slug++;
        if (*slug == '\0') {
            ex_idx = 0;
        } else {
            ex_idx = 0;
            for (uint32_t i = 0u; i < SITE_EX_COUNT; i++) {
                const site_ex_page_t *ep = site_get_ex_page(i);
                if (ep && strcmp(ep->slug, slug) == 0) {
                    ex_idx = (int32_t)i;
                    break;
                }
            }
        }
    } else if (strncmp(p, "benchmarks", 10) == 0) {
        route = SITE_ROUTE_BENCHMARKS;
    } else if (strncmp(p, "studio", 6) == 0) {
        route = SITE_ROUTE_STUDIO;
    } else if (strncmp(p, "docs", 4) == 0) {
        route = SITE_ROUTE_DOCS;
        const char *slug = p + 4;
        while (*slug == '/') slug++;
        if (*slug != '\0') {
            const char *eff_slug = slug;
            if (strcmp(slug, "reactivity") == 0)             eff_slug = "signals";
            else if (strcmp(slug, "accessibility") == 0)     eff_slug = "wcag";
            else if (strcmp(slug, "backends-devtools") == 0) eff_slug = "backends";
            for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {
                const site_doc_page_t *pg = site_get_doc_page(i);
                if (pg && strcmp(pg->slug, eff_slug) == 0) {
                    doc_idx = (int32_t)i;
                    break;
                }
            }
        }
    } else {
        route = SITE_ROUTE_HOME;
    }

    IUI_BATCH(app->ctx) {
        iui_sig_set_i32(app->ctx, app->doc_idx_sig, doc_idx);
        iui_sig_set_i32(app->ctx, app->comp_idx_sig, comp_idx);
        iui_sig_set_i32(app->ctx, app->ex_idx_sig, ex_idx);
        iui_sig_set_i32(app->ctx, app->route_sig, (int32_t)route);
    }
#ifdef __wasm__
    site_sync_browser_route(app, route, (uint32_t)doc_idx, (uint32_t)comp_idx, (uint32_t)ex_idx, false);
#else
    site_sync_browser_route(app, route, (uint32_t)doc_idx, (uint32_t)comp_idx, (uint32_t)ex_idx, !app->history_applying);
#endif
}

/* ==================== Shared Flagship UI Primitives ==================== */

/* Official Stonebreak Labs multi-layer 2D vector crest (32x32 viewBox, 4x MSAA):
 * Dark-basalt rock slabs split by a molten-amber left bolt + electric-cyan split
 * right bolt rising above a glowing molten-amber crescent base. */
static void site_crest_add_layer(iui_ctx_t *ctx, iui_node_t host,
                                 const iui_path_t *p, iui_rgba_t fill) {
    iui_node_t v = iui_node_create(ctx, IUI_NODE_VECTOR);
    if (iui_node_is_null(v)) return;
    iui_node_append(ctx, host, v);
    iui_layout_in_t li = iui_layout_in_default();
    li.pos     = IUI_POS_ABSOLUTE;
    li.inset_x = iui_px(0.0f);
    li.inset_y = iui_px(0.0f);
    li.width   = iui_pct(100.0f);
    li.height  = iui_pct(100.0f);
    iui_node_set_layout(ctx, v, &li);
    iui_node_set_pointer_events(ctx, v, IUI_PE_NONE);
    iui_node_set_vector(ctx, v, p->cmds, p->count, fill, iui_rgba(0.0f, 0.0f, 0.0f, 0.0f), 0.0f); /* iui-lint-ok: official Stonebreak Labs brand crest */
    iui_node_set_vector_viewbox(ctx, v, 32.0f, 32.0f);
}

static iui_node_t site_build_brand_emblem(iui_ctx_t *ctx, float size_rem, bool on_accent) {
    (void)on_accent;
    iui_node_t host = iui_build_box(ctx, &(iui_box_t){
        .layout = { .w = iui_rem(size_rem), .h = iui_rem(size_rem), .no_shrink = true },
    });
    if (iui_node_is_null(host)) return host;
    iui_node_set_pointer_events(ctx, host, IUI_PE_NONE);

    iui_path_t p;
    iui_path_init(&p, iui_alloc_default());

    /* Layer 1: Dark-basalt rock slab shadow bodies (#2A3038) */
    iui_path_move_to(&p, 5.6f, 15.6f);
    iui_path_line_to(&p, 9.8f, 11.8f);
    iui_path_line_to(&p, 12.8f, 17.2f);
    iui_path_line_to(&p, 13.6f, 24.4f);
    iui_path_line_to(&p, 8.2f, 23.6f);
    iui_path_line_to(&p, 5.2f, 19.2f);
    iui_path_close(&p);
    iui_path_move_to(&p, 26.4f, 15.6f);
    iui_path_line_to(&p, 22.2f, 11.8f);
    iui_path_line_to(&p, 19.2f, 17.2f);
    iui_path_line_to(&p, 18.4f, 24.4f);
    iui_path_line_to(&p, 23.8f, 23.6f);
    iui_path_line_to(&p, 26.8f, 19.2f);
    iui_path_close(&p);
    site_crest_add_layer(ctx, host, &p, iui_rgba_hex("#2a3038", 1.0f)); /* iui-lint-ok: official Stonebreak Labs brand crest */

    /* Layer 2: Lit upper basalt rock facets (#485360) */
    p.count = 0u;
    iui_path_move_to(&p, 5.6f, 15.6f);
    iui_path_line_to(&p, 9.8f, 11.8f);
    iui_path_line_to(&p, 11.4f, 15.4f);
    iui_path_line_to(&p, 8.5f, 17.2f);
    iui_path_line_to(&p, 6.7f, 16.5f);
    iui_path_close(&p);
    iui_path_move_to(&p, 26.4f, 15.6f);
    iui_path_line_to(&p, 22.2f, 11.8f);
    iui_path_line_to(&p, 20.6f, 15.4f);
    iui_path_line_to(&p, 23.5f, 17.2f);
    iui_path_line_to(&p, 25.3f, 16.5f);
    iui_path_close(&p);
    site_crest_add_layer(ctx, host, &p, iui_rgba_hex("#485360", 1.0f)); /* iui-lint-ok: official Stonebreak Labs brand crest */

    /* Layer 3: Glowing molten-amber crescent base (#FF6D00) */
    p.count = 0u;
    iui_path_move_to(&p, 4.0f, 18.0f);
    iui_path_quad_to(&p, 9.0f, 29.2f, 16.0f, 29.4f);
    iui_path_quad_to(&p, 23.0f, 29.2f, 28.0f, 18.0f);
    iui_path_quad_to(&p, 23.2f, 24.8f, 18.4f, 25.2f);
    iui_path_line_to(&p, 16.0f, 22.0f);
    iui_path_line_to(&p, 13.6f, 25.2f);
    iui_path_quad_to(&p, 8.8f, 24.8f, 4.0f, 18.0f);
    iui_path_close(&p);
    site_crest_add_layer(ctx, host, &p, iui_rgba_hex("#ff6d00", 1.0f)); /* iui-lint-ok: official Stonebreak Labs brand crest */

    /* Layer 4: Molten-gold inner crescent flare (#FFB22E) */
    p.count = 0u;
    iui_path_move_to(&p, 11.0f, 25.8f);
    iui_path_line_to(&p, 14.0f, 26.8f);
    iui_path_line_to(&p, 16.0f, 23.5f);
    iui_path_line_to(&p, 18.0f, 26.8f);
    iui_path_line_to(&p, 21.0f, 25.8f);
    iui_path_line_to(&p, 16.0f, 28.6f);
    iui_path_close(&p);
    site_crest_add_layer(ctx, host, &p, iui_rgba_hex("#ffb22e", 1.0f)); /* iui-lint-ok: official Stonebreak Labs brand crest */

    /* Layer 5: Left faceted molten-amber lightning bolt (#FF8C1A) */
    p.count = 0u;
    iui_path_move_to(&p, 11.9f, 3.4f);
    iui_path_line_to(&p, 15.2f, 6.6f);
    iui_path_line_to(&p, 15.2f, 13.0f);
    iui_path_line_to(&p, 13.4f, 15.4f);
    iui_path_line_to(&p, 15.4f, 18.0f);
    iui_path_line_to(&p, 15.4f, 25.6f);
    iui_path_line_to(&p, 13.8f, 18.6f);
    iui_path_line_to(&p, 11.2f, 15.4f);
    iui_path_line_to(&p, 13.4f, 12.2f);
    iui_path_line_to(&p, 13.6f, 7.4f);
    iui_path_close(&p);
    site_crest_add_layer(ctx, host, &p, iui_rgba_hex("#ff8c1a", 1.0f)); /* iui-lint-ok: official Stonebreak Labs brand crest */

    /* Layer 6: Right electric-cyan upper bolt shard (#00D4FF) */
    p.count = 0u;
    iui_path_move_to(&p, 20.1f, 3.4f);
    iui_path_line_to(&p, 18.4f, 7.4f);
    iui_path_line_to(&p, 18.6f, 12.4f);
    iui_path_line_to(&p, 16.0f, 16.4f);
    iui_path_line_to(&p, 14.7f, 15.2f);
    iui_path_line_to(&p, 16.8f, 12.2f);
    iui_path_line_to(&p, 16.8f, 6.6f);
    iui_path_close(&p);
    site_crest_add_layer(ctx, host, &p, iui_rgba_hex("#00d4ff", 1.0f)); /* iui-lint-ok: official Stonebreak Labs brand crest */

    /* Layer 7: Right electric-cyan lower split shard (#00A3D9) */
    p.count = 0u;
    iui_path_move_to(&p, 19.4f, 13.6f);
    iui_path_line_to(&p, 20.8f, 15.3f);
    iui_path_line_to(&p, 18.2f, 18.6f);
    iui_path_line_to(&p, 16.6f, 25.6f);
    iui_path_line_to(&p, 16.6f, 17.8f);
    iui_path_close(&p);
    site_crest_add_layer(ctx, host, &p, iui_rgba_hex("#00a3d9", 1.0f)); /* iui-lint-ok: official Stonebreak Labs brand crest */

    iui_path_free(&p);
    return host;
}

/* Strip 4-sided wireframe border on tonal surface buttons (Stonebreak Core borderless chrome) */
static inline void site_btn_borderless(iui_ctx_t *ctx, iui_node_t btn) {
    if (!ctx || !iui_node_is_alive(ctx, btn)) return;
    iui_style_t st = *iui_node_get_style(ctx, btn);
    st.border_w   = 0.0f;
    st.border_tok = IUI_TOK_NONE;
    iui_node_set_style(ctx, btn, &st);
}

/* Dogfood core IUI_CODE_BLOCK (syntax highlighting, Copy button, toast feedback) */
static inline iui_node_t site_build_code_card_lang(iui_ctx_t *ctx, site_app_t *app,
                                                   const char *title, const char *code,
                                                   const char *lang_name) {
    (void)app;
    bool is_sh = (lang_name && lang_name[0] != '\0' && strcmp(lang_name, "sh") == 0);
    return iui_build_code_block_spec(ctx, &(iui_code_block_t){
        .title           = title ? title : (is_sh ? "commands.sh" : "example.c"),
        .code            = code ? code : "",
        .lang            = (lang_name && lang_name[0]) ? IUI_LANG_NONE : IUI_LANG_C11,
        .lang_name       = (lang_name && lang_name[0]) ? lang_name : NULL,
        .a11y_label      = title ? title : (is_sh ? "Shell command example" : "C11 code example"),
        .copy_button     = true,
        .show_copy_toast = true,
    });
}

static inline iui_node_t site_build_code_card(iui_ctx_t *ctx, site_app_t *app,
                                              const char *title, const char *code) {
    const char *lname = NULL;
    if (title) {
        size_t n = strlen(title);
        if (n >= 3u && strcmp(title + n - 3u, ".sh") == 0) lname = "sh";
    }
    return site_build_code_card_lang(ctx, app, title, code, lname);
}

#endif /* IGNITE_FLAGSHIP_SITE_STATE_H */
