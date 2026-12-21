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
#define SITE_COMP_COUNT        8u
#define SITE_COMP_CATALOG_MAX  36u
#define SITE_EX_COUNT          5u
#define SITE_DOC_COUNT         9u
#define SITE_STUDIO_FILE_COUNT 5u

#define EX_SWAMP_TRACK_COUNT   6u
#define EX_MC_NODE_COUNT       6u
#define EX_MC_HIST_LEN         20u
#define EX_SYS_CORE_COUNT      8u
#define EX_SYS_HIST_LEN        24u
#define EX_SYS_PROC_COUNT      10u
#define EX_NOTES_MAX           10u
#define EX_STEAM_GAME_COUNT    8u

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
    int32_t  pid;
    char     name[32];
    char     cmdline[96];
    char     state;
    int32_t  threads;
    float    cpu_pct;
    float    rss_mib;
} ex_sys_proc_t;

typedef struct {
    uint64_t  id;
    char      title[64];
    iui_doc_t title_doc;
    iui_doc_t body_doc;
    iui_sig_t line_meta; /* str */
} ex_note_item_t;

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
    iui_sig_t           ex_sidebar_sig;   /* bool: examples sidebar expanded */
    iui_sig_t           docs_sidebar_sig; /* bool: docs sidebar expanded */

    /* Section 1 — Home Live Reactive Card Playground & Peer Comparison */
    iui_sig_t           home_radius;       /* f32 [0..24] px */
    iui_sig_t           home_opacity;      /* f32 [0.35..1.0] */
    iui_sig_t           home_elev;         /* i32: 0=Flat, 1=Raised, 2=Floating */
    iui_sig_t           home_accent;       /* bool: highlight border & tint */
    iui_sig_t           home_paint_ops;    /* i32 paint-only property writes */
    uint64_t            home_layout_base;
    bool                home_resetting;
    iui_sig_t           home_preview_meta; /* memo str */
    iui_sig_t           home_proof_txt;    /* memo str */
    iui_sig_t           home_peer_idx;     /* i32: 0=GPUI, 1=Qt 6, 2=React, 3=SolidJS */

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

    /* Component Page 4: Text Inputs & Code Editor */
    iui_doc_t           cw_tf_doc;
    iui_sig_t           cw_tf_val;           /* str */
    iui_sig_t           cw_tf_stats;         /* memo str */
    iui_doc_t           cw_ed_doc;
    iui_sig_t           cw_ed_stats;         /* memo str */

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

    /* Section 3b — Real App Examples Showcase (#/examples/<slug>) */
    /* Example 0: Swampbox Hi-Fi Music Player */
    iui_sig_t           ex_swamp_track;      /* i32 0..5 */
    iui_sig_t           ex_swamp_playing;    /* bool (false on mount -> 0% idle!) */
    iui_sig_t           ex_swamp_pos_sec;    /* f32 current playback seconds */
    iui_sig_t           ex_swamp_vol;        /* f32 0..1 */
    iui_sig_t           ex_swamp_shuffle;    /* bool */
    iui_sig_t           ex_swamp_repeat;     /* bool */
    iui_sig_t           ex_swamp_eq_bass;    /* f32 -12..+12 dB */
    iui_sig_t           ex_swamp_eq_mid;     /* f32 -12..+12 dB */
    iui_sig_t           ex_swamp_eq_treble;  /* f32 -12..+12 dB */
    iui_doc_t           ex_swamp_search_doc;
    iui_sig_t           ex_swamp_search_sig; /* str */
    iui_sig_t           ex_swamp_paint_ops;  /* i32 */
    uint64_t            ex_swamp_layout_base;
    iui_sig_t           ex_swamp_title_txt;  /* memo str */
    iui_sig_t           ex_swamp_artist_txt; /* memo str */
    iui_sig_t           ex_swamp_codec_txt;  /* memo str */
    iui_sig_t           ex_swamp_time_txt;   /* memo str */
    iui_sig_t           ex_swamp_play_lbl;   /* memo str */
    iui_sig_t           ex_swamp_status_txt; /* memo str */
    iui_timer_t         ex_swamp_timer;

    /* Example 1: Multicast Live Stream & Network Topology */
    iui_sig_t           ex_mc_selected;      /* i32 0..5 */
    iui_sig_t           ex_mc_live;          /* bool (false on mount -> 0% idle!) */
    iui_sig_t           ex_mc_bitrate_sig;   /* f32 Mbps of selected node */
    iui_sig_t           ex_mc_preset_sig;    /* i32 0..2 of selected node */
    iui_sig_t           ex_mc_enabled_sig;   /* bool of selected node */
    iui_sig_t           ex_mc_ver;           /* i32 paint/sparkline version */
    iui_sig_t           ex_mc_live_lbl;      /* memo str */
    iui_sig_t           ex_mc_live_badge;    /* memo str */
    iui_sig_t           ex_mc_live_tone;     /* memo i32 */
    iui_sig_t           ex_mc_global_txt;    /* str */
    iui_sig_t           ex_mc_insp_title;    /* str */
    iui_sig_t           ex_mc_insp_sub;      /* str */
    iui_sig_t           ex_mc_insp_badge;    /* str */
    iui_sig_t           ex_mc_insp_tone;     /* i32 */
    iui_sig_t           ex_mc_insp_drop;     /* str */
    iui_sig_t           ex_mc_insp_rtt;      /* str */
    iui_sig_t           ex_mc_insp_route;    /* str */
    iui_sig_t           ex_mc_node_rate[EX_MC_NODE_COUNT]; /* str per node */
    float               ex_mc_bitrate[EX_MC_NODE_COUNT];
    int32_t             ex_mc_preset[EX_MC_NODE_COUNT];
    bool                ex_mc_enabled[EX_MC_NODE_COUNT];
    int32_t             ex_mc_dropped[EX_MC_NODE_COUNT];
    float               ex_mc_rtt[EX_MC_NODE_COUNT];
    float               ex_mc_hist[EX_MC_NODE_COUNT][EX_MC_HIST_LEN];
    float               ex_mc_active_hist[EX_MC_HIST_LEN];
    uint32_t            ex_mc_tick_seq;
    bool                ex_mc_syncing_sel;
    iui_timer_t         ex_mc_timer;

    /* Example 2: System Monitor (Pure ISO C11 Identical Native & WASM) */
    iui_sig_t           ex_sys_live;         /* bool (false on mount -> 0% idle!) */
    iui_sig_t           ex_sys_live_lbl;     /* memo str */
    iui_sig_t           ex_sys_cpu_frac;     /* f32 0..1 */
    iui_sig_t           ex_sys_mem_frac;     /* f32 0..1 */
    iui_sig_t           ex_sys_swap_frac;    /* f32 0..1 */
    iui_sig_t           ex_sys_core_frac[EX_SYS_CORE_COUNT]; /* f32 0..1 */
    iui_sig_t           ex_sys_cpu_lbl;      /* str */
    iui_sig_t           ex_sys_mem_lbl;      /* str */
    iui_sig_t           ex_sys_swap_lbl;     /* str */
    iui_sig_t           ex_sys_load_lbl;     /* str */
    iui_sig_t           ex_sys_spark_ver;    /* i32 */
    iui_sig_t           ex_sys_sort_mode;    /* i32: 0=RAM, 1=CPU, 2=PID, 3=Process */
    iui_sig_t           ex_sys_table_ver;    /* i32 */
    iui_sig_t           ex_sys_sel_row;      /* i32 */
    iui_sig_t           ex_sys_proc_detail;  /* str */
    iui_doc_t           ex_sys_filter_doc;
    iui_sig_t           ex_sys_filter_str;   /* str */
    float               ex_sys_cpu_hist[EX_SYS_HIST_LEN];
    float               ex_sys_mem_hist[EX_SYS_HIST_LEN];
    ex_sys_proc_t       ex_sys_procs[EX_SYS_PROC_COUNT];
    ex_sys_proc_t       ex_sys_shown[EX_SYS_PROC_COUNT];
    char                ex_sys_cells[EX_SYS_PROC_COUNT * 5u][32];
    const char         *ex_sys_cell_ptrs[EX_SYS_PROC_COUNT * 5u];
    uint32_t            ex_sys_shown_rows;
    int32_t             ex_sys_selected_pid;
    uint32_t            ex_sys_tick_seq;
    iui_timer_t         ex_sys_timer;

    /* Example 3: Notes Split-Pane Markdown/Code Workspace */
    ex_note_item_t      ex_notes_items[EX_NOTES_MAX];
    uint32_t            ex_notes_count;
    uint64_t            ex_notes_next_id;
    iui_sig_t           ex_notes_active;     /* i32 */
    iui_sig_t           ex_notes_list_ver;   /* i32 */
    iui_doc_t           ex_notes_search_doc;
    iui_sig_t           ex_notes_search_str; /* str */
    iui_sig_t           ex_notes_stats_txt;  /* memo str */

    /* Example 4: Steam Island Game Library & Controller Launcher */
    iui_sig_t           ex_steam_cat;        /* i32: 0=All, 1=Installed, 2=Favorites, 3=Deck Verified */
    iui_doc_t           ex_steam_search_doc;
    iui_sig_t           ex_steam_search_str; /* str */
    iui_sig_t           ex_steam_grid_ver;   /* i32 */
    iui_sig_t           ex_steam_sel_idx;    /* i32 0..7 */
    iui_sig_t           ex_steam_drawer_open;/* bool */
    iui_sig_t           ex_steam_running_idx;/* i32: -1 = none, 0..7 = running */
    iui_sig_t           ex_steam_fav_sig;    /* bool for drawer */
    iui_sig_t           ex_steam_proton_sig; /* i32 0..3 for drawer */
    iui_sig_t           ex_steam_mangohud;   /* bool */
    iui_sig_t           ex_steam_gamemode;   /* bool */
    iui_sig_t           ex_steam_launch_lbl; /* memo str */
    iui_sig_t           ex_steam_status_txt; /* str */
    bool                ex_steam_installed[EX_STEAM_GAME_COUNT];
    bool                ex_steam_favorite[EX_STEAM_GAME_COUNT];
    int32_t             ex_steam_proton[EX_STEAM_GAME_COUNT];
    bool                ex_steam_syncing_drawer;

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
    iui_scope_t         studio_preview_scope;
    bool                studio_scope_pushed;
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

    /* Top Nav Reactive Highlights & Live Theme Preset Switcher */
    iui_node_t          nav_btns[SITE_NAV_COUNT];
    iui_node_t          topbar_node;
    iui_sig_t           theme_popover_open;
    iui_node_t          theme_picker_anchor;
    iui_node_t          theme_preset_rows[4];
    iui_node_t          theme_preset_checks[4];
    char                initial_route[128];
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
            snprintf(win_title, sizeof(win_title), "Manifesto — Ignite UI v0.1.0");
            break;
        case SITE_ROUTE_COMPONENTS: {
            const site_comp_page_t *cp = site_get_comp_page(comp_idx);
            if (comp_idx == 0u || !cp) {
                snprintf(hash, sizeof(hash), "#/components");
                snprintf(win_title, sizeof(win_title), "Component Wiki — Ignite UI v0.1.0");
            } else {
                snprintf(hash, sizeof(hash), "#/components/%s", cp->slug);
                snprintf(win_title, sizeof(win_title), "%s — Ignite UI v0.1.0 Components", cp->title);
            }
            break;
        }
        case SITE_ROUTE_EXAMPLES: {
            const site_ex_page_t *ep = site_get_ex_page(ex_idx);
            snprintf(hash, sizeof(hash), "#/examples/%s", ep ? ep->slug : "swampbox");
            snprintf(win_title, sizeof(win_title), "%s — Ignite UI v0.1.0 Examples", ep ? ep->title : "Examples");
            break;
        }
        case SITE_ROUTE_DOCS: {
            const site_doc_page_t *pg = site_get_doc_page(doc_idx);
            snprintf(hash, sizeof(hash), "#/docs/%s", pg ? pg->slug : "quick-start");
            snprintf(win_title, sizeof(win_title), "%s — Ignite UI v0.1.0 Docs", pg ? pg->title : "Docs");
            break;
        }
        case SITE_ROUTE_BENCHMARKS:
            snprintf(hash, sizeof(hash), "#/benchmarks");
            snprintf(win_title, sizeof(win_title), "Benchmarks — Ignite UI v0.1.0");
            break;
        case SITE_ROUTE_STUDIO:
            snprintf(hash, sizeof(hash), "#/studio");
            snprintf(win_title, sizeof(win_title), "Developer Studio — Ignite UI v0.1.0");
            break;
        case SITE_ROUTE_HOME:
        default:
            snprintf(hash, sizeof(hash), "#/");
            snprintf(win_title, sizeof(win_title), "Ignite UI v0.1.0 — Native & WebAssembly UI in Plain C11");
            break;
    }

#ifdef __wasm__
    (void)app;
    if (push_hash) iui_wasm_set_hash(hash);
    iui_wasm_set_title(win_title);
#else
    (void)push_hash;
    if (app && app->ctx) {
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
            for (uint32_t i = 0u; i < SITE_DOC_COUNT; i++) {
                const site_doc_page_t *pg = site_get_doc_page(i);
                if (pg && strcmp(pg->slug, slug) == 0) {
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
    site_sync_browser_route(app, route, (uint32_t)doc_idx, (uint32_t)comp_idx, (uint32_t)ex_idx, false);
}

/* ==================== Shared Flagship UI Primitives ==================== */

/* Custom crisp 2D vector Ignite emblem (flame diamond) */
typedef struct {
    iui_node_t node;
    bool       on_accent;
} site_logo_rt_t;

static void site_logo_free(void *ud) {
    site_logo_rt_t *rt = (site_logo_rt_t *)ud;
    if (!rt) return;
    iui_alloc_t a = iui_alloc_default();
    iui_mem_free(&a, rt);
}

static void site_logo_sync(iui_ctx_t *ctx, void *ud) {
    site_logo_rt_t *rt = (site_logo_rt_t *)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    if (!rt || !iui_node_is_alive(ctx, rt->node)) return;
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    iui_rgba_t stroke = rt->on_accent ? tok->accent_on : tok->accent_fg;
    iui_rgba_t fill   = iui_rgba_a(stroke, rt->on_accent ? 0.30f : 0.24f);

    iui_path_t p;
    iui_path_init(&p, iui_alloc_default());
    iui_path_move_to(&p, 12.0f, 2.0f);
    iui_path_cubic_to(&p, 17.8f, 6.4f, 21.0f, 11.8f, 12.0f, 22.0f);
    iui_path_cubic_to(&p, 3.0f,  11.8f, 6.2f,  6.4f, 12.0f, 2.0f);
    iui_path_close(&p);
    iui_node_set_vector(ctx, rt->node, p.cmds, p.count, fill, stroke, 1.9f);
    iui_node_set_vector_viewbox(ctx, rt->node, 24.0f, 24.0f);
    iui_path_free(&p);
}

static iui_node_t site_build_brand_emblem(iui_ctx_t *ctx, float size_rem, bool on_accent) {
    iui_node_t v = iui_node_create(ctx, IUI_NODE_VECTOR);
    iui_node_append(ctx, iui_builder_parent(ctx), v);
    iui_layout_in_t li = iui_layout_in_default();
    li.width  = iui_rem(size_rem);
    li.height = iui_rem(size_rem);
    iui_node_set_layout(ctx, v, &li);

    iui_alloc_t a = iui_alloc_default();
    site_logo_rt_t *rt = (site_logo_rt_t *)iui_mem_calloc(&a, 1u, sizeof(site_logo_rt_t));
    if (rt) {
        rt->node = v;
        rt->on_accent = on_accent;
        iui_on_cleanup(ctx, site_logo_free, rt);
        iui_effect_create(ctx, site_logo_sync, rt);
    }
    return v;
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

/* Reactive themed hero gradient + frosted glass binder (100% atomic Dark/Light!) */
typedef struct {
    iui_node_t stage;
    iui_node_t glass;
    float      angle_deg;
    bool       radial;
} site_glass_stage_rt_t;

static void site_glass_stage_free(void *ud) {
    site_glass_stage_rt_t *rt = (site_glass_stage_rt_t *)ud;
    if (!rt) return;
    iui_alloc_t a = iui_alloc_default();
    iui_mem_free(&a, rt);
}

static void site_glass_stage_sync(iui_ctx_t *ctx, void *ud) {
    site_glass_stage_rt_t *rt = (site_glass_stage_rt_t *)ud;
    (void)iui_sig_get_i32(ctx, iui_theme_signal(ctx));
    if (!rt) return;
    const iui_theme_t  *th  = iui_ctx_theme(ctx);
    const iui_tokens_t *tok = iui_ctx_tokens(ctx);
    if (!th || !tok) return;

    if (iui_node_is_alive(ctx, rt->stage)) {
        iui_style_t st = *iui_node_get_style(ctx, rt->stage);
        st.bg_kind         = rt->radial ? IUI_BG_RADIAL_GRAD : IUI_BG_LINEAR_GRAD;
        st.grad_angle_deg  = rt->angle_deg;
        st.grad_stop_count = 3u;
        if (th->is_dark) {
            st.grad_stops[0] = (iui_grad_stop_t){ iui_rgba_mix(th->bg_elevated, th->accent, 0.50f), 0.0f };
            st.grad_stops[1] = (iui_grad_stop_t){ iui_rgba_mix(th->bg_card,     th->purple, 0.45f), 0.52f };
            st.grad_stops[2] = (iui_grad_stop_t){ iui_rgba_mix(th->bg,          th->green,  0.28f), 1.0f };
        } else {
            st.grad_stops[0] = (iui_grad_stop_t){ iui_rgba_mix(th->bg_card, th->accent, 0.24f), 0.0f };
            st.grad_stops[1] = (iui_grad_stop_t){ iui_rgba_mix(th->bg_card, th->purple, 0.20f), 0.52f };
            st.grad_stops[2] = (iui_grad_stop_t){ iui_rgba_mix(th->bg_dark, th->green,  0.14f), 1.0f };
        }
        iui_node_set_style(ctx, rt->stage, &st);
    }
    if (iui_node_is_alive(ctx, rt->glass)) {
        float alpha = th->is_dark ? 0.80f : 0.86f;
        iui_node_set_bg_color(ctx, rt->glass, iui_rgba_a(tok->surface_card, alpha));
    }
}

static void site_bind_glass_stage(iui_ctx_t *ctx, iui_node_t stage, iui_node_t glass,
                                  float angle_deg, bool radial) {
    iui_alloc_t a = iui_alloc_default();
    site_glass_stage_rt_t *rt = (site_glass_stage_rt_t *)iui_mem_calloc(&a, 1u, sizeof(site_glass_stage_rt_t));
    if (!rt) return;
    rt->stage     = stage;
    rt->glass     = glass;
    rt->angle_deg = angle_deg;
    rt->radial    = radial;
    iui_on_cleanup(ctx, site_glass_stage_free, rt);
    iui_effect_create(ctx, site_glass_stage_sync, rt);
}

#endif /* IGNITE_FLAGSHIP_SITE_STATE_H */
